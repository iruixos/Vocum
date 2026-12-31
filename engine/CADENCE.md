# Vocum Cadence

[Cadence controls](../resources/preview-cadence.png) · [Choosing a filter](../README.md#set-up-your-microphone) · [Temporal](TEMPORAL.md) · [Voice controls](VOICE.md) · [Credits](../THIRD-PARTY.md#cadence)

Cadence is the default in Beta 15. Try **85%** when fans, hum or a keyboard are audible over speech. Listen for the beginning of quiet words as well as the pauses. Compare Temporal at the same strength. Both can pass nearby voices. Cadence has no speaker enrollment and does not try to identify you.

## What runs during a call

Vocum combines two estimates from the same local, mono, 48 kHz input. With speaker echo enabled the estimates use the echo-cancelled signal. The worker computes both estimates for the same block before synthesizing the result.

1. GigaEdge Enhance `quality48` estimates a complex mask for 769 frequencies. It uses 160 mel bands, two recurrent layers and a sub-band network. The C++ implementation runs on the CPU. It limits the magnitude of the mask to one. As in Accordance, it first suppresses the bins centred on 0 and 31.25 Hz.
2. Vocum’s [Temporal](TEMPORAL.md) estimates speech gain from its usual 20 ms window. Cadence uses CUDA for this part when available. With **Automatic** and no usable CUDA device it runs the same Temporal weights on the CPU. A missing pinned GPU still requires a new selection.
3. Vocum interpolates Temporal’s gains onto the larger frequency grid. For gain `t` in [0, 1], it limits the complex mask’s magnitude to `c = t × (2 − t)`. Below `t × c`, it mixes some of the original complex spectrum back in. The fraction is `(t × c − magnitude) / (1 − magnitude)`. This gives Temporal more influence over likely clicks and speech starts. The recovery can also restore some low bass. Use **Reduce rumble below 70 Hz** for stronger rumble removal.
4. The suppression slider blends this result with the aligned input before synthesis. Residual speaker echo suppression applies to both. The existing activity detector uses Temporal’s original gains. Gain control, sensitivity, level metering and the limiter keep the same timing as the other models.

The worker prepares transform plans and model state before capture. When switching into Cadence it fills one block of history and crossfades over the next block. The filter running before the switch covers the transition. Switching away also uses a one-block fade. When CUDA is unavailable, stop filtering to change models. On a full block of digitally muted input the noise filter emits exactly zero at its normal delay.

## Why the delay is one block

The [original model configuration](https://github.com/salute-developers/giga-edge-enhance/blob/48e5ddf0313dbca7c10110af533da81063163ae3/models/quality48/onnx/config.yaml) uses 1,536 samples for analysis and advances 768 samples at a time. At 48 kHz those are 32 and 16 ms. [Accordance’s adapter](https://github.com/Zazen9/accordance/blob/2dd99cd4d1f6e72dbf6c3d02bf39d051dcded15e/crates/rustyedge-ultra/src/stream.rs) computes a delay of `2 × 768 − gcd(480, 768) = 1,440` samples, **30 ms** for a 480-sample caller.

Cadence keeps 32 ms of analysis history and advances by 480 samples. Inspired by [Wang, Wichern, Watanabe and Le Roux](https://zqwang7.github.io/publications/TASLP2022_STFTlowlat.pdf), it synthesizes the most recent 960 samples and overlaps two neighboring outputs. A raised-cosine taper and normalization by the two analysis/synthesis products give unity dry gain. The first call emits silence. Each subsequent call emits the preceding 480-sample block. That **10 ms signal offset** matches Temporal and Classic. Running the recurrent network more often changes its effective time scale and costs more CPU. This is a Vocum adaptation of the model.

The helper’s `--check-cadence` (also `--check` since Beta 15) reports the block offset separately from how long it takes to process a block. A real call also waits for capture blocks, scheduling, devices and the call application. **Settings → Microphone → Request shorter PipeWire buffers** lowers the request from 480 to 128 frames. [PipeWire negotiates the period](https://docs.pipewire.org/page_man_pipewire-props_7.html) for the graph. Vocum leaves the server configuration and forced quantum alone. Stop filtering and listening before changing the setting. If the system struggles, restore the default.

## Listening and measurements

Measure speech fidelity and background reduction separately. Reduced noise can coincide with lost consonants. Compare first with **Always open**, low cut and echo off, gain off and volume at 0 dB. Then try the call preset on the same material.

The Beta 10 comparison used Vocum’s existing VCTK regression set with eight speakers, four recorded keyboard families and two mixing levels. The typing columns give the average increase in scale-invariant signal-to-distortion ratio (SI-SDR) over the noisy input on 64 mixtures. Active speech uses 10 ms frames within 20 dB of peak frame power. The other columns measure isolated keyboard attenuation and clean-speech fidelity. Larger is better within each column. These are aligned CPU filter tests, with no automatic gate or gain. The set informed the choice of blend. Treat it as a regression comparison.

| Filter | Typing during speech | Whole mixture | Keyboard alone | Clean SI-SDR |
| --- | ---: | ---: | ---: | ---: |
| Classic 85% (historical) | 2.82 dB | 4.44 dB | 6.68 dB | 22.47 dB |
| Temporal 85% | 6.78 dB | 8.25 dB | 13.54 dB | 39.08 dB |
| Cadence 85% | 7.24 dB | 8.58 dB | 13.62 dB | 39.21 dB |
| Temporal 100% | 7.24 dB | 9.29 dB | 19.65 dB | 37.67 dB |
| Cadence 100% | 7.73 dB | 9.63 dB | 19.28 dB | 37.80 dB |

Across 64 clean starts at 85%, the largest loss in the first 40 ms was 3.78 dB for Cadence and 3.48 dB for Temporal. After a four-second pause, Cadence reduced typing by an average 14.38 dB and the quiet speech that followed by 0.01 dB. In the same continuous test, the SI-SDR improvement during speech over a simulated fan was 1.97 dB for Cadence and 1.62 dB for Temporal. Results can vary with the room, recording level and keyboard. In separate trials on simulated hiss and sparse keystrokes, Temporal sometimes performed better. Speech from two people was not reliably separated.

On a private PipeWire graph with the CPU path, the call preset and speaker echo enabled, the gap between direct input and the virtual microphone fell from 33.33 to 28.00 ms with the shorter request. Both eight-second trials reported zero output underruns while toggling Listen 20 times. A physical device or network call adds other sources of delay. These tests do not measure perceived quality or round-trip call time.

## Model origin

The [original GigaEdge model](https://github.com/salute-developers/giga-edge-enhance/tree/48e5ddf0313dbca7c10110af533da81063163ae3/models/quality48/onnx) and [Accordance implementation](https://github.com/Zazen9/accordance/tree/2dd99cd4d1f6e72dbf6c3d02bf39d051dcded15e/crates/rustyedge-ultra) are MIT licensed. See [notices](../THIRD-PARTY.md#cadence). The checksums below identify the exact input and conversion.

| File | SHA-256 |
| --- | --- |
| GigaEdge quality48 ONNX | `ff227f44600ca71fb54b4902c5ebe698ce812a110c2d4b400f96d959a69dde85` |
| Accordance and Vocum `quality48.safetensors` | `ea1d31203b9a957b51f6e2bf203edfb6a78393dafa638bd344131d4771f65a15` |

Accordance’s `tools/convert.py` produced an identical file from the original. Vocum verifies the file at build time and embeds its 79 tensors, 2,249,684 little-endian float32 values. The executable needs no model downloads, Rust runtime, Python or ONNX Runtime for inference. In the offline 768-sample reference configuration with the rumble cut disabled, the port agreed with the original ONNX output on 46,080 samples of Giga’s public fixture to within 0.000002 of full scale. The live configuration deliberately uses different timing and mask guidance.

## Reproduce the checks

Run from the source root. The offline tests use generated signals. The optional recorded comparisons use the [public test data and credits](../THIRD-PARTY.md#temporal-training-and-evaluation). They require NumPy, SciPy and SoundFile. Keep data in a scratch directory.

```bash
sha256sum -c engine/cadence.sha256 engine/temporal.sha256
make -j4 all test
build/vocum-engine --check-cadence
CUDA_VISIBLE_DEVICES="" build/vocum-engine --check-cadence
data=$(mktemp -d)
t=engine/training/temporal
python3 -B "$t/corpus.py" "$data" --split test
curl -fL https://zenodo.org/records/16564409/files/keyboard_sound_dataset.zip -o "$data/keyboard.zip"
python3 -B "$t/benchmark.py" "$data" "$data/results" --cadence
python3 -B "$t/onsets.py" "$data/test" "$data/results/onsets.csv" --cadence
python3 -B "$t/continuity.py" "$data" "$data/results/continuity.csv" --cadence
```

The following checks need a private PipeWire server and WirePlumber’s policy profile. A quantum of zero allows negotiation. The harness connects a public file source to the helper and compares the direct and processed channels in one recording. It does not open the physical microphone.

```bash
clip="$data/test/p225_144_mic1.flac"
python3 -IB tests/graph.py build/vocum-engine "$clip" --model cadence --quantum 0
python3 -IB tests/graph.py build/vocum-engine "$clip" --model cadence --quantum 0 --low-latency
python3 -IB tests/graph.py build/vocum-engine "$clip" --model cadence --quantum 128 256 512 --cpu
```
