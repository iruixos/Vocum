![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 15

## What’s new

- **Cadence is the new default.** Classic has been removed. If you used Classic, your next launch switches that profile to Cadence and keeps your microphone, processing GPU and suppression level. If you chose Temporal, you stay on Temporal. For CPU filtering, use Cadence with **Automatic** GPU selection.
- **Prefer nearby speech** is a new option under Automatic sensitivity. After a clear phrase, it makes much quieter voices less likely to reopen your mic. It uses relative volume and can miss soft words, so it starts off.
- **Hear what the filter changes.** Stop filtering and open **Settings → Mic check**. Stay quiet for two seconds, then speak for eight. Play the original and filtered takes through headphones. See how the background and spoken levels changed and check for clipping.
- **Mute without disconnecting.** Use the microphone button, tray menu or **Ctrl+Shift+M** while Vocum has focus. Vocum Microphone stays connected and sends silence. Unmuting starts with fresh audio. Mute only covers Vocum’s virtual input.
- **Spot dropouts during a call.** Mic check also shows processing time, late blocks, underruns and dropped samples. If shorter buffers repeatedly struggle, Vocum temporarily requests normal buffers and retries once the stream settles. Your microphone and filter stay the same.
- **Safer startup.** Login entries distinguish the beta from the stable app. An in-place channel change leaves the other profile’s microphone alone.

## Try a mic check

Choose your input and filter first. For a desk fan, try Cadence at 85%, Automatic sensitivity and rumble reduction. Start the check and say a sentence that begins softly. Listen for the start of the first word and the noise in the pause.

Both takes stay in memory. Capture closes before playback and never creates a virtual microphone. Clear the check or leave the page to erase it. The numbers compare matching parts of your local recording. They cannot measure Discord’s voice activation, network delay or speech intelligibility.

## For scripts

`--check` now tests Cadence, just like `--check-cadence`. Use `--check-temporal` for the CUDA-only filter. The old `--check-classic` option is retired.

[Voice controls](engine/VOICE.md) · [Calls and Discord](README.md#voice-calls-and-discord) · [AppImage updates](README.md#appimage-updates)
