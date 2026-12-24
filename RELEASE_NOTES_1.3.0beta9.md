![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 9

[Download the portable AppImage](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-9/Vocum-1.3.0beta9-x86_64.AppImage) · [Checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-9/Vocum-1.3.0beta9-x86_64.AppImage.sha256) · [Call setup](https://github.com/iruixos/Vocum/blob/beta-1.3.0-9/README.md#voice-calls-and-discord) · [Stable release](https://github.com/iruixos/Vocum/releases/latest)

## What’s new

- **Cleaner muting.** Temporal and Classic keep fully muted blocks silent, even next to a loud sound. Raw headphone monitoring now handles invalid samples from an input device.
- **Lower CPU use with speakers.** Echo cancellation looks for the playback delay more efficiently. Large PipeWire buffers have room for the samples left over between processing blocks.
- **Consistent live changes.** The filter, your headphones and Vocum Sampler use the same settings for each audio block. Quiet meters and artwork skip redundant redraws.
- **Device selection.** Opening Settings cancels a pending login start. Refresh remembers a disconnected microphone until you reconnect it or choose another. Automatic GPU selection tries the next compatible card if the first cannot open. Explicit selections stay pinned.
- **AppImage updates.** Switching from this beta to stable starts with filtering off so you can confirm the microphone. Vocum checks that the audio helper can load before offering to restart into a recent build.

## Testing the beta

1. Put on headphones. Compare **Raw input** and **Filtered** in **Settings → Voice & Filter**. Mute the device and speak again after unmuting. Try both Temporal and Classic.
2. Turn off Listen before testing speaker echo cancellation. Check quiet speech and the first words after a pause. Nearby voices can still come through.
3. Use a separate copy of the AppImage for version changes. Finish your call before restarting and check your selected microphone afterwards. Keep a copy of Beta 9 to return to it.
4. [Report a problem](https://github.com/iruixos/Vocum/issues/new) with your desktop, GPU model, microphone and settings. Keep recordings and device identifiers private.

## Compatibility and updates

Use Linux x86-64 with glibc 2.39 or newer, an NVIDIA CUDA driver, PipeWire and WirePlumber. The [system-libraries edition](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-9/Vocum-1.3.0beta9-x86_64-system-libs.AppImage) uses host Qt, KDE and audio libraries. The [v3 download](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-9/Vocum-1.3.0beta9-x86_64-v3.AppImage) preserves the update path for earlier installations. Automatic updates stay in the installed edition and only move forward. If an older release only offers a v3 bundle, switching from the standard bundle requires a compatible system and your explicit confirmation.

[Version picker](https://github.com/iruixos/Vocum/blob/beta-1.3.0-9/README.md#choose-a-version) · [Voice processing notes](https://github.com/iruixos/Vocum/blob/beta-1.3.0-9/engine/VOICE.md) · [Vocum source](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-9/vocum-1.3.0beta9.tar.gz) · [Third-party sources](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-9/Vocum-1.3.0beta9-third-party-sources.tar)
