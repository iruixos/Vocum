![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 13

## What’s new

- **Fewer false starts from wind.** With **Automatic** sensitivity and **Reduce rumble below 70 Hz** enabled, a low gust is less likely to open the microphone or keep it open after speech. Word endings keep their usual hold and fade. This adds no audio buffering.
- **Clearer meters.** The Input and Filtered readings now show quiet peaks below −60 dBFS. A reading of **−∞** means the entire measured interval was silent. The bars keep their existing range.

## Try it with a desk fan

Start filtering at **85%**. In **Settings → Voice & Filter**, choose **Automatic** and turn on **Reduce rumble below 70 Hz**. Speak softly, then pause with the fan running. Compare **Input** with **Filtered**. If a call still activates while Filtered stays silent, check the call’s selected microphone and voice activity settings.

This works best for low air pressure changes. Stronger gusts can still be audible as the gate fades after speech. Broadband wind noise or a fan motor tone can also get through. Moving the microphone out of direct airflow or fitting a windscreen can help. Existing settings carry over.

[Voice controls](engine/VOICE.md) · [Calls and Discord](README.md#voice-calls-and-discord) · [AppImage updates](README.md#appimage-updates)
