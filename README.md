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

**Vocum 1.3.0 Beta 5** adds automatic input sensitivity, speech gain and a rumble filter. Speaker echo cancellation checks whether the microphone picks up playback. [Set up Discord](#voice-calls-and-discord) · [Preview Aero glass](#aero-glass) · [Check your Linux desktop](#install)

[**Download the portable AppImage**](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64.AppImage) · [Checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64.AppImage.sha256) · [What changed](RELEASE_NOTES_1.3.0beta5.md)

**Orbit** is the default. Drag the centre of the dial or turn the ring to change suppression. For a horizontal panel, select **Settings → Appearance → Dock** and save. The up arrow folds it into a compact strip. You can switch layouts while filtering.

[![Dock showing the filter and a sample microphone](resources/preview-dock.png)](resources/preview-dock.png)

**Temporal** targets typing noise during speech. Choose **Classic** for the 1.2.4 noise model. Both work with the new [local speech and echo detectors](engine/VOICE.md). Nearby voices can still come through.

[Beta 5 on GitHub](https://github.com/iruixos/Vocum/releases/tag/beta-1.3.0-5) · [Quick start](#quick-start) · [Release notes](RELEASE_NOTES_1.3.0beta5.md) · [Measurements](engine/TEMPORAL.md) · [Stable release](https://github.com/iruixos/Vocum/releases/latest) · [Build from source](#build-from-source)

## Quick start

1. Keep your stable AppImage. Save the [bundled beta](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64.AppImage) and its [checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64.AppImage.sha256) in a separate folder. [Check compatibility and run it](#bundled-appimage-recommended).
2. Stop filtering in any other Vocum window. Select your **Input microphone**, leave **Temporal** at **85%** and select **Start filtering**. Choose **Vocum Microphone** in your voice chat app.
3. Try **Settings → Voice → Use call settings → Save settings**. With headphones connected, click **Listen**. Read a sentence while typing, pause and start again quietly. Try **Always open** to compare the beginning of each word.
4. Listen for the start and end of words, quiet syllables, harsh key releases and pauses that still contain noise. [Share feedback](https://github.com/iruixos/Vocum/issues) with the chosen filter, strength, mic, GPU and PipeWire buffer size if known. Keep recordings private unless everyone in them agreed to share them.

The beta has separate preferences and a separate login entry. All copies use the same virtual microphone. To go back, turn off any beta login action, stop the beta and open your stable copy. A new beta profile starts with automatic updates, listening and speaker echo off.

## Install

Use the **bundled x86-64 AppImage** on a Linux desktop with glibc 2.39 or newer, Fontconfig, OpenGL/EGL, a PipeWire session with WirePlumber, and a working NVIDIA CUDA driver. The kernel targets compute capability 5.2 or newer. Run `getconf GNU_LIBC_VERSION` and `nvidia-smi -L` to check the host. The AppImage supplies Qt, KDE and the audio client libraries. Your system supplies the graphics driver, sound server and device access.

| Desktop | Compatibility checks from the Beta 4 packaging work |
| --- | --- |
| [Ubuntu](https://ubuntu.com/about/release-cycle) 24.04 LTS, 26.04 LTS and 26.10 | Tested the bundled build with each release’s libraries and PipeWire server. Use it on Mint 22.x with an Ubuntu 24.04 base too. |
| [Debian 13](https://www.debian.org/releases/trixie/) | Build environment for all three files. Tested both bundled and system library loading. |
| Fedora 44 and 45 | Tested with each release’s libraries and PipeWire server. |
| [Bazzite](https://docs.bazzite.gg/Installing_and_Managing_Software/AppImage/) | Use Desktop Mode. Tested a Fedora 45 environment with `/home` linked to `/var/home`. A native Bazzite installation still needs confirmation. |
| Arch Linux and CachyOS | Tested a separate Arch library set and a CachyOS desktop with a GeForce RTX 5080. |

The isolated environments exercised X11 and Wayland windows, the updater’s file lock, simulated microphones and missing-driver handling. Separate virtual machines tested FUSE as an ordinary user on a CPU without AVX, including a Fedora 45 guest with a separate Btrfs `/var/home`. The CUDA and filtering checks ran on CachyOS with private audio graphs. Mint is a compatibility target based on Ubuntu. Ubuntu 22.04 and Debian 12 have older glibc versions and fail the bundled runtime check.

### Bundled AppImage (recommended)

Save the [AppImage](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64.AppImage) and its [checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64.AppImage.sha256) to a folder you own. In that folder, run the following commands.

```sh
app=Vocum-1.3.0beta5-x86_64.AppImage
sha256sum -c "$app.sha256" &&
  chmod +x "$app" &&
  "./$app" --check-runtime &&
  "./$app" --check &&
  "./$app"
```

Stop if the checksum fails. `--check-runtime` tests the app, helper and PipeWire client modules without opening your mic or using CUDA. It prints the loaded Qt and PipeWire client versions. `--check` tests Temporal on the GPU. Use `--check-classic` for Classic or `--list-inputs` to inspect PipeWire sources.

If [FUSE is unavailable](https://docs.appimage.org/user-guide/troubleshooting/fuse.html), run `"./$app" --appimage-extract-and-run`. Put options such as `--check-runtime` after that flag. The login entry and updater remember extraction mode. To move the AppImage, first turn off **At login**, move it and re-enable the setting in its new location.

### AppImage with system libraries

The [smaller system-libs file](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64-system-libs.AppImage) and [checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64-system-libs.AppImage.sha256) are for desktops that already provide compatible Qt 6.8+ with SVG and the appropriate Wayland or XCB plugins, KDE Frameworks 6 (KDBusAddons and KWindowSystem), GStreamer FFT, PipeWire and a recent C++ runtime. Test it with `--check-runtime`. If any library is missing, use the bundled build. On a read-only system such as Bazzite, keep the bundled file in your home directory.

Existing `x86_64-v3` installations can still update. The [v3 download](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-5/Vocum-1.3.0beta5-x86_64-v3.AppImage) contains the same baseline code and libraries as the recommended bundle and keeps its own updater identity. New installations only need one AppImage.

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

On first use, Vocum prefers the desktop’s default input if PipeWire reports an available match. Check the selection before pressing **Start filtering**. A saved microphone takes priority. If it disappears, reconnect it and refresh, or choose another input explicitly. Vocum excludes its own output and ambiguous duplicate device IDs.

Stop filtering to change the noise model or speaker echo cancellation. You can change strength, listening and the Voice page during a session. For a dry comparison use 0% suppression, Always open, and turn off automatic gain, low cut and speaker echo. The usual processing delay remains.

- **Temporal** looks at recent spectral and timing patterns to reduce clicks, fans and other non-speech sounds. Start at 85%. Increase it for a loud keyboard or lower it to protect very quiet speech.
- **Classic** runs the earlier model through the beta audio routing. Keep the stable AppImage for a comparison with the original routing as well.
- **Cancel speaker echo** uses a local copy of playback from your default output while filtering. It helps with audio that speakers feed back into your mic. Vocum discards the reference stream while you listen and resumes it afterwards. If playback is unavailable the noise filter still runs. To test echo cancellation, keep listening off and check the virtual microphone in a recording app.
- The optional desktop reference stays in memory. Vocum saves your device choice and settings. The app does not record conversations or enroll voices.

### Voice calls and Discord

1. In Vocum, start with **Temporal at 85%**. Open **Settings → Voice**, select **Use call settings**, then **Save settings**. This switches on automatic sensitivity and automatic gain at −22 dBFS. It leaves your physical input volume, rumble filter and speaker echo setting alone.
2. With headphones, leave speaker echo off. For speakers, stop filtering, select **Settings → Filter → Cancel speaker echo**, save and start again. Turn **Listen** off. Use your normal desktop output for the call so Vocum receives the right reference.
3. In Discord’s **Voice & Video** settings, select **Vocum Microphone** as the input. Set **Noise Suppression** to **None** and turn **Echo Cancellation** and **Automatic Gain Control** off where available. This avoids applying the same processing twice. [Discord voice settings](https://support.discord.com/hc/en-us/articles/360045138471-Discord-Voice-and-Video-Troubleshooting-Guide) · [Krisp FAQ](https://support.discord.com/hc/en-us/articles/360040843952-Krisp-FAQ)
4. For **Voice Activity**, turn off **Automatically determine input sensitivity**. Move the manual threshold low enough for your quietest words to trigger. Check the mic test and ask a friend whether the starts of words arrive clearly. Discord still controls when it transmits. **Push to Talk** is another option. [Discord input modes](https://support.discord.com/hc/en-us/articles/211376518-Voice-Input-Modes-101-Push-to-Talk-Voice-Activated)

[![Voice settings showing the level, opening threshold and current gain using example audio](resources/preview-voice.png)](resources/preview-voice.png)

| Voice control | How to adjust it |
| --- | --- |
| Input sensitivity | **Always open** is the default. **Automatic** listens for speech and follows the room level. **Manual** opens by level alone, even for a loud key. Move the threshold left to let quieter sounds through. |
| Live meter | Read the level after noise filtering and before gain. The marker shows the active opening threshold. The meter reflects saved settings. A closed gate fades to silence. Use a hardware mute for privacy. |
| Automatic gain control | Choose a speech target from −28 to −16 dBFS. Vocum limits peaks and adds at most 15 dB. If the input clips, lower gain on the microphone or audio interface. |
| Reduce low rumble | Try the 70 Hz filter for desk vibration or low-frequency hum. Turn it off if you prefer the bass in your voice. |

The new controls start off for existing users too. Saving applies them to the current session. Cancel discards the edits. Lowering the opening threshold cannot recover sounds already removed by the noise model.

### Startup and appearance

Open the gear for **Settings**. Save your changes or cancel to restore your previous look.

| Page | What to try |
| --- | --- |
| Appearance | Switch between **Orbit** and **Dock**, choose segmented or continuous meters and reduce motion. The peak readings keep updating. |
| Themes | Preview **Dark**, **Skyline**, **The Developer**, **Retro Terminal**, **Aero**, **Vapourwave**, **Synthesizer** or **Northern Lights**. |
| Microphone | Refresh your physical input list and check the name of the virtual microphone. |
| Filter | Compare models, adjust suppression and choose whether to cancel speaker echo. |
| [Voice](#voice-calls-and-discord) | Adjust sensitivity, speech gain and low rumble while filtering. |
| Startup | Choose a login action and decide whether closing the window hides Vocum in the tray. |
| Updates | Set the check interval, opt into pre-releases or open the update window. |
| [About](resources/preview-about.png) | See the running version, audio backend, credits and the [Latin origin of Vocum](https://en.wiktionary.org/wiki/vox#Latin). |

[![Appearance settings with Orbit and Dock](resources/preview-appearance.png)](resources/preview-appearance.png)

**Using the dial.** Turn the outer ring or drag the centre vertically. Arrow keys change the value by one point. Hold Shift for five, or use Page Up and Page Down for ten. Double-click to reset to 85%. The bars show input and filtered peaks in dBFS. The artwork follows the filtered level. Reduce motion keeps it still. Vocum also respects supported desktop motion preferences.

**Changing colours.** Skyline uses the waterfront from LinkWatch and DiskLens. The Developer starts with Axi Gold. Choose [**Highlight colour**](resources/preview-highlights.png) for all 16 presets, including Sakura Pink, Magenta, Forest Green and Garnet Red, or enter a six-digit `#RRGGBB` value. The selected fill stays exact. Small text and meter lines can use a lighter shade for readability. If a saved theme is unavailable, Vocum displays Dark and remembers the previous ID until you choose a theme.

[![The Developer and the theme gallery](resources/preview-themes.png)](resources/preview-themes.png)

#### Aero glass

Choose **Settings → Themes → Aero**, then **Save settings**. The glass frame picks up the colours behind the window. Orbit adds a reflective dial, and Dock keeps the glass when folded. The device controls sit on a light panel for legibility.

[![Aero in Orbit on a KDE Wayland test desktop with background blur](resources/preview-aero.png)](resources/preview-aero.png)

Vocum requests background blur from the compositor. On KDE, enable the **Blur** desktop effect. If the desktop cannot provide blur, Vocum paints an opaque blue frame. Your desktop controls the title bar. [See Dock](resources/preview-aero-dock.png) · [See Settings](resources/preview-aero-settings.png)

#### Startup

**At login.** Choose **Don’t start** (the default), **Open Vocum** or **Start filtering**. Automatic filtering waits up to about 20 seconds for the saved microphone. The beta has its own login entry and settings. Native beta builds and beta AppImages share a profile. Flatpak keeps its own settings.

**Closing the window.** By default × exits. Enable **Minimise to tray when closing** to keep Vocum running. The tray icon restores the window. **Stop filtering** releases the microphone and GPU. **Quit Vocum Beta** stops filtering and exits. Closing still exits if there is no tray. Vocum reopens the window if the tray disappears while the window is hidden.

The footer links open [Vocum.app](https://vocum.app/), [iruixos](https://iruixos.com) and [Updates](#appimage-updates). In compact Dock, use the gear or expand the strip to reach the footer.

## What the filter handles

Both filters process 48 kHz audio locally in 10 ms steps. A quiet keyboard between words and a click directly over a consonant are different tests. Results vary with the voice, keyboard and microphone position. People talking nearby, music and loud impacts can still pass through. The offline speaker experiment is separate from the app.

[Voice controls and echo tests](engine/VOICE.md) · [Temporal training and evaluation](engine/TEMPORAL.md) · [Classic model](engine/MODEL.md)

## Troubleshooting

| Symptom | First check |
| --- | --- |
| Quiet words start late | Compare Always open, then lower suppression. If Vocum sounds clear locally, lower the calling app’s activation threshold. |
| Volume rises and falls | Disable the calling app’s gain control. Compare with automatic gain off in Vocum. Avoid boosting a mic that already clips. |
| A caller hears themselves | Turn Listen off, check the default speaker output and look for Playback connected. Lower speaker volume if it distorts. |
| AppImage fails to open | Run it in a terminal with `--check-runtime`. For a FUSE error use `--appimage-extract-and-run --check-runtime`. For missing Qt or KDE libraries use the bundled edition. |
| `libOpenGL.so.0` missing | Check `libopengl0` on Debian or Ubuntu, `libglvnd-opengl` on Fedora, or `libglvnd` on Arch and CachyOS. The AppImages rely on the desktop’s graphics libraries. |
| `GLIBCXX` or `CXXABI` version missing | Use the bundled download for its C++ runtime. For a `GLIBC` error, check the desktop’s glibc version against the 2.39 minimum. |
| Saved mic unavailable | Reconnect it, then select **Refresh**. A duplicate device ID is unsafe for automatic selection. |
| Audio helper stops responding | Check the device, PipeWire and NVIDIA driver, then start again. Vocum stops the session if startup stalls, audio events stop or it cannot confirm a listening change. |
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

Beta 5 targets AppImage. The other packaging recipes share installed names with stable. Run `./build.sh` as a regular user to create a CachyOS binary package and matching source package. The Bazzite build script produces a binary RPM and source RPM. Normal builds use the checked-in model weights and CUDA kernel. The model notes include instructions for retraining and rebuilding the kernel.

### Rebuild the portable packages

See [Build and check](UPDATES.md#build-and-check) for the Debian 13 build dependencies, the pinned upstream AppImage runtime, the isolated release builder and the component source archive. The builder checks the CPU target, library paths and glibc imports of the files that actually ship. The native `packaging/appimage/build.py` builder can also use the package stack installed on Arch or CachyOS. Host packages can raise its minimum CPU and glibc requirements.

For a KDE SDK Flatpak use `./packaging/flatpak/build.sh` with Flatpak Builder and Flathub. The local-library recipe in `packaging/flatpak/build-local.py` requires Arch or CachyOS, Flatpak, `rsvg-convert` and the Freedesktop 25.08 runtime. These are separate builds.

## License and credits

The MIT license covers Vocum’s code, model weights, kernel, documentation, and project artwork. Third-party components retain their own licenses. The package installs notices under `/usr/share/licenses/vocum/`. [MIT license](LICENSE) · [Third-party credits](THIRD-PARTY.md) · [Provenance review](PROVENANCE.md)
