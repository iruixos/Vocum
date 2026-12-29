![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 14

## What’s new

- **Quieter pauses with a desk fan.** With **Automatic** sensitivity and **Reduce rumble below 70 Hz** enabled, Vocum recognises more of the uneven sound of air moving across the mic. It also checks for the higher sounds in a quiet word so you can start speaking over the fan.
- **Fewer false starts from sniffs.** The same settings help reject a short hiss when the microphone is closed. Once you’re speaking, the breath check steps aside so sounds like “s” and “f” can finish naturally.

Both checks use audio already available to the filter and add no extra buffering.

## Try it on a call

1. Choose **Cadence** at **85%**. In **Settings → Voice & Filter**, select **Automatic** sensitivity and enable **Reduce rumble below 70 Hz**.
2. Speak softly, pause, then speak again. **Input** can still show the fan. **Filtered** shows what goes to **Vocum Microphone**. A reading of **−∞** means that interval was silent.
3. If your call shows activity while **Filtered** stays silent, check the microphone selected in the call and its voice activity settings.

Existing settings carry over. **Manual**, **Always open** and **Automatic** with rumble reduction off keep their previous behaviour. Strong gusts and some sniffs can still come through, especially during speech and its short fade. If air is blowing straight at the capsule, moving the mic or fitting a windscreen can help.

[Voice controls](engine/VOICE.md) · [Calls and Discord](README.md#voice-calls-and-discord) · [AppImage updates](README.md#appimage-updates)
