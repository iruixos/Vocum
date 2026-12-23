![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 3

[Bundled AppImage](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-3/Vocum-1.3.0beta3-x86_64-v3.AppImage) · [Checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-3/Vocum-1.3.0beta3-x86_64-v3.AppImage.sha256) · [Quick start](https://github.com/iruixos/Vocum/blob/beta-1.3.0-3/README.md#quick-start) · [Stable release](https://github.com/iruixos/Vocum/releases/latest)

## What’s new

**Dock now opens as a wide panel on KDE Wayland.** Switching from Orbit used to leave Dock in a tall window with some controls off the right edge. Choose **Settings → Appearance → Dock** and save to try it.

- Use the up arrow to collapse Dock to a strip. Opening and closing Settings keeps it collapsed.
- On narrow displays, the controls wrap and the microphone, filter and output stack vertically. You can reach both ends of the signal path without scrolling sideways.
- Switch layouts while filtering. Both audio models are unchanged from Beta 2.

## Testing the beta

1. Keep your stable AppImage. Quit any running copy of Vocum Beta from its tray menu and stop filtering in other copies.
2. Start filtering with **Temporal** at **85%**. Switch from Orbit to Dock and check that you can see **Vocum Microphone**, the filter button and Settings.
3. Collapse Dock, open Settings and cancel. Expand Dock again and switch back to Orbit. Check that your voice comes through throughout.
4. If you tile your windows, try Dock in a narrow column. Try **The Developer** at **100%** suppression too.

Please [report issues](https://github.com/iruixos/Vocum/issues) with your desktop, display scaling, theme and a screenshot of the whole window. Mention whether the window was tiled.

## Compatibility and updates

This Linux x86-64 pre-release requires an NVIDIA CUDA GPU, PipeWire and WirePlumber. The bundled AppImage needs an x86-64-v3 CPU and glibc 2.43 or later. The [system libraries build](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-3/Vocum-1.3.0beta3-x86_64-system-libs.AppImage) uses host Qt, KDE and audio libraries. Check its [checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-3/Vocum-1.3.0beta3-x86_64-system-libs.AppImage.sha256).

Click the version and enable **Include pre-releases** for signed previews. To switch back, disable beta login, quit the beta and open your saved stable AppImage.

[Model and test notes](https://github.com/iruixos/Vocum/blob/beta-1.3.0-3/engine/TEMPORAL.md) · [Source archive](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-3/vocum-1.3.0beta3.tar.gz)
