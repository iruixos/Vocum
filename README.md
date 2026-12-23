<h1 align="center">
  <img src="resources/readme-header-beta.png" alt="Vocum Beta" width="100%" />
</h1>

<p align="center">
  <strong>Filter microphone noise in real time on Linux with your NVIDIA GPU.</strong>
</p>

<p align="center">
  <a href="https://vocum.app/"><img src="https://img.shields.io/badge/website-vocum.app-00a884?style=flat-square" alt="Visit vocum.app" /></a>
  <a href="https://github.com/iruixos/Vocum/releases/latest"><img src="https://img.shields.io/github/v/release/iruixos/Vocum?style=flat-square&amp;color=00a884&amp;display_name=release" alt="Latest stable Vocum release" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/github/license/iruixos/Vocum?style=flat-square&amp;color=f07832" alt="MIT license" /></a>
  <a href="https://github.com/iruixos/Vocum/releases"><img src="https://img.shields.io/github/downloads/iruixos/Vocum/total?style=flat-square&amp;color=00a884" alt="Total downloads of GitHub release assets" /></a>
</p>

<p align="center">
  <img src="resources/preview-beta.png" alt="Orbit with the Temporal filter at 85%, speaker echo off and a sample USB microphone." width="438" />
</p>

Vocum turns a physical microphone into **Vocum Microphone**, a noise-filtered input for calls, recording, and streaming on Linux. The speech model runs on your NVIDIA GPU. Audio stays on your machine, and the model ships with the app.

**1.3.0 Beta 3** fixes Dock on KDE Wayland. Choose **Settings → Appearance → Dock** and save to open a horizontal panel. Click the up arrow for a compact strip. On narrow displays the controls wrap to fit.

**Orbit** remains the default. Drag the centre of the dial or turn the ring to change suppression. You can switch layouts while filtering.

[![Dock showing the filter and a sample microphone](resources/preview-dock.png)](resources/preview-dock.png)

The audio engine is unchanged from Beta 1. **Temporal** targets typing noise during speech. Choose **Classic** for the 1.2.4 model. Both filters can let nearby voices through. **Cancel speaker echo** can help when voices come through your computer speakers.

[Beta 3 on GitHub](https://github.com/iruixos/Vocum/releases/tag/beta-1.3.0-3) · [Quick start](#quick-start) · [Release notes](RELEASE_NOTES_1.3.0beta3.md) · [Measurements](engine/TEMPORAL.md) · [Stable release](https://github.com/iruixos/Vocum/releases/latest) · [Build from source](#build-from-source)

## Quick start

1. Keep your stable AppImage. Save the [bundled beta](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-3/Vocum-1.3.0beta3-x86_64-v3.AppImage) and its [checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-3/Vocum-1.3.0beta3-x86_64-v3.AppImage.sha256) in a separate folder. [Check compatibility and run it](#bundled-appimage-recommended).
2. Stop filtering in any other Vocum window. Select your **Input microphone**, leave **Temporal** at **85%** and select **Start filtering**. Choose **Vocum Microphone** in your voice chat app.
3. With headphones connected, click **Listen**. Type a short sentence while reading it aloud. Try **100%**, then stop filtering and repeat with **Classic** at the same strength.
4. Listen for the start and end of words, quiet syllables, harsh key releases and pauses that still contain noise. [Share feedback](https://github.com/iruixos/Vocum/issues) with the chosen filter, strength, mic, GPU and PipeWire buffer size if known. Keep recordings private unless everyone in them agreed to share them.

The beta has separate preferences and a separate login entry. Both editions use the same virtual microphone. To go back, turn off any beta login action, stop the beta and open your stable copy. A new beta profile starts with automatic updates, listening and speaker echo off.

## Install

Vocum targets x86-64 CachyOS and Bazzite desktops. You need a working NVIDIA driver with CUDA support for compute capability 5.2 or newer, plus a PipeWire session managed by WirePlumber. Run `nvidia-smi -L` in your desktop terminal to check that the driver sees your GPU.

### Bundled AppImage (recommended)

The bundled AppImage includes Qt, KDE and audio libraries. Choose this build on Bazzite or CachyOS if your CPU supports **x86-64-v3** and you have **glibc 2.43 or later**. Your desktop can keep its own Qt version, including Qt 6.11.2.

Check CPU support with `/lib64/ld-linux-x86-64.so.2 --help` and look for `x86-64-v3 (supported, searched)`. Check glibc with `getconf GNU_LIBC_VERSION`. For older systems, see [Build from source](#build-from-source).

In Desktop Mode, open a terminal in the download folder. The `--check` command tests the filter on your GPU.

```sh
sha256sum -c Vocum-1.3.0beta3-x86_64-v3.AppImage.sha256
chmod +x ./Vocum-1.3.0beta3-x86_64-v3.AppImage
./Vocum-1.3.0beta3-x86_64-v3.AppImage --check
./Vocum-1.3.0beta3-x86_64-v3.AppImage
```

For microphone discovery, append `--list-inputs`. On a desktop without FUSE, add `--appimage-extract-and-run` before any Vocum arguments. **At login** saves the absolute AppImage path and remembers whether to use extraction. If you move the file, launch it from its new home and turn **At login** off and back on. When switching package formats, turn off **At login** in the previous copy before enabling it in the new one.

### AppImage with system libraries

The smaller [system-libs AppImage](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-3/Vocum-1.3.0beta3-x86_64-system-libs.AppImage) uses the machine's own Qt, KDE and audio libraries. Its Vocum executables target baseline x86-64. This build needs glibc 2.43 or later, Qt 6.12 or later in the Qt 6 series, and a C++ runtime providing `GLIBCXX_3.4.35`. On CachyOS, run these commands from your download folder.

```sh
sudo pacman -S --needed qt6-base qt6-svg kdbusaddons kwindowsystem gst-plugins-base-libs pipewire-audio wireplumber
chmod +x ./Vocum-1.3.0beta3-x86_64-system-libs.AppImage
./Vocum-1.3.0beta3-x86_64-system-libs.AppImage --version
./Vocum-1.3.0beta3-x86_64-system-libs.AppImage --check
./Vocum-1.3.0beta3-x86_64-system-libs.AppImage
```

`--version` checks that the application starts. `--check` runs the noise filter on the NVIDIA GPU. Once both work, you can add this file to Gear Lever.

If a terminal reports a missing `Qt_6.12` version, use the bundled AppImage on a compatible CPU. For older CPUs, consider building from source. The system-libs AppImage explains incompatible Qt versions at launch. On a desktop it tries KDialog, Zenity and then notify-send. These tools are optional. Login startup uses a notification only. Terminal diagnostics keep the original loader error.

### AppImage updates

Use a separate AppImage for this pre-release. The same file can be replaced by a signed update when you choose **Restart & install**. Keep stable and beta in different locations. Beta settings live in the VocumBeta profile, even if a beta replaces a stable executable in place.

- Click the version in the footer, use **Settings → Updates** or choose **Updates…** in the tray. **Check for updates** works even if you turn automatic checks off.
- **Check and download at startup** starts off in this beta. If enabled, the first check runs after three seconds. **Repeat** defaults to **Every 6 hours**, including while hidden in the tray. Choose **Never** for startup only, or repeat every 1, 6, 12 or 24 hours. An automatic failure stays quiet. A manual check shows the reason.
- **Include pre-releases** is off by default. Enabling it checks recent signed previews as well as the stable release. Turning it off clears an offered preview. If one is already installed, Vocum waits for a newer stable build.
- Downloads run in the background. When a verified update is ready, the version pulses until installation, or stays highlighted if you prefer reduced motion. **Later** keeps the download, pauses further checks and lets the current session continue. A hidden or minimized window waits for you to reopen it. Quitting normally never installs an update.
- **Restart & install** temporarily disconnects Vocum Microphone. Wait until your call or recording ends. Filtering starts off unless you explicitly choose **Resume filtering after restart**. Listening always starts off. A successful restart shows the new version and its scrollable release notes once.

Updates use GitHub Releases over HTTPS. The updater sends no microphone audio, device list or preferences. Like other downloads, the connection exposes your IP address and the requested filenames to GitHub. The AppImage checks the signed release information, matches its own edition and verifies the file before requesting a restart. A failed launch triggers an attempt to restore the previous copy. If Vocum cannot safely update, use a manual download.

For in-app updates, keep a single executable file in a local folder you own, with neither the file nor the folder writable by other users. The filesystem must support atomic exchange. The helper uses `/usr/bin/python3` (3.10+) and `/usr/bin/openssl` (3+). Without them you can still run Vocum. The updater stores its download and recovery state in a private `.vocum-update-*` folder beside the AppImage.

Flatpak, pacman, RPM and source installs use their usual upgrade method. The version button provides guidance for these installations. [Maintainer instructions and offline update tests](UPDATES.md)

## Set up your microphone

**Noise filter** and **Cancel speaker echo** are available while stopped. Change suppression strength and monitoring during a session. At 0%, the noise filter passes the original signal with its normal delay. Turn echo cancellation off too for a dry comparison.

- **Temporal** looks at recent spectral and timing patterns to reduce clicks, fans and other non-speech sounds. Start at 85%. Increase it for a loud keyboard or lower it to protect very quiet speech.
- **Classic** runs the earlier model through the beta audio routing. Keep the stable AppImage for a comparison with the original routing as well.
- **Cancel speaker echo** uses a local copy of playback from your default output while filtering. It helps with audio that speakers feed back into your mic. Vocum discards the reference stream while you listen and resumes it afterwards. If playback is unavailable the noise filter still runs. To test echo cancellation, keep listening off and check the virtual microphone in a recording app.
- The optional desktop reference stays in memory. Vocum saves your device choice and settings. The app does not record conversations or enroll voices.

### Startup and appearance

Open the gear for **Settings**. Save your changes or cancel to restore your previous look. The audio controls remain locked during filtering except for strength and listening.

| Page | What to try |
| --- | --- |
| Appearance | Switch between **Orbit** and **Dock**, choose segmented or continuous meters and reduce motion. The peak readings keep updating. |
| Themes | Preview **Dark**, **Skyline**, **The Developer**, **Retro Terminal**, **Aero**, **Vapourwave**, **Synthesizer** or **Northern Lights**. |
| Microphone | Refresh your physical input list and check the name of the virtual microphone. |
| Filter | Compare models, adjust suppression and choose whether to cancel speaker echo. |
| Startup | Choose a login action and decide whether closing the window hides Vocum in the tray. |
| Updates | Set the check interval, opt into pre-releases or open the update window. |
| [About](resources/preview-about.png) | See the running version, audio backend, credits and the [Latin origin of Vocum](https://en.wiktionary.org/wiki/vox#Latin). |

[![Appearance settings with Orbit and Dock](resources/preview-appearance.png)](resources/preview-appearance.png)

**Using the dial.** Turn the outer ring or drag the centre vertically. Arrow keys change the value by one point. Hold Shift for five, or use Page Up and Page Down for ten. Double-click to reset to 85%. The bars show input and filtered peaks in dBFS. The artwork follows the filtered level. Reduce motion keeps it still. Vocum also respects supported desktop motion preferences.

**Changing colours.** Skyline uses the waterfront from LinkWatch and DiskLens. The Developer starts with Axi Gold. Choose [**Highlight colour**](resources/preview-highlights.png) for all 16 presets, including Sakura Pink, Magenta, Forest Green and Garnet Red, or enter a six-digit `#RRGGBB` value. The selected fill stays exact. Small text and meter lines can use a lighter shade for readability. If a saved theme is unavailable, Vocum displays Dark and remembers the previous ID until you choose a theme.

[![The Developer and the theme gallery](resources/preview-themes.png)](resources/preview-themes.png)

**At login.** Choose **Don’t start** (the default), **Open Vocum** or **Start filtering**. Automatic filtering waits up to about 20 seconds for the saved microphone. The beta has its own login entry and settings. Native beta builds and beta AppImages share a profile. Flatpak keeps its own settings.

**Closing the window.** By default × exits. Enable **Minimise to tray when closing** to keep Vocum running. The tray icon restores the window. **Stop filtering** releases the microphone and GPU. **Quit Vocum Beta** stops filtering and exits. Closing still exits if there is no tray. Vocum reopens the window if the tray disappears while the window is hidden.

The footer links open [Vocum.app](https://vocum.app/), [iruixos](https://iruixos.com) and [Updates](#appimage-updates). In compact Dock, use the gear or expand the strip to reach the footer.

## What the filter handles

Both filters process 48 kHz audio locally in 10 ms steps. A quiet keyboard between words and a click directly over a consonant are different tests. Results vary with the voice, keyboard and microphone position. People talking nearby, music and loud impacts can still pass through. The offline speaker experiment is separate from the app.

[Temporal training and evaluation](engine/TEMPORAL.md) · [Classic model](engine/MODEL.md)

## Troubleshooting

| Symptom | First check |
| --- | --- |
| CUDA fails to start | Run `vocum --check` to exercise the bundled model and see the driver or GPU error. |
| Your physical mic is missing | Run `vocum --list-inputs` in the same desktop session. Reconnect the mic and open **Settings → Microphone** and click **Refresh**. |
| Your calling app cannot find Vocum | Start filtering, then run `wpctl status` and look for **Vocum Microphone** under sources. For a PulseAudio client, check `pactl list short sources` and the PipeWire PulseAudio service. |

## Build from source

The build uses a C++20 compiler, Make, pkg-config, Qt 6, KDE Frameworks 6 (KDBusAddons and KWindowSystem), PipeWire, and GStreamer FFT. On CachyOS, install `base-devel` and the dependencies in `PKGBUILD`. Then build and run the panel from the project directory.

```sh
make -j2
./build/vocum
```

Run `make test` with Qt Test, Python 3, NumPy and OpenSSL installed. The panel tests use an isolated profile, sample audio events and local browser-link checks. They do not need a microphone.

Beta 3 targets AppImage. The other packaging recipes share installed names with stable. Run `./build.sh` as a regular user to create a CachyOS binary package and matching source package. The Bazzite build script produces a binary RPM and source RPM. Normal builds use the checked-in model weights and CUDA kernel. The model notes include instructions for retraining and rebuilding the kernel.

### Rebuild the portable packages

From the repository, use the command for your target. The `vocum-1.3.0beta3.tar.gz` archive includes all packaging recipes and the update tests.

| Target | Build command | Build environment |
| --- | --- | --- |
| Flatpak using the KDE SDK | `./packaging/flatpak/build.sh` | Flatpak, flatpak-builder and a Flathub remote. The script builds Vocum inside the KDE 6.11 SDK. The resulting package uses the KDE runtime and its CPU baseline. |
| Flatpak using local libraries | `./packaging/flatpak/build-local.py` | Arch or CachyOS with the native build dependencies, Python 3, Flatpak, `rsvg-convert` (librsvg) and the installed Freedesktop 25.08 runtime. This is the recipe used for the v3 bundle. |
| AppImage | `./packaging/appimage/build.py --runtime /path/to/runtime-x86_64` | Arch or CachyOS with the native build dependencies, Python 3.11+, OpenSSL 3, squashfs-tools and an executable standalone x86-64 Type 2 AppImage runtime. [Upstream runtime](https://github.com/AppImage/type2-runtime/releases) |
| AppImage using system libraries | `./packaging/appimage/build.py --system-libs --runtime /path/to/runtime-x86_64` | Same dependencies, plus GNU binutils. The builder checks the CPU requirements of both Vocum executables. |

The system-libraries beta build uses `CXX='g++ -fuse-ld=lld -Wa,-march=generic64+ibt'` and the upstream x86-64 Type 2 runtime at revision `fedfad5`. The builder checks the linked machine code in the control panel and audio engine before creating the image.

On build machines with v4-only dependencies, follow [the v3 library recipe](UPDATES.md#build-and-check) to keep the bundled preview compatible with the 1.2.4 audience.

The local-library builders derive the artifact’s CPU label from the packages they include. Building on a system with a lower CPU baseline and older glibc can widen AppImage compatibility.

Run `python3 -B packaging/appimage/test_apprun.py` to check launcher diagnostics and argument handling with simulated desktop tools. The tests need no GPU, audio session or graphical desktop.

## License and credits

The MIT license covers Vocum’s code, model weights, kernel, documentation, and project artwork. Third-party components retain their own licenses. The package installs notices under `/usr/share/licenses/vocum/`. [MIT license](LICENSE) · [Third-party credits](THIRD-PARTY.md) · [Provenance review](PROVENANCE.md)
