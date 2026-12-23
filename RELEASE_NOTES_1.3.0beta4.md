![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 4

[Download the portable AppImage](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-4/Vocum-1.3.0beta4-x86_64.AppImage) · [Checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-4/Vocum-1.3.0beta4-x86_64.AppImage.sha256) · [Setup guide](https://github.com/iruixos/Vocum/blob/beta-1.3.0-4/README.md#install) · [Stable release](https://github.com/iruixos/Vocum/releases/latest)

## What’s new

**One download for more Linux desktops.** The recommended AppImage runs on baseline x86-64 with glibc 2.39 or newer, down from 2.43. It includes Qt, KDE and the PipeWire client libraries. Existing v3 and system-libraries installations keep their own update paths.

- **Microphones.** Vocum picks up the desktop’s default input on first use. If your saved microphone disappears, Vocum waits for you to reconnect it or select a replacement. Duplicate device IDs and Vocum’s own virtual mic are excluded.
- **Recovery.** If the audio helper stalls during startup or filtering, Vocum stops the session and lets you retry. If listening cannot be confirmed, Vocum closes the audio session so playback cannot continue unnoticed.
- **Dock on KDE Wayland.** Switching layouts, folding Dock and returning from Settings now account for differences in how Qt versions handle window focus.
- **Startup checks.** Run the AppImage with `--check-runtime` to test its libraries without using a microphone or GPU. The launcher now identifies missing graphics and audio dependencies. Use `--check` to test Temporal on your NVIDIA GPU.

## Testing the beta

1. Save the portable download and its checksum together, separate from stable. Verify the checksum and make the AppImage executable. If FUSE is unavailable, add `--appimage-extract-and-run` before any Vocum options.
2. Stop any other Vocum filter. Check the selected microphone, start Temporal at **85%** and select **Vocum Microphone** in your calling app. Try typing while speaking. The Temporal and Classic models are unchanged. Nearby voices can still come through.
3. Switch between Orbit and Dock. Fold Dock, open Settings and close it again. Check that the controls stay visible and your call keeps receiving audio.
4. Outside a call, unplug the selected USB mic, then reconnect it and refresh. Confirm that Vocum never switches to another microphone on its own.

[Report a problem](https://github.com/iruixos/Vocum/issues) with your distribution, X11 or Wayland session, desktop scale, GPU and `--check-runtime` result. Leave private recordings and device IDs out of public reports.

## Compatibility and updates

The bundle requires a CUDA-capable NVIDIA GPU and driver, PipeWire and WirePlumber. We checked X11 and Wayland using Debian 13, Ubuntu 24.04, 26.04 and 26.10, Fedora 44 and 45, and Arch Linux libraries. Separate virtual machines tested FUSE on a CPU without AVX. Bazzite coverage used Fedora 45 with `/home` linked to a separate Btrfs `/var/home`. Native Bazzite testing remains open. GPU filtering ran on CachyOS. Ubuntu 22.04 and Debian 12 are below the bundled glibc requirement.

Keep one copy. Choose the [system-libraries edition](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-4/Vocum-1.3.0beta4-x86_64-system-libs.AppImage) only with compatible Qt 6.8+, KDE and audio libraries. The [v3 file](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-4/Vocum-1.3.0beta4-x86_64-v3.AppImage) exists for previous bundled installations. Enable **Include pre-releases** under **Settings → Updates** to find signed previews. To return to stable, disable any beta login action, quit Vocum Beta and launch your saved stable copy.

[Vocum source](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-4/vocum-1.3.0beta4.tar.gz) · [Third-party sources](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-4/Vocum-1.3.0beta4-third-party-sources.tar)
