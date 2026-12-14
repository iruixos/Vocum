![Vocum](resources/vocum-header.png)

# Vocum

Vocum turns a physical microphone into **Vocum Microphone**, a noise-filtered input for calls, recording, and streaming on Linux. A small speech model runs on your NVIDIA GPU. Audio stays on your machine, and the model ships with the app. [Control panel screenshot](resources/preview.png) · [1.2.2 release notes](RELEASE_NOTES_1.2.2.md)

## Install

Vocum targets x86-64 CachyOS and Bazzite desktops. You need a working NVIDIA driver with CUDA support for compute capability 5.2 or newer, plus a PipeWire session managed by WirePlumber. Run `nvidia-smi -L` in your desktop terminal to check that the driver sees your GPU.

### Flatpak

On CachyOS or in Bazzite Desktop Mode, install the downloaded bundle from a terminal. Then open **Vocum** from the application menu.

```sh
flatpak install --user ./Vocum-1.2.2-x86_64-v3.flatpak
flatpak run com.iruixos.Vocum --check
```

This build requires an **x86-64-v3 CPU**. On either distribution, run `/lib64/ld-linux-x86-64.so.2 --help` and look for `x86-64-v3 (supported, searched)`. The Flatpak uses the Freedesktop 25.08 runtime and the NVIDIA extension matching your host driver. Flatpak can download these from Flathub. After a driver update, reboot and run `flatpak update` if the CUDA check fails.

Vocum connects to your desktop’s PipeWire socket to read your selected input and publish **Vocum Microphone**. You can check the inputs it sees with `flatpak run com.iruixos.Vocum --list-inputs`. Changes to **At login** go through your desktop’s background portal.

### AppImage

**For CachyOS laptops and desktops**, the system-libraries AppImage uses the machine's own Qt, KDE and audio libraries. Its Vocum executables target baseline x86-64. This build needs glibc 2.43 or later, Qt 6.12 or later in the Qt 6 series, and a C++ runtime providing `GLIBCXX_3.4.35`. Run these commands from the directory containing the download.

```sh
sudo pacman -S --needed qt6-base qt6-svg kdbusaddons kwindowsystem gst-plugins-base-libs pipewire-audio wireplumber
chmod +x ./Vocum-1.2.2-x86_64-system-libs.AppImage
./Vocum-1.2.2-x86_64-system-libs.AppImage --version
./Vocum-1.2.2-x86_64-system-libs.AppImage --check
./Vocum-1.2.2-x86_64-system-libs.AppImage
```

`--version` checks that the application starts. `--check` runs the noise filter on the NVIDIA GPU. Once both work, you can add this file to Gear Lever.

**For x86-64-v3 systems**, the larger AppImage includes Qt, KDE and audio libraries. It also requires glibc 2.43 or later. Check glibc with `getconf GNU_LIBC_VERSION` and CPU support with the loader command under Flatpak.

```sh
chmod +x ./Vocum-1.2.2-x86_64-v3.AppImage
./Vocum-1.2.2-x86_64-v3.AppImage --check
./Vocum-1.2.2-x86_64-v3.AppImage
```

For microphone discovery, append `--list-inputs`. On a desktop without FUSE, add `--appimage-extract-and-run` before any Vocum arguments. **At login** saves the absolute AppImage path and remembers whether to use extraction. If you move the file, launch it from its new home and turn **At login** off and back on. When switching package formats, turn off **At login** in the previous copy before enabling it in the new one.

### CachyOS

The prebuilt 1.2.2 pacman package also requires **x86-64-v3**. On a compatible CPU, install it from the download directory.

```sh
sudo pacman -U ./vocum-1.2.2-1-x86_64.pkg.tar.zst
```

### Bazzite

In Desktop Mode on a Bazzite NVIDIA image, download the release asset named `vocum-1.2.2.tar.gz`. Build and install the RPM from a host terminal in the download directory.

```sh
tar -xzf vocum-1.2.2.tar.gz
cd vocum-1.2.2
./packaging/rpm/build.sh
rpm-ostree install ./vocum-1.2.2-1.fc*.x86_64.rpm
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

Choose **Theme** to change the control panel and system tray icon while filtering. Vocum 1.2.2 adds **Studio 1978**, **Sakura**, **Obsidian**, **Synthesizer**, **Northern Lights** and **Deep Space** alongside **Dark**, **Retro Terminal**, **Aero** and **Vapourwave**.

The new themes have animated headers. Motion pauses when the panel is hidden. Vocum respects the desktop’s reduced motion preference when available through Qt and the KDE setting that disables animations. The footer shows the installed version. Click the animated **by iruixos** credit to open [iruixos](https://iruixos.com).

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

From the repository, use the command for your target. The `vocum-1.2.2-portable-source.tar.gz` archive includes the Flatpak and both AppImage recipes.

| Target | Build command | Build environment |
| --- | --- | --- |
| Flatpak using the KDE SDK | `./packaging/flatpak/build.sh` | Flatpak, flatpak-builder and a Flathub remote. The script builds Vocum inside the KDE 6.11 SDK. The resulting package uses the KDE runtime and its CPU baseline. |
| Flatpak using local libraries | `./packaging/flatpak/build-local.py` | Arch or CachyOS with the native build dependencies, Python 3, Flatpak, `rsvg-convert` (librsvg) and the installed Freedesktop 25.08 runtime. This is the recipe used for the v3 bundle. |
| AppImage | `./packaging/appimage/build.py --runtime /path/to/runtime-x86_64` | Arch or CachyOS with the native build dependencies, Python 3.11+, squashfs-tools and an executable standalone x86-64 Type 2 AppImage runtime. [Upstream runtime](https://github.com/AppImage/type2-runtime/releases) |
| AppImage using system libraries | `./packaging/appimage/build.py --system-libs --runtime /path/to/runtime-x86_64` | Same dependencies, plus GNU binutils. The builder checks the CPU requirements of both Vocum executables. |

The system-libraries 1.2.2 release was built with `CXX='g++ -fuse-ld=lld -Wa,-march=generic64+ibt'` and the upstream x86-64 Type 2 runtime at revision `fedfad5`. The builder checks the linked machine code in the control panel and audio engine before creating the image.

The local-library builders derive the artifact’s CPU label from the packages they include. Building on a system with a lower CPU baseline and older glibc can widen AppImage compatibility.

## License and credits

The MIT license covers Vocum’s code, model weights, kernel, documentation, and project artwork. Third-party components retain their own licenses. The package installs notices under `/usr/share/licenses/vocum/`. [MIT license](LICENSE) · [Third-party credits](THIRD-PARTY.md) · [Provenance review](PROVENANCE.md)
