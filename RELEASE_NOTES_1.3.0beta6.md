![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 6

[Download the portable AppImage](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-6/Vocum-1.3.0beta6-x86_64.AppImage) · [Checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-6/Vocum-1.3.0beta6-x86_64.AppImage.sha256) · [Call setup](https://github.com/iruixos/Vocum/blob/beta-1.3.0-6/README.md#voice-calls-and-discord) · [Stable release](https://github.com/iruixos/Vocum/releases/latest)

## What’s new

**Open Settings → Voice & Filter and put on headphones.** Select **Listen** to hear your filtered microphone while you adjust it. You can try this from standby without sending audio to other apps.

- **Microphone volume** makes your voice quieter or louder after automatic gain. Click the dB value to reset it to 0 dB. Your hardware level stays the same.
- **Try changes live.** Switch between Temporal and Classic, change suppression, or adjust sensitivity, automatic gain, low cut and echo cancellation during a call. A running call hears the changes too.
- **Save settings** keeps your changes. Cancel, Escape or × restores the previous sound and listening state. A standby preview always ends when you leave Settings.
- **Aero** now has a light blue selection with dark text in drop-down lists. On supported Wayland desktops, the window title bars show the Vocum V.

## Testing the beta

1. Quit any other beta. Choose your microphone, open **Voice & Filter**, use headphones and select **Listen**. Start with Temporal at 85%. Try **Use call settings**, then adjust the volume while speaking.
2. Cancel and reopen Settings to check the old values. Try again and save. Start filtering and choose **Vocum Microphone** in your call. [Set up Discord](https://github.com/iruixos/Vocum/blob/beta-1.3.0-6/README.md#voice-calls-and-discord).
3. Stop listening before testing **Cancel speaker echo**. Listening pauses cancellation. Nearby voices can still come through.
4. [Report a problem](https://github.com/iruixos/Vocum/issues) with the edition, theme, desktop, microphone and settings you used. Keep private audio out of reports.

## Compatibility and updates

Use Linux x86-64 with glibc 2.39 or newer, an NVIDIA CUDA driver, PipeWire and WirePlumber. The [system-libraries edition](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-6/Vocum-1.3.0beta6-x86_64-system-libs.AppImage) uses host Qt, KDE and audio libraries. The [v3 download](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-6/Vocum-1.3.0beta6-x86_64-v3.AppImage) preserves the update path for earlier installations. Keep one edition. Enable **Include pre-releases** in Updates to find signed previews.

[Voice processing notes](https://github.com/iruixos/Vocum/blob/beta-1.3.0-6/engine/VOICE.md) · [Vocum source](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-6/vocum-1.3.0beta6.tar.gz) · [Third-party sources](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-6/Vocum-1.3.0beta6-third-party-sources.tar)
