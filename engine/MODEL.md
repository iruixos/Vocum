# Vocum Classic spectral mask model

These notes describe the 1.2.4 filter available under **Classic**. See [Temporal](TEMPORAL.md) for the beta default.

Vocum processes local mono speech at 48 kHz. Each 480-sample hop advances a 960-sample sine window by 10 ms. GStreamer FFT produces 481 frequency bins. The speech mask is estimated by a shared 32 → 32 → 16 → 1 network with 1,601 learned parameters. CUDA processes all bins in one kernel launch. Startup checks 481 predictions against the CPU calculation. Live inference requires an NVIDIA GPU.

The network sees 32 features per bin. The original 16 describe local spectrum, power history, noise floor and pitch. The additional 16 describe energy concentration in 1 ms slices, the sharpness of an attack, spectral flatness, changes in low and high frequency bands, recent pitch confidence and nearby spectral peaks. These measurements help distinguish a clack from a consonant, or a drifting motor tone from voiced speech.

During a sudden, sharp onset, the filter shortens the release of the previous mask. This reduces the amount of the preceding vowel's gain that passes a keystroke. Analysis and reconstruction still delay audio by one hop, plus computation and routing. The slider blends the delayed original with filtered audio. Zero strength preserves the original signal.

## Training

The local trainer generated 456 mixtures and sampled 8,614,196 time-frequency observations. Synthetic speech uses 12 English sentences, six eSpeak NG accents and ten voice variants, with varied pitch, speed, spectral tilt, aspiration and short reflections. Noise includes broadband hiss, fans, hum, resonant clicks, key presses and releases, desk vibrations, and appliance motors with changing speed and airflow. Some mixtures include both a keyboard and a running appliance. The simulation also varies room reflections, microphone roll-off and noise onset after silence.

Each frame supplies 43 random bins and the strongest bin in each of ten 800 Hz bands below 8 kHz. The training target is the fraction of clean speech power in clean-plus-noise power. The loss gives speech-dominated bins up to 38% more weight. Training used float32 Adam for 14,600 updates with a batch of 768 observations.

## Comparison with 1.1.0

The CPU reference ran the runtime analysis, network math and synthesis on eight recorded utterances from the ALSA speaker tests. These recordings were held out of training and used to compare candidate filters. The background sounds are simulations generated separately from training. The table shows **1.1.0 → 1.2.0** at the default **85%** setting. Higher values are better in both columns.

| Background | Noise-only attenuation (dB) | Speech SI-SDR improvement (dB) |
| --- | ---: | ---: |
| Fan | 10.97 → 12.95 | 2.58 → 2.61 |
| Hiss | 13.32 → 15.16 | 8.20 → 8.17 |
| Hum | 11.39 → 15.32 | 4.01 → 5.64 |
| Typing | 5.10 → 9.23 | 5.23 → 6.29 |
| Keycaps and desk resonance | 4.06 → 11.28 | 3.49 → 5.59 |
| Vacuum motor and airflow | 6.58 → 10.90 | 3.55 → 4.06 |
| Keycaps and vacuum together | 6.49 → 11.74 | 3.52 → 3.36 |

Noise-only attenuation measures the reduction in signal energy after the first 0.5 seconds. Speech improvement measures the change in scale-invariant signal-to-distortion ratio (SI-SDR) for speech mixed with noise at −5, 0, 5 and 10 dB SNR. The speech measurement uses hops within 35 dB of peak speech power. Clean speech SI-SDR increased from 30.09 to 32.81 dB. Mean clean speech level changed by −0.09 dB in 1.2.0. At zero suppression the maximum sample error after delay compensation was below 0.0000003.

At full strength, 1.2.0 attenuated typing by 11.98 dB, keycaps by 14.65 dB, vacuum noise by 15.08 dB and the combined background by 16.67 dB. Clean speech SI-SDR was 31.39 dB. More attenuation can also remove speech. In the combined condition at 85%, the new model removed more background sound and scored 0.16 dB lower on speech improvement. The hiss score also fell by 0.03 dB.

This is a small controlled comparison. Performance varies with voice, language, microphone, room and noise. Loud overlapping sounds can still pass through or obscure syllables. Vocum targets one foreground voice and has no far-end reference for echo cancellation. Use headphones and the monitor control to check actual conditions. The CPU reference cannot measure GPU latency.

## Reproducing the model

Run from the Vocum directory. The training tools require NumPy, eSpeak NG, FFTW, a C++20 compiler and Clang with its NVPTX backend. The application uses the checked-in weights and PTX during normal builds. The embedded kernel keeps the 1.1.0 target of PTX 4.1 for sm_52.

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
| `engine/weights.hpp` | `45082bb14c95d2537a530cff6782ad4e3e6a13718e387f134a195bea6c429a86` |
| `engine/kernel.hpp` | `7481c43dc1ae44d7442d26538aa719ef61942f4fe5b3e57dc884cd8be7f15e96` |

The recorded-speech evaluation uses FFmpeg to decode files in `/usr/share/sounds/alsa`. Run the same evaluator against a reference binary built from the 1.1.0 source to reproduce the baseline. The shorter filter check uses generated audio and verifies the slider, delay, silence, invalid samples and noise level changes.

```sh
g++ -std=c++20 -O2 engine/training/reference.cpp engine/spectrum.cpp $(pkg-config --cflags --libs gstreamer-fft-1.0) -o /tmp/vocum-reference
python engine/training/check_filter.py /tmp/vocum-reference
OPENBLAS_NUM_THREADS=1 python engine/training/evaluate.py /tmp/vocum-reference --strength .85
OPENBLAS_NUM_THREADS=1 python engine/training/evaluate.py /tmp/vocum-reference
```
