# Vocum Temporal

**1.3.0 Beta 1** · [Classic model](MODEL.md) · [Microphone controls](../README.md#set-up-your-microphone) · [Attribution](../THIRD-PARTY.md#temporal-training-and-evaluation)

Temporal estimates how much speech to keep in each band. Use it to reduce typing, airflow and other non-speech sounds. There is no target-speaker input in the desktop model. Another conversation in the room can pass through. The optional echo canceller can remove sound correlated with desktop playback.

## Live processing

- The 48 kHz mono signal advances by 480 samples every 10 ms. A 960-sample sine window overlaps the previous hop. Synthesis adds one hop of algorithmic delay. Temporal uses no additional future frame. After synthesis, Vocum can apply [speech detection, automatic gain and output volume](VOICE.md).
- Each observation has 512 values. There are 160 log energy bands, 160 changes in level, 160 phase correlations and 32 measurements of energy and edges in 1.25 ms slices. The lowest 96 bands retain individual FFT bins. Groups of four and eight bins cover higher frequencies.
- A 384-unit encoder feeds two recurrent GRU layers of width 384. A skip connection combines the encoder output with the upper recurrent state to produce 160 sigmoid gains. The parameter count is **2,094,112**. Vocum trained these parameters from random initialization.
- The CUDA driver compiles the embedded PTX on first use. Parameters and state live on the GPU. Four sequential test observations compare the CPU reference with the GPU results before live filtering. The worker clears both hidden states afterwards. The batch training framework is absent from the audio path. [Cadence](CADENCE.md) also uses these estimates and can run the CPU reference when CUDA is unavailable.
- Strength blends the delayed original with the filtered output. With an 85% setting, a zero mask leaves 15% of the amplitude, about 16.5 dB of reduction. The separate echo stage can still modify playback leakage at 0%. For a dry comparison, disable echo, low cut and automatic gain, use Always open and set volume to 0 dB.
- The output queue starts with a partial silent buffer when needed to preserve the first samples, accounting for a hop plus 96 samples of scheduling margin. If it runs short, it returns to the original full-quantum startup rule. Processing time per block, model delay and total device latency are different measurements.

## Evaluation

| Filter at 48 kHz | Speech over typing, active ↑ | Speech over typing, whole clip ↑ | Typing alone, reduction ↑ | Clean speech SI-SDR ↑ |
| --- | ---: | ---: | ---: | ---: |
| Classic at 85% | 2.82 dB | 4.44 dB | 6.68 dB | 22.47 dB |
| Temporal at 85% | 6.78 dB | 8.25 dB | 13.54 dB | 39.08 dB |
| Temporal at 100% | 7.24 dB | 9.29 dB | 19.65 dB | 37.67 dB |

At 85%, Temporal reduced typing after a four-second pause by 13.79 dB on average across eight 36-second sequences. Classic reduced it by 6.28 dB. Mean level change for the quiet speech that followed was −0.01 dB with Temporal. In a separate test of 64 clean starts, none lost more than 6 dB over the first 40 ms of sustained activity with Temporal. The largest reduction was 3.48 dB. This energy check can miss changes to individual consonants.

When two people talked, the mean improvement during overlap was −0.05 dB at 85%. The desktop model preserves speech regardless of who is talking.

The recorded typing test covers eight speakers, four keyboard families (blue, red, membrane and pantograph), and 0 or +10 dB speech-to-keyboard levels. The same 64 mixtures run through each model. Active speech means 10 ms frames whose clean power is within 20 dB of that clip’s peak frame. SI-SDR measures similarity to the clean target after a level adjustment. The improvement is the output score minus the noisy input score. Keyboard alone uses RMS reduction. The two-speaker check measures simultaneous speech at 16 kHz for comparison with a narrowband baseline.

The speakers used for fitting, validation and evaluation are disjoint. We compared development candidates on the recorded benchmark, so treat it as a regression set. It does not establish independent generalization to new rooms, languages or microphones. No listening panel has rated the results. Always check quiet voices, speech onsets and real desk vibrations.

## Data and provenance

- **Training** uses 3,793 VCTK 0.92 mic1 utterances from 94 speakers. Separate keyboard recordings come from KAD and the keystroke dataset v4. Generated cases cover switch attacks, ringing keycaps, desk resonance, motors, fan noise, hiss and hum. Training changes timing, EQ, level and room reflections.
- **Validation** uses 272 utterances from seven other speakers. KAD keys beginning with X, Y or Z and low-pressure examples from the other keyboard set are held back for validation. Some recordings share hardware with training data.
- **Recorded regression set** uses 64 distinct mic1 recordings from eight additional speakers, p225 through p232, and the Sony keyboard test split. See [development hashes](training/temporal/development.sha256) and [evaluation hashes](training/temporal/holdout.sha256).
- The [source and license notes](../THIRD-PARTY.md#temporal-training-and-evaluation) cover the external recordings. The repository includes scripts and weights. Audio, intermediate banks, private voices and optimizer checkpoints are excluded.

## Reproduce the checks

Build from the source root on x86-64 Linux. The release build needs no CUDA toolkit, network downloads or training data. `make test` also uses Python, NumPy, an offscreen Qt platform plugin and OpenSSL. For offline experiments, create a disposable environment and obtain the pinned inputs. The scripts check the archives by SHA-256. The VCTK command verifies existing files and fetches missing recordings by HTTP range.

```bash
set -euo pipefail
sha256sum -c engine/temporal.sha256
make -j3 build/temporal-reference build/temporal-cuda build/classic-reference
make -j2 test
data="$PWD/.lab"
t=engine/training/temporal
python3 -m venv "$data/venv"
source "$data/venv/bin/activate"
python -m pip install numpy scipy soundfile torch
python "$t/corpus.py" "$data"
curl -fL https://zenodo.org/records/16564409/files/keyboard_sound_dataset.zip -o "$data/keyboard.zip"
python "$t/benchmark.py" "$data" "$data/results" --render
python "$t/onsets.py" "$data/test" "$data/results/onsets.csv"
python "$t/continuity.py" "$data" "$data/results/continuity.csv"
python "$t/parity.py" build/temporal-reference --speech "$data/validation/p233_026_mic1.flac"
python "$t/parity.py" build/temporal-cuda --speech "$data/validation/p233_026_mic1.flac"
```

The last parity command requires an NVIDIA GPU. For the older recorded ALSA tests use `python engine/training/evaluate.py build/temporal-reference --strength .85` with FFmpeg and the local speaker-test clips. The latency test below starts a private PipeWire server with a policy-only WirePlumber profile and a file source. It uses separate runtime, state and configuration paths, without connecting to the user’s microphone.

```bash
make -j2
python tests/graph.py build/vocum-engine "$data/test/p225_150_mic1.flac"
python tests/graph.py build/vocum-engine "$data/test/p225_150_mic1.flac" --echo --quantum 256
```

## Retrain

The selected checkpoints were steps 47,000 of 48,000 for the base network, 12,000 of 12,000 for continuous sessions and 9,000 of 10,000 for waveform refinement. Each stage selected the lowest validation loss. The final float32 payload has SHA-256 d942478a2ce55d63cfc3f7ad0182e4e866e3663ef21df39901af43fd97c6ab19. The training environment used PyTorch 2.16.0, NumPy 2.5.5, SciPy 1.18.1 and SoundFile 0.14.0.

Use the same activated environment and data directory. Plan for several GB of scratch space and a CUDA-enabled PyTorch installation. Training used Python 3.14 and an RTX 5080. Seeded data generation and saved splits allow comparisons. GPU kernels, numerical precision and library versions can affect training. Compare the exported weight checksum and native measurements separately.

```bash
curl -fL https://codeload.github.com/spatam/kad/tar.gz/5d8bb4b3bfa217be3cf6253609814885fbc3a528 -o "$data/kad.tar.gz"
curl -fL https://zenodo.org/records/15148876/files/Keystrokes_Dataset.zip -o "$data/presses.zip"
python "$t/prepare.py" "$data"
python "$t/fit.py" "$data" "$data/base"
python "$t/stream.py" "$data" "$data/base/best.pt" "$data/stream"
python "$t/stream.py" "$data" "$data/stream/best.pt" "$data/final" --waveform --steps 10000 --seed 8291
python "$t/export.py" "$data/final/best.pt" "$data/candidate.f32"
python "$t/validate.py" "$data" "$data/final/best.pt"
```

[Runtime layout](temporal_layout.hpp) · [CUDA kernels](temporal.cu) · [CPU reference](temporal.cpp) · [Training graph](training/temporal/model.py) · [Export](training/temporal/export.py)

The exporter writes little-endian float32 rows and biases. There is no executable model loader. Copy a reviewed export to `engine/temporal.f32`, update `engine/temporal.sha256` and rebuild all runners for new comparisons. Use `bash engine/training/embed-temporal.sh` after changing the kernel or tensor layout. The checked-in PTX targets sm_52. Ordinary builds use the checked-in header.

## Speaker isolation experiment

An experimental [training script](training/speaker/fit_voice.py) uses distinct enrollment utterances from the same speaker and a second speaker from a disjoint identity. It includes mixtures, clean targets, alternating turns and examples where only the unwanted person speaks. The live app has no enrollment button, voice profile, or speaker model. Results on other-only clips and missing target speech matter as much as average separation during overlap.

```bash
s=engine/training/speaker
python "$s/voices.py" "$data"
python "$s/fit_voice.py" "$data" "$data/voice"
python "$s/study.py" "$data" "$data/voice/best.pt" "$data/voice/results" --export "$data/voice/weights.npz"
```

Use local training outputs you trust. The study changes only the enrollment on identical mixtures, measures how much isolated speech survives and checks transitions after the target stops. For the first experiment, validation selected step 31,000 of 32,000. Across all 56 ordered pairs of different test speakers, the average reduction of the unwanted speaker alone was 26.98 dB. Four pairs had less than 6 dB of reduction and the worst had just 0.33 dB. During equal-level overlap the output was worse than the unfiltered input for 11 pairs (active SI-SDR at 48 kHz). This experiment is unsuitable as a privacy control.

The reference voice is held in memory. Study output can contain audio excerpts from the public evaluation data. Keep these files in the local experiment directory.
