![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 8

[Download the portable AppImage](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-8/Vocum-1.3.0beta8-x86_64.AppImage) · [Checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-8/Vocum-1.3.0beta8-x86_64.AppImage.sha256) · [Call setup](https://github.com/iruixos/Vocum/blob/beta-1.3.0-8/README.md#voice-calls-and-discord) · [Stable release](https://github.com/iruixos/Vocum/releases/latest)

## What’s new

- **Choose an earlier version.** Click the version in the footer and select **Choose version…**. Enable **Include pre-releases** to see older betas alongside stable releases. Vocum verifies the selected build before asking you to restart.
- **Try four new themes.** Choose Celestial, Singularity, Reference or Mastering in **Settings → Themes**. Each has its own ribbon V across Orbit, Dock, the compact strip and the tray.
- **Hear the start of your next sentence.** Automatic gain remembers your voice level through a short pause and restores it gradually once speech resumes. The Temporal and Classic models are unchanged.
- **Vocum Sampler integration.** If you use the separate recorder, it can save the microphone, Voice & Filter settings, GPU selection and operating system with each pair. Vocum itself starts no recording.

## Testing the beta

1. Put on headphones. In **Settings → Voice & Filter**, enable automatic gain, speak quietly, pause for a second and speak again. Compare **Raw input** and **Filtered**. Nearby voices can still come through.
2. Try a new theme in Orbit, then switch to Dock and fold it. In Mastering, the coloured meter shows your filtered audio level independently of the suppression percentage.
3. To test a downgrade, use a separate copy of the AppImage and finish your call first. Restarting replaces that file and leaves filtering off. Earlier versions may lack the picker. Keep a copy of Beta 8 to return to it.
4. [Report a problem](https://github.com/iruixos/Vocum/issues/new) with your desktop, GPU model, microphone and settings. Keep recordings and device identifiers private.

## Compatibility and updates

Use Linux x86-64 with glibc 2.39 or newer, an NVIDIA CUDA driver, PipeWire and WirePlumber. The [system-libraries edition](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-8/Vocum-1.3.0beta8-x86_64-system-libs.AppImage) uses host Qt, KDE and audio libraries. The [v3 download](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-8/Vocum-1.3.0beta8-x86_64-v3.AppImage) preserves the update path for earlier installations. Automatic updates stay in the installed edition and only move forward. If an older release only offers a v3 bundle, switching from the standard bundle requires a compatible system and your explicit confirmation.

[Version picker](https://github.com/iruixos/Vocum/blob/beta-1.3.0-8/README.md#choose-a-version) · [Voice processing notes](https://github.com/iruixos/Vocum/blob/beta-1.3.0-8/engine/VOICE.md) · [Vocum source](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-8/vocum-1.3.0beta8.tar.gz) · [Third-party sources](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-8/Vocum-1.3.0beta8-third-party-sources.tar)
