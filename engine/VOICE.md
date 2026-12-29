# Voice controls and speaker echo

[Set up a voice call](../README.md#voice-calls-and-discord) · [Cadence](CADENCE.md) · [Temporal](TEMPORAL.md) · [Classic history](MODEL.md) · [Recording credits](../THIRD-PARTY.md#temporal-training-and-evaluation)

**Start with Cadence or Temporal at 85% and Settings → Voice & Filter → Use call settings.** The preset enables automatic sensitivity and gain at −22 dBFS. With headphones on, choose **Listen** and adjust **Microphone volume** while speaking. Stop listening before trying speaker echo cancellation.

**In standby**, Listen on the main panel uses `--listen-input` to capture and play the original device with no CUDA context. Start filtering releases that stream before opening the filtered mic and headphone playback. Listening from **Voice & Filter** creates a private preview. Both the raw helper and the `--listen-only` filter preview omit the virtual mic and speaker reference. Closing Settings ends a preview started there, even during startup.

**Raw input** comes directly from the capture block. During filtering the worker sends the processed block to Vocum Microphone and independently chooses the original or processed block for headphones. Changing sources blends the two headphone signals across one existing 10 ms block to reduce clicks. A source switch never substitutes the original block for the virtual mic. Stop listening before assessing echo cancellation.

**While filtering**, your call hears edits immediately. **Save settings** commits them. **Cancel**, Escape or × restores the previous controls and listening state. The app never saves Listen as a startup preference. Beta 5 profiles load with volume at 0 dB.

Vocum processes sound locally. It builds no voice profile. The optional ten-second mic check holds the original and filtered tracks in memory for playback until cleared or dismissed. A second person in the room can open the gate. The gate is a convenience for calls, so use a physical mute for privacy. A call service can still gate, compress or transmit the incoming sound according to its own settings.

## What runs on the audio worker

Each block holds 480 mono samples at 48 kHz. The activity detector uses a 960-sample analysis window covering two consecutive blocks. Cadence also uses the last 1,536 samples. No additional block is queued for detection, level control or the limiter. Graph buffering, drivers and the calling app still affect end-to-end latency.

Capture and the virtual microphone share a PipeWire scheduling group. Listen and the speaker reference follow the output device separately. This keeps the mic timing stable when switching Listen. While cancelling echo, the worker can wait up to 0.25 ms from microphone arrival for playback in the same cycle. That uses part of the existing 2 ms scheduling margin. Audio callbacks stay free to deliver buffers.

| Stage | Behaviour |
| --- | --- |
| Optional speaker echo | Match the default output monitor to the microphone. Remove the estimated speaker signal before denoising. Apply residual suppression during synthesis. |
| Noise filter | Temporal estimates a spectral mask on the GPU. Cadence guides a complex GigaEdge mask with the Temporal estimate and uses that estimate for speech detection. The strength slider blends the denoised result with the delayed input. |
| Optional low cut | A two-pole 70 Hz Butterworth high-pass reduces boom and vibration. Switching it crossfades across a block. |
| Activity and level | Inspect the speech mask before strength blending, the analysis samples and recent history. Measure the filtered signal in dBFS before gain. |
| Sensitivity | Keep the signal open, open on a manual level, or require speech evidence and a level above the estimated room floor. |
| Optional automatic gain | Estimate speech level, smooth changes, limit peaks and avoid boosting likely key strikes or speaker playback. The physical input volume stays unchanged. |
| Microphone volume and peak protection | Adjust the output by −24 to +24 dB after the gate and automatic gain. A change ramps across one 10 ms block. The limiter protects boosted samples. Above +12 dB the interface warns about distortion and listener comfort. |

The UI reports the loudest 10 ms RMS level in each 100 ms interval, the latest gate decision, threshold and gain, plus any limiting during that interval. This can show a peak beside a closed gate. The sensitivity meter shows the filtered signal before gain. The output meter reports the peak after volume and limiting. Both track live edits. A clipping warning uses the original microphone peak. Digital gain cannot restore a clipped microphone signal.

**GPU selection.** The microphone page asks the helper for compatible CUDA devices on demand. Automatic tries compatible devices in order until it can create a context. Explicit choices are matched by the [CUDA device UUID](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__DEVICE.html) on each new session. The [PCI bus address](https://docs.nvidia.com/cuda/cuda-driver-api/group__CUDA__MEM.html) is a display label. A missing or ambiguous selection blocks filtering until the user selects a different card or Automatic. Closing without saving discards a draft choice.

On CUDA, the worker prepares both filters before capture. Temporal and Cadence share Temporal history. Cadence is the default for new installations. Beta 15 migrates saved Classic choices to Cadence and preserves explicit Temporal choices. Cadence warms up for one block before fading in. With Automatic and no usable CUDA, Cadence runs entirely on the CPU and the model selector is locked until the session stops. Echo cancellation opens and releases the playback reference independently.

Vocum reads one set of processing controls for each 10 ms block. The worker replaces non-finite input with zero and bounds samples to ±2 before raw monitoring and filtering. Both filters emit silence for a full block of digital zeros, even when the neighboring analysis window contains speech. This test has no amplitude threshold. A quiet signal still reaches the filter. Use a hardware mute for privacy.

### Sensitivity and gain

Since Beta 7 the same suppression value drives the spectral blend and the depth of automatic attenuation between words. Let `s` be the percentage. When Automatic detects a gap, the minimum post-filter amplitude multiplier is `max(0, 1 − s/85)`. A slider change ramps over one existing 10 ms hop. The detector still tracks speech independently for gain control. With Automatic, 0% passes the room through and 85–100% retains full closure. The meter distinguishes **Reduced** from **Closed**. Manual keeps its own threshold at every strength. Low cut, volume, echo and automatic gain remain independent. Use the raw headphone source for a direct comparison.

- **Always open** is the default. **Manual** uses a threshold from −72 to −20 dBFS, initially −48. It can pass any loud sound.
- **Automatic** estimates the background during likely non-speech blocks. The opening level follows it by 8 dB, limited to −68 through −38 dBFS. Activity, impulse and echo evidence also affect the decision. A confident start opens immediately. Ambiguous starts require confirmation.
- An opening ramps up over 1.5 ms. A tentative start holds for up to 40 ms. Confirmed speech uses 5 dB of hysteresis and a 180 ms hold followed by a 60 ms fade. Quiet consonants can still be late. Compare **Always open** first if word starts sound clipped.
- Gain follows sustained speech, with a target between −28 and −16 dBFS. Correction stays within −18 to +15 dB. Noise limits the boost. When automatic gain or a positive volume adjustment is active, the in-block limiter caps sample peaks at 0.88 full scale. Its 2 ms backward pass stays within the block being processed. The ceiling applies to samples. Inter-sample peaks and perceived loudness can differ.

With **Automatic** sensitivity and **Reduce rumble below 70 Hz** enabled, Vocum checks the spectrum before the high pass. It reuses the current 20 ms window and its running statistics. The checks add no audio buffer. **Always open**, **Manual** and **Automatic** with rumble reduction off retain their previous behaviour.

- **Gusts.** An isolated gust has more than 90% of its power in the 0 and 50 Hz bins and more than 99% below 200 Hz. A gust cannot open the gate or renew the hold. The usual hold and fade still run.
- **Sustained airflow.** Beta 14 also checks for pressure that persists across both bands below 200 Hz. When that history is present, a window with more than 80% of its power below 200 Hz, more than 10% below 100 Hz and little estimated speech above 450 Hz can also count as rumble. Quieter rumble still contributes to the background estimate.
- **Speech over a fan.** Concentrated upper frequencies can provide evidence of speech even when the fan has raised the normal opening threshold. For a non-rumble window with about −56 dBFS or more of estimated speech from 450 Hz up, the opening threshold can temporarily fall to −56 dBFS. This normally requires a speech probability of at least 0.75. If the denoiser also retains about −56 dBFS or more between 200 and 450 Hz, a probability of 0.50 can qualify for a short start. This requires distinct peaks and more midrange than treble. The full speech hold still requires confirmation. The impulse and echo checks still apply. The background estimate stays intact.
- **Isolated breaths.** When the gate is closed, Beta 14 checks for a broad hiss with most of its upper energy from 2.8 kHz up. Narrow peaks can still start a word. Once the gate opens, the breath check stays out of the way of trailing consonants. Some breaths, especially those during speech, can still be audible.

After a gust strong enough to sustain the hold, the next 240 ms allow a quick return to speech. This needs a fresh non-rumble window with at least 0.75 speech probability and estimated speech power above −60 dBFS in the bins from 200 Hz up. Digital silence clears the allowance and the detector’s spectral history.

Since Beta 12, automatic gain eases off during short dips in the speech mask. With the gate open, a weak block can keep part of the preceding boost. The processor reduces that boost by 2.5 dB across each 10 ms block. Even the maximum 15 dB boost expires within six consecutive weak blocks. The gain cannot increase on a rejected block. This uses the existing samples and adds no buffering.

Digital mute, a closed gate, likely impacts, loud arrivals and speaker playback still take the fast path. The impact check uses the largest one-millisecond share of energy or first-difference energy in the 20 ms window. The cutoffs are 25% and 40% respectively. A little more background sound can remain audible while gain fades. The sensitivity thresholds, model weights and peak limiter are unchanged.

Since Beta 8 a pause of 240 ms suspends positive gain. The processor keeps the last correction available for up to 1.5 seconds. Three consecutive qualifying speech blocks are needed to bring it back. The return starts with at most 9 dB of remembered correction, ramps by at most 4 dB per 10 ms block and continues with the normal slower attack. A louder return reduces the requested correction. Disabling automatic gain clears the memory. This uses the existing activity estimate, block size and limiter. Neither denoiser needs new weights.

### Nearby speech, mute and private checks

With **Automatic** sensitivity and nonzero suppression, **Prefer nearby speech** can learn the typical pre-gain level of a clear phrase from at least 30 qualifying 10 ms blocks. After a pause it can raise the reopening threshold for much quieter sounds. The estimate expires after six seconds without another qualifying block. Turning the option off, choosing another sensitivity mode or setting suppression to zero clears the reference. It starts off. It cannot identify a speaker or measure distance and can miss quiet word starts.

Mute leaves Vocum Microphone connected. The audio worker invalidates queued audio, resets filter and speech history and discards the first input buffer on unmute. The shortcut works when Vocum has focus. A missing helper acknowledgement stops the session. Mute affects the virtual input only.

Start **Mic check** in standby. It compares the same ten seconds of microphone input before and after filtering, aligned for the 480-sample filter delay. Stay quiet for two seconds and speak for eight. The helper stores two mono float32 tracks in memory, about 3.84 MB in total. It closes capture before playback and creates no virtual microphone. Clear the check or leave the page to release the samples. A level change alone cannot tell you whether words stayed clear. Use headphones and compare the takes.

During filtering the same page shows processing time, missed 10 ms deadlines, underruns and lost samples. Four affected blocks in a rolling second trigger a temporary request for normal buffers when shorter buffers are selected. A retry needs 15 healthy seconds. Repeated failed retries increase this to at most 120 seconds. PipeWire controls the actual graph size. Overload never switches the outgoing stream to raw input.

### Local recording setup

The filtering worker updates the `vocum.sampler.v1` property of its PipeWire output node when the applied setup changes. Local clients with read access to this node can inspect the compact JSON. It carries the worker version, model, suppression percentage, sensitivity mode and threshold, automatic gain and target, low cut, output volume, requested and active echo cancellation, listening mode and GPU model names with an automatic/manual selection flag and index. It excludes hardware IDs and audio samples. A private standby Listen session creates no Vocum Microphone node.

The `model` field is `cadence` or `temporal` in Beta 15. Older versions also used `classic`. CPU-only Cadence reports a selected GPU index of −1. Sampler follows the linked microphone and adds its label and the local operating system when the user records. It keeps approximate frame offsets for observed changes, including unsaved previews and reversions. The property is optional. Older helpers and a server that does not expose it still allow audio capture with partial setup information.

### Echo cancellation

The reference is a temporary copy of playback. Monitoring through **Listen** suspends the reference to avoid feeding the processed microphone into the canceller. Disconnects discard the acoustic state. The denoiser continues without the reference. Use headphones with echo cancellation off when there is no audible speaker spill.

The worker keeps a rolling second of playback in memory. It checks delay over 100 ms windows at 4 kHz, spreading each search over ten worker hops. Three consistent matches can move the playback reference if the acoustic delay is outside the current range. This resets the old room response and never adds a block to the microphone path. You may hear echo while the filter learns a new delay.

The adaptive filter models 250 ms of the room response in 10 ms partitions. Every 40 ms it searches the aligned 8 kHz reference for a direct path. Repeated matches focus adaptation near the delay. High peaks are compared with nine soft compression curves to model loudspeaker distortion. Only the internal reference changes. An independent foreground filter protects the audible path while a background filter learns. A bounded projection and a volume-change check reduce stale playback after a speaker level drop or microphone mute.

Beta 9 checks four neighboring delays together while retaining the order of the sums for each delay. Once all 25 partitions contain silence it skips the two convolution estimates until playback returns. The room response remains available.

The second classifier estimates whether the residual contains an independent local sound. Suppression uses that estimate together with correlation, delay consistency and per-band echo leakage. Brief protection after detecting local speech helps preserve softer sounds between louder ones. Speech from a nearby person is independent of the desktop playback too. Large clock drift, abrupt movement, severe distortion, a different playback device and long reverberation can leave audible echo.

## Training

The two small classifiers run on the CPU. They share a bounded normalization pass and two rectified hidden layers with a sigmoid output. Both started with random weights. They use the [Temporal waveform banks](TEMPORAL.md#data-and-provenance) with disjoint training, validation and regression speakers. No model download or Python training dependency is required during a call.

| Detector | Input and hidden layers | Training and validation | Selected epoch | Validation log loss | ROC AUC |
| --- | --- | --- | ---: | ---: | ---: |
| [Speech activity](training/temporal/activity.py) | 40 current statistics and 40 smoothed statistics, then 32 and 12 units | 7,587 and 408 two-second mixtures, each through Temporal and Classic | 7 / 16 | 0.15813 | 0.98432 |
| [Independent sound after echo cancellation](training/temporal/echo_guard.py) | 32 current and 32 recent error and echo measurements, then 24 and 12 units | 1,208 and 136 eight-second mixtures | 16 / 16 | 0.21170 | 0.96613 |

The speech training labels use clean energy in the emitted hop and the other half of the available window. The echo experiment uses 1,080 training and 120 validation rooms with speech. Labels compare local and reflected energy, including interruptions and non-speech sounds. Another 128 training and 16 validation mixtures use synthetic broadband interruptions at known times, with playback delays up to 910 ms. The selection criterion is minimum validation log loss. Scores describe frame classification on these mixtures. The actual gate uses separate thresholds and timing, so these scores cannot predict how often a call transmits.

The original activity detector used examples from both historical filters. Beta 15 keeps the trained weights and supplies the Temporal features for both current filters. For the original training sources use [Beta 14](https://github.com/iruixos/Vocum/tree/beta-1.3.0-14/engine/training).

## Beta 5 regression results

The following results use local files and simulated rooms. The clips informed development. They measure specific cases and cannot establish parity with a calling app or predict every microphone.

| Test | Reference | Beta 5 |
| --- | --- | --- |
| Typing without speech, 16 four-second mixtures with Temporal at 85% | Filter alone −47.0 dBFS | Call preset −64.3 dBFS. Gate open for 0.4% of frames |
| Steady quiet to loud speech level difference, same source at different levels | Filter alone 25.8 dB | Call preset 9.0 dB |
| Echo reduction after settling, 24 direct and reflected paths with speech playback | Beta 4 14.9 dB | 35.9 dB |
| Same test with soft speaker saturation | Beta 4 9.5 dB | 38.0 dB |
| Same test with asymmetric distortion | Beta 4 8.4 dB | 15.0 dB |

The echo checks compare the canceller alone with the same unity reconstruction, over seconds two through four. The local voice enters separately during seconds five through seven. Its mean projection changed by −0.3 dB with ordinary playback and −1.2 dB in the very quiet, distorted case. The 24 simulated rooms reuse eight held-out VCTK speakers.

A harder second-microphone test used 32 quiet passages with typing. In 16 the gate stayed closed through the first 40 ms after clean energy first reached 1% of the peak block power. Overall energy in those opening windows fell 1.54 dB compared with the same filter without gating. That energy includes keyboard noise and breaths. This test does not count lost words. Test soft starts by ear before using the automatic mode for a call.

## Reproducing the checks

From the source root with the [native build dependencies](../README.md#build-from-source), Qt’s offscreen plugin, Python and NumPy, run `make -j3 all test`. Core tests use deterministic signals and a temporary UI profile. The `tests/session_recovery.py` check exercises standby Listen, live model and echo switches, and volume changes at +12, −24, −6 and 0 dB on one virtual microphone. For GPU and private audio graph checks, use a public 48 kHz mono clip with PipeWire, WirePlumber and the NVIDIA driver available.

```bash
make -j3 build/activity-inputs build/echo-inputs build/call-reference
data="$PWD/.lab"
t=engine/training/temporal
python3 -m venv "$data/voice-env"
source "$data/voice-env/bin/activate"
python -m pip install numpy==2.5.5 scipy==1.18.1 soundfile==0.14.0 scikit-learn==1.10.0
python "$t/corpus.py" "$data"
python tests/graph.py build/vocum-engine "$data/test/p225_150_mic1.flac" --voice --quantum 128 256 512 1024
python tests/graph.py build/vocum-engine "$data/test/p225_150_mic1.flac" --voice --echo --quantum 256
python tests/graph.py build/vocum-engine "$data/test/p225_150_mic1.flac" --voice --echo --stress-listen --duration 15
```

For a refit use Python 3.14 and the same environment. Download the two keyboard archives and run `prepare.py` as shown under [Temporal retraining](TEMPORAL.md#retrain). Stop after that preparation step. Use a fresh output directory for every feature or corpus change. The echo fitter reuses any existing extracted features.

```bash
set -eu
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
experiment=$(mktemp -d "$data/voice-XXXXXX")
python "$t/activity.py" "$data" "$experiment/speech" --extract build/activity-inputs \
    --fit "$experiment/speech/weights.hpp"
python "$t/echo_guard.py" "$data" build/echo-inputs "$experiment/echo"
cmp engine/activity_weights.hpp "$experiment/speech/weights.hpp"
cmp engine/echo_weights.hpp "$experiment/echo/echo_weights.hpp"
```

The original fits used an RTX 5080 for the activity feature extraction. Changes in CUDA, the numerical libraries or architecture can affect exact weights. Compare the validation runs and rendered signals as well as the file hashes.

### Two voices and an echo path

Run `python3 -IB tests/speech_calls.py build/call-reference first.wav second.wav` with two different speech samples, each at least four seconds long, mono PCM16 at 48 kHz. It uses Cadence on the CPU. It tests both speakers in both roles with a pause, a level change and a simulated routing change. It measures the near voice and echo separately and opens no audio device. The WAV files stay outside the repository.

### File-only comparison runner

`build/call-reference temporal 85` reads one 480-sample little-endian float32 microphone block at a time from standard input. Use `cadence` for the combined filter. A final `low-cut` argument enables rumble reduction for all three voice modes. With a final `echo` argument, supply a matching 480-sample playback block immediately after each microphone block. Append a zero block for each stream and discard the first result to align the output.

Each result contains 1,927 float32 values. The first four groups of 480 samples are the filter alone, automatic sensitivity alone after the filter, automatic gain alone after the filter, and both options. Seven values follow for speech probability, open flag, level, threshold, gain, limiting flag and echo dominance. The last value describes the current capture block. The processor uses the preceding echo decision for the emitted audio. The runner opens no microphone. Temporal requires CUDA. Use `CUDA_VISIBLE_DEVICES="" build/call-reference cadence 85` for an offline CPU check.
