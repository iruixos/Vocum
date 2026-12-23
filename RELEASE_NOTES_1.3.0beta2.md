![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 2

[Bundled AppImage](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-2/Vocum-1.3.0beta2-x86_64-v3.AppImage) · [Checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-2/Vocum-1.3.0beta2-x86_64-v3.AppImage.sha256) · [Quick start](https://github.com/iruixos/Vocum/blob/beta-1.3.0-2/README.md#quick-start) · [Stable release](https://github.com/iruixos/Vocum/releases/latest)

## What’s new

**Orbit** is the new default window. Turn the ring, drag the centre up or down, or use the arrow keys to set suppression. Double-click to return to 85%.

- Prefer a horizontal window? Choose **Settings → Appearance → Dock**. Collapse it to keep the level meter, listening and filtering controls handy.
- Try **Skyline** or **The Developer** under **Themes**. The Developer has 16 highlight colours and accepts custom hex values. Cancel restores your previous look.
- To keep filtering when you click ×, enable **Settings → Startup → Minimise to tray when closing**. It starts off. Use **Quit Vocum Beta** in the tray to exit. Without a tray, closing still exits.
- The footer links open Vocum.app, iruixos and the update window. Both website links are also in About.

Beta 2 keeps Beta 1’s Temporal and Classic filters. Stop filtering before changing microphone, filter or speaker echo. Listening starts off each session.

## Testing the beta

1. Save the beta separately from stable. Stop filtering in any other copy. Both publish **Vocum Microphone**.
2. Select your microphone and start Temporal at **85%**. Use headphones for **Listen**. Talk while typing, switch layouts and make sure filtering continues.
3. Collapse Dock and reopen Vocum. Check your layout, colour and meter preferences. Try closing the window with the tray setting on and off.
4. To compare filters, stop filtering and select **Classic**. Other people speaking nearby can still come through.

Please [report issues](https://github.com/iruixos/Vocum/issues) with your desktop, display scaling, layout and theme. For sound problems, include your microphone, GPU, model, strength and PipeWire quantum if known.

## Compatibility and updates

This Linux x86-64 pre-release requires an NVIDIA CUDA GPU, PipeWire and WirePlumber. The bundled AppImage needs an x86-64-v3 CPU and glibc 2.43 or later. The [system libraries build](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-2/Vocum-1.3.0beta2-x86_64-system-libs.AppImage) uses host Qt, KDE and audio libraries. Check its [checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-2/Vocum-1.3.0beta2-x86_64-system-libs.AppImage.sha256).

Click the version and enable **Include pre-releases** for signed previews. To switch back, disable beta login, quit the beta and open your saved stable AppImage.

[Model and test notes](https://github.com/iruixos/Vocum/blob/beta-1.3.0-2/engine/TEMPORAL.md) · [Source archive](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-2/vocum-1.3.0beta2.tar.gz)
