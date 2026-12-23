<p align="center">
  <img src="resources/vocum-icon.png" alt="Vocum icon" width="104" height="104" />
</p>

<h1 align="center">Vocum</h1>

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
  <a href="https://github.com/iruixos/Vocum/releases/tag/beta-1.3.0-1">
    <img src="resources/readme-header-beta.png" alt="Download Vocum 1.3.0 Beta 1 on GitHub" width="100%" />
  </a>
</p>

<p align="center">
  <strong>Vocum 1.3.0 Beta 1 is ready to test.</strong><br />
  Type while you talk. Does <strong>Temporal</strong> cut keyboard noise without clipping your voice?
</p>

<p align="center">
  <a href="https://github.com/iruixos/Vocum/releases/tag/beta-1.3.0-1"><strong>Download&nbsp;Beta&nbsp;1</strong></a> ·
  <a href="https://github.com/iruixos/Vocum/blob/beta-1.3.0-1/README.md#quick-start">Quick&nbsp;start</a> ·
  <a href="https://github.com/iruixos/Vocum/issues/new?title=%5Bbeta-1.3.0-1%5D%20">Share&nbsp;feedback</a> ·
  <a href="#install">Install&nbsp;stable</a>
</p>

---

<p align="center">
  <img src="resources/preview.png" alt="Vocum control panel with noise suppression set to 85% and separate input and filtered audio meters." width="550" />
</p>

Vocum turns a physical microphone into **Vocum Microphone**, a noise-filtered input for calls, recording, and streaming on Linux. A small speech model runs on your NVIDIA GPU. Audio stays on your machine, and the model ships with the app.

**Vocum 1.2.4** tests the signed AppImage update from 1.2.3. Audio processing and settings are unchanged. [Release notes](https://github.com/iruixos/Vocum/releases/tag/release-1.2.4) · [How updates work](#appimage-updates) · [Latest release on GitHub](https://github.com/iruixos/Vocum/releases/latest)

## Install

Vocum targets x86-64 CachyOS and Bazzite desktops. You need a working NVIDIA driver with CUDA support for compute capability 5.2 or newer, plus a PipeWire session managed by WirePlumber. Run `nvidia-smi -L` in your desktop terminal to check that the driver sees your GPU.

### Bundled AppImage (recommended)

The [bundled AppImage](https://vocum.app/downloads/#bundled) includes Qt, KDE and audio libraries. Choose this build on Bazzite or CachyOS if your CPU supports **x86-64-v3** and you have **glibc 2.43 or later**. Your desktop can keep its own Qt version, including Qt 6.11.2.

Check CPU support with `/lib64/ld-linux-x86-64.so.2 --help` and look for `x86-64-v3 (supported, searched)`. Check glibc with `getconf GNU_LIBC_VERSION`. On a v3 CPU with an older glibc, try [Flatpak](#flatpak).

In Desktop Mode, open a terminal in the download folder. The `--check` command tests the filter on your GPU.

```sh
chmod +x ./Vocum-1.2.4-x86_64-v3.AppImage
./Vocum-1.2.4-x86_64-v3.AppImage --check
./Vocum-1.2.4-x86_64-v3.AppImage
```

For microphone discovery, append `--list-inputs`. On a desktop without FUSE, add `--appimage-extract-and-run` before any Vocum arguments. **At login** saves the absolute AppImage path and remembers whether to use extraction. If you move the file, launch it from its new home and turn **At login** off and back on. When switching package formats, turn off **At login** in the previous copy before enabling it in the new one.

### AppImage with system libraries

The smaller [system-libs AppImage](https://vocum.app/downloads/#appimage) uses the machine's own Qt, KDE and audio libraries. Its Vocum executables target baseline x86-64. This build needs glibc 2.43 or later, Qt 6.12 or later in the Qt 6 series, and a C++ runtime providing `GLIBCXX_3.4.35`. On CachyOS, run these commands from your download folder.

```sh
sudo pacman -S --needed qt6-base qt6-svg kdbusaddons kwindowsystem gst-plugins-base-libs pipewire-audio wireplumber
chmod +x ./Vocum-1.2.4-x86_64-system-libs.AppImage
./Vocum-1.2.4-x86_64-system-libs.AppImage --version
./Vocum-1.2.4-x86_64-system-libs.AppImage --check
./Vocum-1.2.4-x86_64-system-libs.AppImage
```

`--version` checks that the application starts. `--check` runs the noise filter on the NVIDIA GPU. Once both work, you can add this file to Gear Lever.

If a terminal reports a missing `Qt_6.12` version, use the bundled AppImage on a compatible CPU. For older CPUs, consider building from source. The system-libs AppImage explains incompatible Qt versions at launch. On a desktop it tries KDialog, Zenity and then notify-send. These tools are optional. Login startup uses a notification only. Terminal diagnostics keep the original loader error.

### AppImage updates

**From 1.2.3**, open your existing AppImage. Wait for the startup check or click the version and choose **Check for updates**. Once the update is ready, choose **Restart & install** after your call. Confirm that Vocum reopens as **1.2.4** and displays the update test notes.

**From 1.2.2 or earlier**, quit Vocum, download the matching 1.2.3 or newer AppImage from [GitHub Releases](https://github.com/iruixos/Vocum/releases), and make it executable. Replace the old file at the same path to preserve **At login**. You can also use a fixed name like `~/Applications/Vocum.AppImage` and enable login again. Check the version inside the app even if the filename contains an earlier version.

- Click the version in the footer or choose **Updates…** in the tray. **Check for updates** works even if you turn automatic checks off.
- **Check and download at startup** is on by default. The first check runs after three seconds. **Repeat** defaults to **Every 6 hours**, including while hidden in the tray. Choose **Never** for startup only, or repeat every 1, 6, 12 or 24 hours. An automatic failure stays quiet. A manual check shows the reason.
- **Include pre-releases** is off by default. Enabling it checks recent signed previews as well as the stable release. Turning it off clears an offered preview. If one is already installed, Vocum waits for a newer stable build.
- Downloads run in the background. When a verified update is ready, the version pulses until installation, or stays highlighted if you prefer reduced motion. **Later** keeps the download, pauses further checks and lets the current session continue. A hidden or minimized window waits for you to reopen it. Quitting normally never installs an update.
- **Restart & install** temporarily disconnects Vocum Microphone. Wait until your call or recording ends. Filtering starts off unless you explicitly choose **Resume filtering after restart**. Listening always starts off. A successful restart shows the new version and its scrollable release notes once.

Updates use GitHub Releases over HTTPS. The updater sends no microphone audio, device list or preferences. Like other downloads, the connection exposes your IP address and the requested filenames to GitHub. The AppImage checks the signed release information, matches its own edition and verifies the file before requesting a restart. A failed launch triggers an attempt to restore the previous copy. If Vocum cannot safely update, use a manual download.

For in-app updates, keep a single executable file in a local folder you own, with neither the file nor the folder writable by other users. The filesystem must support atomic exchange. The helper uses `/usr/bin/python3` (3.10+) and `/usr/bin/openssl` (3+). Without them you can still run Vocum. The updater stores its download and recovery state in a private `.vocum-update-*` folder beside the AppImage.

Flatpak, pacman, RPM and source installs use their usual upgrade method. The version button provides guidance for these installations. [Maintainer instructions and offline update tests](UPDATES.md)

### Flatpak

On CachyOS or in Bazzite Desktop Mode, install the downloaded bundle from a terminal. Then open **Vocum** from the application menu.

```sh
flatpak install --user ./Vocum-1.2.4-x86_64-v3.flatpak
flatpak run com.iruixos.Vocum --check
```

This build requires an **x86-64-v3 CPU**. The Flatpak uses the Freedesktop 25.08 runtime and the NVIDIA extension matching your host driver. Flatpak can download these from Flathub. After a driver update, reboot and run `flatpak update` if the CUDA check fails.

Vocum connects to your desktop’s PipeWire socket to read your selected input and publish **Vocum Microphone**. You can check the inputs it sees with `flatpak run com.iruixos.Vocum --list-inputs`. Changes to **At login** go through your desktop’s background portal.

### CachyOS

To make your own pacman package, build from the release source on CachyOS. Install the local package from your build directory.

```sh
./build.sh
sudo pacman -U ./vocum-1.2.4-1-x86_64.pkg.tar.zst
```

### Build an RPM for Bazzite

In Desktop Mode on a Bazzite NVIDIA image, download the release asset named `vocum-1.2.4.tar.gz`. Build and install the RPM from a host terminal in the download directory.

```sh
tar -xzf vocum-1.2.4.tar.gz
cd vocum-1.2.4
./packaging/rpm/build.sh
rpm-ostree install ./vocum-1.2.4-1.fc*.x86_64.rpm
```

The builder uses Podman to download a Fedora environment matching your host release and build a native RPM. Reboot after installation, then open Vocum from the desktop application menu. Physical Bazzite hardware validation is still pending. Local RPM upgrades are manual. To remove it, run `rpm-ostree uninstall vocum` and reboot. [Bazzite package layering guide](https://docs.bazzite.gg/Installing_and_Managing_Software/rpm-ostree/)

## Set up your microphone

1. Open **Vocum**, select your physical microphone, and click **Start filtering**. The panel shows the GPU name when the filter is ready.
2. In your call or recording app, choose **Vocum Microphone** as the input. If the app was already open, reopen its input-device menu.
3. To hear what others will hear, select headphones as your desktop output and check **Listen to filtered microphone**. While speaking, move **Noise suppression** to 0% to hear the original signal. Raise it until background noise fades and your consonants still sound clear.
4. Uncheck **Listen to filtered microphone** to end playback. Your calling app keeps receiving the filtered audio.

**Hide to tray** keeps Vocum running on desktops with a system tray. **Stop filtering** or closing the window releases the microphone and GPU. Vocum remembers your input and suppression strength. Listening starts off each session.

### Startup and appearance

Under **At login**, choose **Don’t start** (the default), **Open Vocum** to open the idle panel, or **Start filtering** to use your saved microphone and strength automatically. If the saved microphone takes time to appear, Vocum waits about 20 seconds before opening the panel for you to choose an input.

Choose **Theme** to change the control panel and system tray icon while filtering. Vocum includes **Studio 1978**, **Sakura**, **Obsidian**, **Synthesizer**, **Northern Lights** and **Deep Space** alongside **Dark**, **Retro Terminal**, **Aero** and **Vapourwave**.

The six themes added in 1.2.2 have animated headers. Motion pauses when the panel is hidden. Vocum respects the desktop’s reduced motion preference when available through Qt and the KDE setting that disables animations. The footer shows the installed version and opens [Updates](#appimage-updates). Click the animated **by iruixos** credit to open [iruixos](https://iruixos.com).

Vocum remembers your theme across upgrades, even when new themes change the menu order. If you open a version that does not recognize your saved theme, it displays Dark and keeps your preference until you choose a theme. Native installs and AppImages share settings for the same user. Flatpak keeps its own settings.

[![Vocum panels and tray icons for Studio 1978, Sakura, Obsidian, Synthesizer, Northern Lights and Deep Space, shown with sample devices and levels.](resources/preview-themes.png)](resources/preview-themes.png)

## What the filter handles

The model listens for short impacts like key presses, key releases and desk taps, and for sustained noise such as vacuum motors, fans, and airflow. It works locally in 10 ms steps. Existing suppression settings carry over. Try the default **85%** with headphones, then increase it if the room is still too loud. Lower it if soft consonants start to disappear.

The model was trained on synthetic English speech and simulated noise. A loud click directly over a word can still come through, as can music and other voices. [Model notes and measurements](engine/MODEL.md)

## Troubleshooting

| Symptom | First check |
| --- | --- |
| CUDA fails to start | Run `vocum --check` to exercise the bundled model and see the driver or GPU error. |
| Your physical mic is missing | Run `vocum --list-inputs` in the same desktop session. Reconnect the mic and click **Refresh**. |
| Your calling app cannot find Vocum | Start filtering, then run `wpctl status` and look for **Vocum Microphone** under sources. For a PulseAudio client, check `pactl list short sources` and the PipeWire PulseAudio service. |

## Build from source

The build uses a C++20 compiler, Make, pkg-config, Qt 6, KDE Frameworks 6 (KDBusAddons and KWindowSystem), PipeWire, and GStreamer FFT. On CachyOS, install `base-devel` and the dependencies in `PKGBUILD`. Then build and run the panel from the project directory.

```sh
make -j2
./build/vocum
```

Run `./build.sh` as a regular user to create a CachyOS binary package and matching source package. The Bazzite build script produces a binary RPM and source RPM. Normal builds use the checked-in model weights and CUDA kernel. The model notes include instructions for retraining and rebuilding the kernel.

### Rebuild the portable packages

From the repository, use the command for your target. The `vocum-1.2.4.tar.gz` archive includes all packaging recipes and the update tests.

| Target | Build command | Build environment |
| --- | --- | --- |
| Flatpak using the KDE SDK | `./packaging/flatpak/build.sh` | Flatpak, flatpak-builder and a Flathub remote. The script builds Vocum inside the KDE 6.11 SDK. The resulting package uses the KDE runtime and its CPU baseline. |
| Flatpak using local libraries | `./packaging/flatpak/build-local.py` | Arch or CachyOS with the native build dependencies, Python 3, Flatpak, `rsvg-convert` (librsvg) and the installed Freedesktop 25.08 runtime. This is the recipe used for the v3 bundle. |
| AppImage | `./packaging/appimage/build.py --runtime /path/to/runtime-x86_64` | Arch or CachyOS with the native build dependencies, Python 3.11+, OpenSSL 3, squashfs-tools and an executable standalone x86-64 Type 2 AppImage runtime. [Upstream runtime](https://github.com/AppImage/type2-runtime/releases) |
| AppImage using system libraries | `./packaging/appimage/build.py --system-libs --runtime /path/to/runtime-x86_64` | Same dependencies, plus GNU binutils. The builder checks the CPU requirements of both Vocum executables. |

The system-libraries 1.2.4 release was built with `CXX='g++ -fuse-ld=lld -Wa,-march=generic64+ibt'` and the upstream x86-64 Type 2 runtime at revision `fedfad5`. The builder checks the linked machine code in the control panel and audio engine before creating the image.

The local-library builders derive the artifact’s CPU label from the packages they include. Building on a system with a lower CPU baseline and older glibc can widen AppImage compatibility.

Run `python3 -B packaging/appimage/test_apprun.py` to check launcher diagnostics and argument handling with simulated desktop tools. The tests need no GPU, audio session or graphical desktop.

## License and credits

The MIT license covers Vocum’s code, model weights, kernel, documentation, and project artwork. Third-party components retain their own licenses. The package installs notices under `/usr/share/licenses/vocum/`. [MIT license](LICENSE) · [Third-party credits](THIRD-PARTY.md) · [Provenance review](PROVENANCE.md)
