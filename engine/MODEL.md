# Vocum spectral mask model

Vocum processes local mono speech at 48 kHz with 480-sample hops and a 960-sample sine window. The GStreamer FFT library performs the forward and inverse transforms at runtime. Each hop provides 481 frequency bins. Sixteen features per bin describe the local spectrum, power history, a running noise estimate and pitch. A shared 16 → 32 → 16 → 1 multilayer perceptron predicts the speech mask. It has 1,089 learned parameters and runs on CUDA through the NVIDIA driver. A short release smooths the mask before overlap-add reconstruction. Analysis and synthesis add one 10 ms hop of delay, in addition to audio routing and computation.

The kernel and its weights are embedded in the service. Startup checks 481 GPU predictions against the same network evaluated on the CPU. Live inference requires a working CUDA device. The CPU reference executable below is a development tool.

## Training data and limitations

The included weights were trained specifically for Vocum. The deterministic mixture generator uses 12 English sentences, six eSpeak NG accents, ten voice variants, randomized speed and pitch, short simulated reflections, and aspiration augmentation. It generated 140 utterance mixtures and sampled 2,074,449 time-frequency observations. Noise sources included spectrally tilted broadband noise, harmonic motors, resonant clicks and band-limited air noise. The learning target was the ratio of clean speech power to total clean-plus-noise power. Training used float32 Adam for 5,500 updates with a batch of 768 observations. The trainer contains the sentence list, seed, feature sampling and optimizer settings.

The model targets one foreground voice and common background noise. Only synthetic English speech was used for training. Quality can vary with language, microphones, loud transients and competing voices. Vocum has no far-end reference signal for acoustic echo cancellation.

## Recorded-speech evaluation

On CachyOS, the CPU reference ran the production analysis, inference math and synthesis against the eight spoken-channel recordings in `/usr/share/sounds/alsa` from alsa-utils. These recordings were held out from training. Evaluation mixed separate test fixtures at −5, 0, 5 and 10 dB SNR. Each value below is an average at full suppression. Speech improvement uses SI-SDR on 10 ms hops with clean power within 35 dB of the clip's peak hop power. Noise-only attenuation excludes the first half second of each clip.

| Test condition | Speech SI-SDR improvement | Noise-only attenuation |
| --- | ---: | ---: |
| Fan | +2.81 dB | 15.31 dB |
| Hiss | +9.75 dB | 20.46 dB |
| Hum | +4.87 dB | 16.20 dB |
| Typing | +6.36 dB | 6.29 dB |

Clean recordings averaged 28.65 dB SI-SDR at full strength. At zero strength the maximum reconstruction error after delay compensation was below 0.0000003 in unit-scale PCM. These measurements characterize a small controlled test set. GPU latency and perceptual quality depend on the hardware and recording conditions.

## Reproducing the model

Run from the Vocum directory. The training tools require NumPy, eSpeak NG, FFTW, a C++20 compiler and Clang with its NVPTX backend. The application uses the checked-in weights and PTX during normal builds.

```sh
g++ -std=c++20 -O2 -DVOCUM_TRAINING_FFTW -fPIC -shared engine/training/frontend.cpp engine/spectrum.cpp -lfftw3f -o /tmp/vocum-features.so
OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 python engine/training/train.py \
    --frontend /tmp/vocum-features.so --out engine/weights.hpp
engine/training/embed-kernel.sh
```

For a nonstandard eSpeak NG installation, pass `--espeak /path/to/libespeak-ng.so.1` and `--voice-data /directory/containing/espeak-ng-data`. The trainer sets the original eSpeak NG speech-noise seed (`1796352787`) and NumPy seed (`0x564F4355`). The recorded build used the eSpeak NG 1.52 library and voices from CachyOS `proton-cachyos-slr 1:11.0.20261015-1`, NumPy 2.5.5, FFTW 3.3.11, GCC 16.2.1 and Clang 23.1.5 on x86-64. On that system the eSpeak library is under `/usr/share/steam/compatibilitytools.d/proton-cachyos-slr/files/lib/x86_64-linux-gnu/` and its voice data is under `files/share/espeak-ng-data/`.

Retraining from the generated mixtures and compiling the CUDA kernel on that setup reproduced both shipped files byte for byte. Run `sha256sum engine/weights.hpp engine/kernel.hpp` after building to compare. Other toolchain builds or voice datasets may produce different bytes.

| Generated file | SHA-256 |
| --- | --- |
| `engine/weights.hpp` | `38cda79064379b652e46e9797d7ab6e18d30c3679a31a24bfab34aff06b02d51` |
| `engine/kernel.hpp` | `6750e2f70c78f9ffcdc1b5e214cfc7958f2fe9393acfa1d004b4809d1f199a93` |

The recorded-speech evaluation also uses FFmpeg to decode the reference clips.

```sh
g++ -std=c++20 -O2 engine/training/reference.cpp engine/spectrum.cpp $(pkg-config --cflags --libs gstreamer-fft-1.0) -o /tmp/vocum-reference
OPENBLAS_NUM_THREADS=1 python engine/training/evaluate.py /tmp/vocum-reference
```
