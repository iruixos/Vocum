![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 7

[Download the portable AppImage](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-7/Vocum-1.3.0beta7-x86_64.AppImage) · [Checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-7/Vocum-1.3.0beta7-x86_64.AppImage.sha256) · [Call setup](https://github.com/iruixos/Vocum/blob/beta-1.3.0-7/README.md#voice-calls-and-discord) · [Stable release](https://github.com/iruixos/Vocum/releases/latest)

## What’s new

**Put on headphones and press Listen before starting the filter.** You’ll hear your raw microphone privately. Start filtering to hear the difference, or switch between **Raw input** and **Filtered** in **Settings → Voice & Filter**. Switching headphones leaves your call on Vocum’s processed output.

- **Suppression now controls the gaps between words.** With automatic sensitivity, lowering it below 85% lets more room sound through. At 0% the noise filter and automatic gate let the room through. A manual threshold, echo cancellation, low cut, gain and volume still apply.
- **Choose your NVIDIA GPU** in Settings → Microphone. Vocum remembers the card even if the device order changes.
- **Microphone volume** reaches +24 dB. Above +12 dB, check for distortion and make sure your voice is comfortable for other listeners.
- **Updates** shows the V for your current theme. **Compatibility** lists Linux requirements, the Vocum wiki and a link to report issues. **About** links to both contributor profiles.

## Testing the beta

1. With headphones on, compare raw and filtered input. In Voice & Filter, choose **Use call settings** and try typing at 0%, 50% and 85%. Speak between pauses. Nearby voices can still come through.
2. Use **Cancel** to restore your previous sound or **Save settings** to keep it. Try this outside a call first. Live edits affect everyone who hears Vocum Microphone.
3. Stop listening before testing **Cancel speaker echo**. Listening pauses cancellation. [Set up Discord](https://github.com/iruixos/Vocum/blob/beta-1.3.0-7/README.md#voice-calls-and-discord).
4. [Report a problem](https://github.com/iruixos/Vocum/issues/new) with your desktop, GPU model, microphone and settings. Keep private recordings and device identifiers out of reports.

## Compatibility and updates

Use Linux x86-64 with glibc 2.39 or newer, an NVIDIA CUDA driver, PipeWire and WirePlumber. The [system-libraries edition](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-7/Vocum-1.3.0beta7-x86_64-system-libs.AppImage) uses host Qt, KDE and audio libraries. The [v3 download](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-7/Vocum-1.3.0beta7-x86_64-v3.AppImage) preserves the update path for earlier installations. Keep one edition. Enable **Include pre-releases** in Updates to find signed previews.

[Voice processing notes](https://github.com/iruixos/Vocum/blob/beta-1.3.0-7/engine/VOICE.md) · [Vocum source](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-7/vocum-1.3.0beta7.tar.gz) · [Third-party sources](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-7/Vocum-1.3.0beta7-third-party-sources.tar)
