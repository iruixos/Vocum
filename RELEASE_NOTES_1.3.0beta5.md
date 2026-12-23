![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 5

[Download the portable AppImage](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64.AppImage) · [Checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64.AppImage.sha256) · [Call setup](https://github.com/iruixos/Vocum/blob/beta-1.3.0-5/README.md#voice-calls-and-discord) · [Stable release](https://github.com/iruixos/Vocum/releases/latest)

## What’s new

**Try Settings → Voice → Use call settings → Save settings.** Vocum can now quiet the gaps between words and even out your speaking volume before your audio reaches a call. Both options start off. You can change them while filtering.

- **Input sensitivity** opens the microphone for speech. Choose Automatic, set a manual opening level, or keep it always open. Watch the meter as you speak.
- **Automatic gain control** raises quiet speech, reduces loud speech and limits peaks. It leaves the physical microphone volume alone. A separate low cut can reduce desk rumble.
- **Speaker echo** now checks for a matching playback delay and reacts to volume changes and speaker distortion. Enable it separately in Filter when using speakers. It pauses while you listen.
- **[Aero glass](https://github.com/iruixos/Vocum/blob/beta-1.3.0-5/README.md#aero-glass)** adds a reflective dial, glossy controls and a glass frame. Choose Aero in Settings → Themes. With desktop blur unavailable, the frame stays opaque.

## Testing the beta

1. Keep stable separate. Stop any other Vocum filter, select your mic, leave **Temporal** at **85%** and start filtering. Save the call settings and select **Vocum Microphone** in your calling app.
2. In Discord, turn off duplicate processing and set the manual voice activity threshold low enough for quiet words. [See the setup guide](https://github.com/iruixos/Vocum/blob/beta-1.3.0-5/README.md#voice-calls-and-discord).
3. Type during a pause, start a sentence quietly, then move closer. Compare **Always open** if speech starts late. To check speaker echo, leave listening off and have someone speak while you interrupt.
4. [Report a problem](https://github.com/iruixos/Vocum/issues) with the model, strength, voice settings, microphone, headphones or speakers, GPU and PipeWire buffer size if known. Keep private recordings out of reports.

Vocum detects speech without recognizing individual speakers. Other people in the room can still come through. Distorted playback and changes in speaker position can leave audible echo.

## Compatibility and updates

Use Linux x86-64 with glibc 2.39 or newer, an NVIDIA CUDA driver, PipeWire and WirePlumber. The [system-libraries edition](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64-system-libs.AppImage) uses host Qt, KDE and audio libraries. The [v3 download](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64-v3.AppImage) preserves the update path for earlier installations. Keep one edition. Enable **Include pre-releases** in Updates to find signed previews.

[Voice processing notes](https://github.com/iruixos/Vocum/blob/beta-1.3.0-5/engine/VOICE.md) · [Vocum source](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/vocum-1.3.0beta5.tar.gz) · [Third-party sources](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-third-party-sources.tar)
