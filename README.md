<h1 align="center">
  <img src="resources/readme-header-1.3.0.png" alt="Vocum 1.3.0" width="100%" />
</h1>

<p align="center">
  <strong>Filter microphone noise in real time on Linux.</strong>
</p>

<p align="center">
  <a href="https://vocum.app/"><img src="https://img.shields.io/badge/website-vocum.app-00a884?style=flat-square" alt="Visit vocum.app" /></a>
  <a href="https://github.com/iruixos/Vocum/releases/latest"><img src="https://img.shields.io/github/v/release/iruixos/Vocum?style=flat-square&amp;color=00a884&amp;display_name=release" alt="Latest stable Vocum release" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/github/license/iruixos/Vocum?style=flat-square&amp;color=f07832" alt="MIT license" /></a>
  <a href="https://github.com/iruixos/Vocum/releases"><img src="https://img.shields.io/github/downloads/iruixos/Vocum/total?style=flat-square&amp;color=00a884" alt="Total downloads of GitHub release assets" /></a>
</p>

<p align="center">
  <img src="resources/preview-orbit.png" alt="Orbit with the Cadence filter at 85%, speaker echo off and a sample USB microphone." width="438" />
</p>

Vocum turns a physical microphone into **Vocum Microphone**, a noise-filtered input for calls, recording and streaming on Linux. Audio processing stays on your computer. **Cadence** is the default and runs with or without an NVIDIA GPU. **Temporal** requires CUDA.

**Vocum 1.3.0** adds CPU filtering, [Spectrum](#spectrum) and optional shared update choices with Verity. You can [compare ten seconds of your own voice](#mic-check-and-mute), mute a call without disconnecting and see when audio is dropping out. [Release notes](RELEASE_NOTES_1.3.0.md) · [Updates in Settings](resources/preview-updates.png)

[**Download the portable AppImage**](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/Vocum-1.3.0-x86_64.AppImage) · [Checksum](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/Vocum-1.3.0-x86_64.AppImage.sha256) · [What changed](RELEASE_NOTES_1.3.0.md)

Put on headphones and press **Listen** in standby to hear your raw microphone. Start filtering to hear the change, or switch sources in **Settings → Voice & Filter**. [Set up Discord](#voice-calls-and-discord) · [Preview Aero glass](#aero-glass) · [Check your Linux desktop](#install)

**Orbit** is the default. Drag the centre of the dial or turn the ring to change suppression. For a horizontal panel, select **Settings → Appearance → Dock** and save. The up arrow folds it into a compact strip. You can switch layouts while filtering.

[![Dock showing the filter and a sample microphone](resources/preview-dock.png)](resources/preview-dock.png)

Start at **85%** in a noisy room. Cadence replaces Classic, including in saved profiles. A saved Temporal choice stays on Temporal. Your microphone, GPU selection and suppression level stay in place.

[Vocum 1.3.0 on GitHub](https://github.com/iruixos/Vocum/releases/tag/release-1.3.0) · [Quick start](#quick-start) · [Release notes](RELEASE_NOTES_1.3.0.md) · [Cadence tests](engine/CADENCE.md#listening-and-measurements) · [Flatpak](#flatpak) · [Build from source](#build-from-source)

## Quick start

1. Save the [bundled AppImage](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/Vocum-1.3.0-x86_64.AppImage) and its [checksum](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/Vocum-1.3.0-x86_64.AppImage.sha256) in a folder you own. [Check compatibility and run it](#bundled-appimage-recommended).
2. Stop filtering in other copies. Select your physical **Input microphone**, put on headphones and press **Listen** on the main panel. You’ll hear your raw input. Press the same button again to stop.
3. Open **Settings → Voice & Filter**. Select **Cadence** at 85% and try **Use call settings**. Choose **Filtered** and press **Listen**. Switch between **Raw input** and **Filtered** as you type and speak. **Save settings** keeps your edits. Closing this private Settings preview stops it.
4. Select **Start filtering** and choose **Vocum Microphone** in your calling app. Listen for clipped syllables or keyboard clicks. [Share feedback](https://github.com/iruixos/Vocum/issues) with the model, suppression, mic, CPU or GPU and PipeWire buffer size if known. Keep recordings private unless everyone in them agreed to share.

**Coming from 1.2.4?** The stable app reads your existing settings. Check the microphone, suppression and login action. Listen to Cadence before your next call. If a specific GPU is no longer available, switch to **Automatic** to allow CPU processing.

**Coming from the beta?** The stable and beta profiles have separate settings and login entries. Disable the beta login action if you’re retiring that copy. Stop the beta, open stable and review the microphone and voice settings before enabling filtering. Both profiles publish the same virtual microphone name.

## Install

Use the **bundled x86-64 AppImage** on a Linux desktop with glibc 2.39 or newer, Fontconfig, OpenGL/EGL and a PipeWire session with WirePlumber. Check the host with `getconf GNU_LIBC_VERSION`. For Temporal you also need an NVIDIA CUDA driver with compute capability 5.2 or newer. Check it with `nvidia-smi -L`. Without CUDA, select **Cadence** and keep the processing GPU on **Automatic** before you start filtering. The AppImage supplies Qt, KDE and the audio client libraries. Your system supplies the graphics driver, sound server and device access.

| Desktop | Compatibility checks from the Beta 4 packaging work |
| --- | --- |
| [Ubuntu](https://ubuntu.com/about/release-cycle) 24.04 LTS, 26.04 LTS and 26.10 | Tested the bundled build with each release’s libraries and PipeWire server. Use it on Mint 22.x with an Ubuntu 24.04 base too. |
| [Debian 13](https://www.debian.org/releases/trixie/) | Build environment for all three files. Tested both bundled and system library loading. |
| Fedora 44 and 45 | Tested with each release’s libraries and PipeWire server. |
| [Bazzite](https://docs.bazzite.gg/Installing_and_Managing_Software/AppImage/) | Use Desktop Mode. Tested a Fedora 45 environment with `/home` linked to `/var/home`. A native Bazzite installation still needs confirmation. |
| Arch Linux and CachyOS | Tested a separate Arch library set and a CachyOS desktop with a GeForce RTX 5080. |

The isolated environments exercised X11 and Wayland windows, the updater’s file lock, simulated microphones and missing-driver handling. Separate virtual machines tested FUSE as an ordinary user on a CPU without AVX, including a Fedora 45 guest with a separate Btrfs `/var/home`. The CUDA and filtering checks ran on CachyOS with private audio graphs. Mint is a compatibility target based on Ubuntu. Ubuntu 22.04 and Debian 12 have older glibc versions and fail the bundled runtime check.

### Bundled AppImage (recommended)

Save the [AppImage](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/Vocum-1.3.0-x86_64.AppImage) and its [checksum](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/Vocum-1.3.0-x86_64.AppImage.sha256) to a folder you own. In that folder, run the following commands.

```sh
app=Vocum-1.3.0-x86_64.AppImage
sha256sum -c "$app.sha256" &&
  chmod +x "$app" &&
  "./$app" --check-runtime &&
  "./$app" --check-cadence &&
  "./$app"
```

Stop if the checksum fails. `--check-runtime` tests the app, helper and PipeWire client modules without opening your mic or using CUDA. It prints the loaded Qt and PipeWire client versions. `--check-cadence` runs a generated signal through Cadence and reports block time, processor and filter delay. The shorter `--check` also tests Cadence. Use `--check-temporal` to test Temporal on the GPU or `--list-inputs` to inspect PipeWire sources.

If [FUSE is unavailable](https://docs.appimage.org/user-guide/troubleshooting/fuse.html), run `"./$app" --appimage-extract-and-run`. Put options such as `--check-runtime` after that flag. The login entry and updater remember extraction mode. To move the AppImage, first turn off **At login**, move it and re-enable the setting in its new location.

### AppImage with system libraries

The [smaller system-libs file](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/Vocum-1.3.0-x86_64-system-libs.AppImage) and [checksum](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/Vocum-1.3.0-x86_64-system-libs.AppImage.sha256) are for desktops that already provide compatible Qt 6.8+ with SVG and the appropriate Wayland or XCB plugins, KDE Frameworks 6 (KDBusAddons and KWindowSystem), GStreamer FFT, PipeWire and a recent C++ runtime. Test it with `--check-runtime`. If any library is missing, use the bundled build. On a read-only system such as Bazzite, keep the bundled file in your home directory.

Existing `x86_64-v3` installations can still update. The [v3 download](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/Vocum-1.3.0-x86_64-v3.AppImage) contains the same baseline code and libraries as the recommended bundle and keeps its own updater identity. New installations only need one AppImage.

### Flatpak

Download the [x86-64 bundle](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/Vocum-1.3.0-x86_64.flatpak) and its [checksum](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/Vocum-1.3.0-x86_64.flatpak.sha256). Use the same installation scope as your existing Flatpak. For a new per-user install with the Freedesktop 25.08 runtime available, run these commands from the download folder.

```sh
sha256sum -c Vocum-1.3.0-x86_64.flatpak.sha256 &&
  flatpak install --user ./Vocum-1.3.0-x86_64.flatpak &&
  flatpak run com.iruixos.Vocum
```

The bundle keeps the existing `com.iruixos.Vocum` stable branch. Flatpak isolates the profile, supplies glibc and manages updates. For a standalone bundle, install the next verified bundle in the same scope to update. Cadence can run on the CPU. GPU acceleration also needs a matching NVIDIA runtime extension. Leave Vocum’s PipeWire socket access enabled.

### AppImage updates

**Optional Verity integration.** In Verity, open **Settings**, find Vocum and choose **Link…**. Review the starting channel and schedule. Open Settings → Updates in Vocum to change them from either app. Verity handles scheduled checks for linked AppImages. Keep Verity running for those checks. A manual check still works when checks are paused. Each installation needs separate confirmation.

- **Keep this version** holds just this copy. Selecting a specific version also creates a hold. Resume updates to follow the channel again.
- Pause checks for 6 or 12 hours, one day, one or two weeks, one calendar month or indefinitely. Resume a global pause in Verity. Any individual pause stays in effect.
- Back up your settings and data before going back. Older releases may lack fixes or use different settings. Builds without Verity support keep their own preferences. If a version has no updater, use Verity to resume or select a newer compatible version.

The link shares update preferences locally through **coordination v1**. Unlink in Verity to use the app’s independent settings again. Verity never accepts an installation path or executable instruction from this record. [Technical details](UPDATES.md#sharing-update-choices)

Choose **Restart & install** to replace the current AppImage with a verified update. To keep a separate beta, put it in another folder. Stable uses the `Vocum` settings profile and the beta uses `VocumBeta`.

- Click the version in the footer or choose **Updates…** in the tray to open [**Settings → Updates**](resources/preview-updates.png). From **About**, click **Updates**. You can check, download and choose a version without saving other edits or leaving Settings.
- **Check and download at startup** is on for a new independent stable AppImage profile. Saved choices take priority. If enabled, the first check runs after three seconds. **Repeat after startup** defaults to **Every 6 hours**, including while hidden in the tray. Choose **Never** for startup only, or repeat every 1, 6, 12 or 24 hours. An automatic failure stays quiet. A manual check shows the reason.
- **Include pre-releases** is off by default. Turn it on to check signed previews as well as stable releases. **Check for updates** and **Choose version…** use the selection on screen even with automatic checks off. **Save settings** keeps the schedule and channel. **Cancel** restores the saved preferences. Saving an opt-out clears an offered preview. If one is already installed, Vocum waits for a newer stable build.
- Downloads run in the background. When a verified update is ready, the version pulses until installation, or stays highlighted if you prefer reduced motion. **Later** keeps the download, pauses further checks and leaves Settings open. Choose **Review download** to return to the restart controls. A hidden or minimized window waits for you to reopen it. Quitting normally never installs an update.
- **Restart & install** temporarily disconnects Vocum Microphone. Wait until your call or recording ends. You can choose **Resume filtering after restart** for a newer version using the same profile. Switching channels or downgrading starts with filtering off. Listening always starts off. If you have unsaved edits, cancel the restart to save them first or explicitly discard them. A successful restart shows the release notes once over **Settings → Updates**.

Updates use GitHub Releases over HTTPS. The updater sends no microphone audio, device list or preferences. Like other downloads, the connection exposes your IP address and the requested filenames to GitHub. The AppImage checks the signed release information, matches its own edition and verifies the file before requesting a restart. A failed launch triggers an attempt to restore the previous copy. If Vocum cannot safely update, use a manual download.

For in-app updates, keep a single executable file in a local folder you own, with neither the file nor the folder writable by other users. The filesystem must support atomic exchange. The helper uses `/usr/bin/python3` (3.10+) and `/usr/bin/openssl` (3+). Without them you can still run Vocum. The updater stores its download and recovery state in a private `.vocum-update-*` folder beside the AppImage.

Flatpak, pacman, RPM and source installs use their usual upgrade method. The version button provides guidance for these installations. [Maintainer instructions and offline update tests](UPDATES.md)

#### Choose a version

Click the version in the footer and select **Choose version…**. The list shows up to ten other compatible, signed builds with stable releases first. Turn on **Include pre-releases** before opening the list to see betas too. Dates use local time. Use **Refresh** to check again.

1. Choose the version. **Prepare downgrade** checks the selected older file and downloads it if needed. **Prepare update** does the same for a newer build. You can keep using Vocum during the download.
2. Some older versions only have an **x86-64-v3** bundle. If the CPU and system libraries support it, you can explicitly switch the standard bundle to v3. Later automatic checks will follow v3. Automatic updates never change editions or downgrade. The system-libraries edition stays separate.
3. Finish calls and recordings. Quit any other copy of the destination version. Review both versions and choose **Later**, **Restart & downgrade** or **Restart & install**. Restarting replaces the AppImage in place. Filtering and listening stay off after a downgrade. Keep a separate copy if you want to switch back easily. Earlier builds may lack the version picker or ignore newer settings.

**Returning to 1.2.4** requires a compatible NVIDIA GPU. Its bundled AppImage also needs x86-64-v3 and glibc 2.43. The picker looks for a previous stable release even after a long run of previews. If a release is unavailable or no longer passes verification, keep your current build. Use **Refresh** to retry an incomplete list.

A linked version choice creates a hold in Verity. An independent installation may offer newer versions again on its next check. A beta-to-stable switch turns off preview checks in the beta profile. Review the stable profile’s own choices separately.

## Mic check and mute

Stop filtering and listening. Choose your microphone and filter, put on headphones and open **Settings → Mic check**. Start the check, stay quiet for two seconds, then speak for eight. Try a soft first word and leave a pause. Play both versions to hear what changed. Capture closes before playback. The check creates no virtual microphone and saves no audio file. Clear it or leave the page to erase both takes.

[![Mic check results and playback controls](resources/preview-mic-check.png)](resources/preview-mic-check.png)

During a call the same page shows processing time, late blocks, underruns and dropped samples. The timing covers the local audio engine. Your hardware, network and calling app add their own delay.

To **mute** while filtering, use the microphone button, the tray menu or **Ctrl+Shift+M** while Vocum has focus. Vocum Microphone stays connected and sends silence. The physical mic stays open. If an app uses the physical input directly, muting Vocum has no effect on it. To release the microphone, stop filtering and listening.

## Set up your microphone

On first use, Vocum prefers the desktop’s default input if PipeWire reports an available match. Check the selection before pressing **Start filtering**. A saved microphone takes priority. If it disappears, reconnect it and refresh, or choose another input explicitly. Vocum excludes its own output and ambiguous duplicate device IDs.

**[Reduce monitoring delay](resources/preview-gpu.png).** Stop filtering and listening. In **Settings → Microphone**, select **Request shorter PipeWire buffers**, save and start again. Vocum requests 128 frames at 48 kHz. PipeWire chooses the actual size for the graph. Shorter buffers increase scheduling load. After repeated dropouts, Vocum temporarily requests the normal size and retries shorter buffers when the stream settles. If you hear crackles or gaps, turn the option off to restore the 480-frame request.

Stop filtering or listening to change your microphone or GPU. Under **Settings → Microphone → NVIDIA processing GPU**, **Automatic** tries the next compatible GPU if it can’t open the first one. You can also choose a specific card. The PCI address distinguishes identical models. Vocum saves a local GPU identifier when you choose **Save settings**. If the card disappears, select Automatic or reconnect it and use **Refresh**. Vocum won’t silently move a pinned session to another card.

**Compare with headphones.** From standby, **Listen** on the main panel plays the raw mic without CUDA or a virtual mic. While listening, select **Start filtering** to hear the processed audio and create Vocum Microphone. For private comparisons, start in **Voice & Filter** and switch the headphone source there. During a call, changing that source alone keeps Vocum Microphone on the processed signal. Listening pauses speaker echo cancellation.

**Suppression** controls the blend from 0% (no noise reduction) to 100% (full noise model). With **Automatic** sensitivity it now also controls how quiet the gaps are. Below 85% you’ll hear more of the room between words. At 0% the automatic gate stays open. A manual threshold, gain, microphone volume, low cut and speaker echo retain their own settings. Use **Raw input** to hear the mic without any of these effects.

**Your call hears live edits.** In **Settings → Voice & Filter**, **Save settings** keeps the sound you just tried. **Cancel**, Escape or × restores the sound and listening state from when you opened Settings. Controls on the main window save directly. Listening is temporary and always starts off on launch.

**Quiet syllables and pauses.** With automatic gain on, brief dips in speech detection now ease the boost down over up to 60 ms. You may hear a little more room sound between words. Try speaking softly, pausing for a second and starting another sentence. Vocum briefly remembers the gain your voice needed and brings it back gradually when speech returns.

**Using Vocum Sampler** · While filtering, this build makes the active filter, Voice & Filter settings, listening status and GPU model list available to local clients that can read the Vocum Microphone node in PipeWire. Sampler can attach that information, the microphone label and OS details to each recording pair, including changes you preview before saving. Start a saved recording in Sampler. Review **Setup** and your note before sharing a ZIP. You can leave setup details out of the export.

For Cadence, use the updated Sampler with Beta 10 or later and record a new pair. Older copies of Sampler discarded settings they didn’t recognise. Changing Vocum versions cannot restore missing details in a saved pair.

- **[Cadence](engine/CADENCE.md)** combines GigaEdge Enhance with Temporal to reduce steady room noise and typing. It uses the CPU and accelerates the Temporal part with CUDA when available. On a CPU-only session, stop filtering before changing models.
- **Temporal** looks at recent spectral and timing patterns to reduce clicks, fans and other non-speech sounds. Start at 85%. Increase it for a loud keyboard or lower it to protect very quiet speech.
- **Prefer nearby speech** is optional under **Automatic** sensitivity. After a clear phrase, it makes much quieter voices less likely to reopen the mic. It uses volume and cannot tell who is talking. Leave it off if you speak softly, move away from the mic or share it.
- **Cancel speaker echo** uses a local copy of playback from your default output while filtering. It helps with audio that speakers feed back into your mic. Vocum discards the reference stream while you listen and resumes it afterwards. If playback is unavailable the noise filter still runs. To test echo cancellation, keep listening off and check the virtual microphone in a recording app.
- Vocum keeps the echo reference in memory. It saves device choices and preferences. The optional mic check holds two short takes in memory until you clear them or leave the page.

### Voice calls and Discord

**A setup from the project.** I’ve been using the Vocum 1.3 beta for Discord calls with friends. My **Electro-Voice RE20** microphone connects to a **Focusrite Scarlett 2i2 4th Gen** interface, and that combination has worked well for me. You can use your own PipeWire microphone and adjust the settings below to suit your voice and room.

**Desk fan nearby?** In **Settings → Voice & Filter**, select **Automatic** sensitivity and enable **Reduce rumble below 70 Hz**. At 85% suppression or higher, Automatic can close fully between phrases. Wind blowing directly across the capsule can still overwhelm the filter. Move the mic out of the airflow or try a foam windscreen.

**Check the right meter.** Input shows raw peaks. Filtered shows the processed peaks sent to Vocum Microphone while filtering. The numbers are in dBFS. The bars start at −60 dBFS. Quieter peaks still show a number or **<−99**. A reading of **−∞** indicates digital silence. In Settings, the sensitivity threshold applies to the level after noise filtering and before gain or volume.

**KDE Plasma.** If Vocum Microphone is missing from the tray while filtering, right-click the speaker icon and enable **Show virtual devices** if available. You can leave your physical microphone as the system default and select Vocum Microphone directly in your calling app.

1. Start with **Cadence or Temporal at 85%**. Open **Settings → Voice & Filter** and choose **Use call settings**. This enables automatic sensitivity and automatic gain at −22 dBFS. It keeps your volume, filter and echo choices.
2. With headphones, leave speaker echo off. For speakers, stop **Listen** and enable **Cancel speaker echo**. Use the normal desktop output for the call so Vocum receives the right reference. Click **Save settings**.
3. In Discord’s **Voice & Video** settings, select **Vocum Microphone** as the input. Set **Noise Suppression** to **None** and turn **Echo Cancellation** and **Automatic Gain Control** off where available. This avoids applying the same processing twice. [Discord voice settings](https://support.discord.com/hc/en-us/articles/360045138471-Discord-Voice-and-Video-Troubleshooting-Guide) · [Krisp FAQ](https://support.discord.com/hc/en-us/articles/360040843952-Krisp-FAQ)
4. For **Voice Activity**, turn off **Automatically determine input sensitivity**. Move the manual threshold low enough for your quietest words to trigger. Check the mic test and ask a friend whether the starts of words arrive clearly. Discord still controls when it transmits. **Push to Talk** is another option. [Discord input modes](https://support.discord.com/hc/en-us/articles/211376518-Voice-Input-Modes-101-Push-to-Talk-Voice-Activated)

[![Voice & Filter with Listen, microphone volume, suppression and live speech levels](resources/preview-voice.png)](resources/preview-voice.png)

| Voice control | How to adjust it |
| --- | --- |
| Input sensitivity | **Always open** is the default. **Automatic** listens for speech and follows the room level. **Manual** opens by level alone, even for a loud key. Move the threshold left to let quieter sounds through. |
| Listen | Switch between **Raw input** and **Filtered** in the headphone selector. Keep listening off when you test echo cancellation. |
| Microphone volume | Adjust from −24 to +24 dB. Above +12 dB, check for distortion and ask if you’re too loud. Click the dB value to reset it to 0 dB. This adjustment follows automatic gain and leaves the hardware level alone. |
| Live meters | **Output** shows the processed peak. It stays blank during raw-only standby listening. The sensitivity meter shows the filtered level before gain, with a marker at the opening threshold. Use a hardware mute for privacy. |
| Automatic gain control | Choose a speech target from −28 to −16 dBFS. Vocum limits peaks and adds at most 15 dB. If the input clips, lower gain on the microphone or audio interface. |
| Reduce low rumble | Try the 70 Hz filter for desk vibration or gusts. Automatic sensitivity also checks for low rumble before opening. Turn it off if you prefer the bass in your voice. |

Profiles without a saved microphone volume start at 0 dB. Lowering the opening threshold cannot recover sounds already removed by the noise model.

### Startup and appearance

Open the gear for **Settings**. Save your changes or cancel to restore your previous look.

| Page | What to try |
| --- | --- |
| Appearance | Switch between **Orbit** and **Dock**, choose segmented or continuous meters and reduce motion. The peak readings keep updating. |
| Themes | Preview **iruixos Dark**, **[Spectrum](#spectrum)**, **Skyline**, **The Developer**, **Retro Terminal**, **Aero**, **Vapourwave**, **Synthesizer** or **Northern Lights**. Also try **Celestial**, **Singularity**, **Reference** and **Mastering**. |
| [Microphone](resources/preview-gpu.png) | Choose a microphone, request shorter buffers and set the processing GPU. |
| [Voice & Filter](#voice-calls-and-discord) | Listen while adjusting output volume, suppression, speaker echo, low cut, sensitivity and gain. |
| Startup | Choose a login action and decide whether closing the window hides Vocum in the tray. |
| [Updates](resources/preview-updates.png) | Check for signed updates, choose a version, review downloads and set the schedule. |
| [Compatibility](resources/preview-compatibility.png) | Check Linux support, open the [Vocum wiki](https://vocum.app/wiki/) or [file an issue](https://github.com/iruixos/Vocum/issues/new). |
| [About](resources/preview-about.png) | See the version, audio backend and [Latin origin of Vocum](https://en.wiktionary.org/wiki/vox#Latin). Open [Attributions](resources/preview-attributions.png) beside GitHub for project credits and licences. |

[![Appearance settings with Orbit and Dock](resources/preview-appearance.png)](resources/preview-appearance.png)

**Using the dial.** Turn the outer ring or drag the centre vertically. Arrow keys change the value by one point. Hold Shift for five, or use Page Up and Page Down for ten. Double-click to reset to 85%. The bars show input and filtered peaks in dBFS. The artwork follows the filtered level. Reduce motion keeps it still. Vocum also respects supported desktop motion preferences.

**Changing colours.** Skyline uses the waterfront from LinkWatch and DiskLens. The Developer starts with Axi Gold. Choose [**Highlight colour**](resources/preview-highlights.png) beside the Themes heading for all 16 presets, including Sakura Pink, Magenta, Forest Green and Garnet Red, or enter a six-digit `#RRGGBB` value. The selected fill stays exact. Small text and meter lines can use a lighter shade for readability. If a saved theme is unavailable, Vocum displays Dark and remembers the previous ID until you choose a theme.

**Each new theme has its own ribbon V.** Celestial pairs gold rings with a star field. Singularity uses violet and cyan circuitry. Reference has a warm, machined dial. Mastering uses a green, amber and red scale on the filtered peak meter. The scale follows your audio level independently of the suppression percentage.

[![All thirteen Vocum themes](resources/preview-themes.png)](resources/preview-themes.png)

View the full-size ribbon artwork for [Celestial](resources/vocum-ribbon-celestial.png), [Singularity](resources/vocum-ribbon-singularity.png), [Reference](resources/vocum-ribbon-reference.png) and [Mastering](resources/vocum-ribbon-mastering.png).

#### Spectrum

Choose **Settings → Themes**. The first tile has a diagonal split. Click the left half for **iruixos Dark** and the right half for **Spectrum**, or move between them with the arrow keys. Spectrum uses Verity’s indigo background, cyan focus outline and five Plasma accents. **Purple** is the default. Try **Blue**, **Pink**, **Coral** or **Tangerine** from **Accent colour**. Choose **Save settings** to keep it or **Cancel** to restore your previous theme. The Developer keeps its own highlight.

[![Spectrum gallery with the split Dark and Spectrum tile](resources/preview-spectrum.png)](resources/preview-spectrum.png)

[Orbit in Spectrum](resources/preview-spectrum-orbit.png) · [Dock in Spectrum](resources/preview-spectrum-dock.png)

#### Aero glass

Choose **Settings → Themes → Aero**, then **Save settings**. The glass frame picks up the colours behind the window. Orbit adds a reflective dial, and Dock keeps the glass when folded. The device controls sit on a light panel for legibility.

[![Aero in Orbit on a KDE Wayland test desktop with background blur](resources/preview-aero.png)](resources/preview-aero.png)

Vocum requests background blur from the compositor. On KDE, enable the **Blur** desktop effect. If the desktop cannot provide blur, Vocum paints an opaque blue frame. Aero highlights the selected drop-down item in pale blue. Vocum supplies its V icon to Wayland desktops that support window icons. Your desktop controls whether title bars show them. [See Dock](resources/preview-aero-dock.png) · [See Settings](resources/preview-aero-settings.png)

#### Startup

**At login.** Choose **Don’t start** (the default), **Open Vocum** or **Start filtering**. Automatic filtering waits up to about 20 seconds for the saved microphone. The beta has its own login entry and settings. Native beta builds and beta AppImages share a profile. Flatpak keeps its own settings.

**Closing the window.** By default × exits. Enable **Minimise to tray when closing** to keep Vocum running. The tray icon restores the window. **Stop filtering** releases the microphone and GPU. **Quit Vocum** stops filtering and exits. Closing still exits if there is no tray. Vocum reopens the window if the tray disappears while the window is hidden.

The footer links open [Vocum.app](https://vocum.app/), [iruixos](https://iruixos.com) and [Updates](#appimage-updates). In compact Dock, use the gear or expand the strip to reach the footer.

## What the filter handles

Both filters process 48 kHz audio locally in 10 ms steps. Each returns the previous block. Audio devices, PipeWire, and the calling app add their own delay. A quiet keyboard between words and a click directly over a consonant are different tests. Results vary with the voice, keyboard and microphone position. People talking nearby, music and loud impacts can still pass through. The offline speaker experiment is separate from the app.

[Cadence design and measurements](engine/CADENCE.md) · [Voice controls and echo tests](engine/VOICE.md) · [Temporal training and evaluation](engine/TEMPORAL.md) · [Classic history](engine/MODEL.md)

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
| CUDA fails to start | For CPU filtering choose Cadence and set **Settings → Microphone → NVIDIA processing GPU** to Automatic. Check for a missing GPU. Run `vocum --list-gpus` locally and `vocum --check-temporal` to test the default card. Omit device identifiers from reports. |
| Your physical mic is missing | Run `vocum --list-inputs` in the same desktop session. Reconnect the mic and open **Settings → Microphone** and click **Refresh**. |
| Your calling app cannot find Vocum | Start filtering, then run `wpctl status` and look for **Vocum Microphone** under sources. For a PulseAudio client, check `pactl list short sources` and the PipeWire PulseAudio service. |

## Build from source

The build uses a C++20 compiler, Make, pkg-config, Qt 6, KDE Frameworks 6 (KDBusAddons and KWindowSystem), PipeWire, and GStreamer FFT. On CachyOS, install `base-devel` and the dependencies in `PKGBUILD`. Then build and run the panel from the project directory.

```sh
make -j2
./build/vocum
```

Run `make test` with Qt Test, Python 3, NumPy and OpenSSL installed. The panel tests use an isolated profile, sample audio events and local browser-link checks. They do not need a microphone.

For Arch and CachyOS, run `./build.sh` as a regular user to create the binary and source packages. For Fedora, `./packaging/rpm/build.sh` builds a binary RPM and source RPM in a container. Check local package policy before layering packages on an immutable system. If you built an older RPM locally with a version like `1.3.0beta16`, RPM may rank that build above `1.3.0`. Review the version change with your package manager. Future RPM previews use `~beta` for ordering. Normal builds use the checked-in model weights and CUDA kernel. The model notes include instructions for retraining and rebuilding the kernel.

### Rebuild the portable packages

See [Build and check](UPDATES.md#build-and-check) for the Debian 13 build dependencies, the pinned upstream AppImage runtime, the isolated release builder and the component source archive. The builder checks the CPU target, library paths and glibc imports of the files that actually ship. The native `packaging/appimage/build.py` builder can also use the package stack installed on Arch or CachyOS. Host packages can raise its minimum CPU and glibc requirements.

The release builder’s `--flatpak` option reuses the same checked x86-64 install tree as the portable AppImage. For a separate KDE SDK build use `./packaging/flatpak/build.sh` with Flatpak Builder and Flathub. The local-library recipe in `packaging/flatpak/build-local.py` requires Arch or CachyOS, Flatpak, `rsvg-convert` and the Freedesktop 25.08 runtime. These are separate builds.

## License and credits

Vocum’s own code, model weights, kernel, documentation and project artwork are MIT licensed. Cadence includes MIT-licensed work by [Giga](https://github.com/salute-developers/giga-edge-enhance) and [Zazen9](https://github.com/Zazen9/accordance). Third-party components retain their own licenses. The package installs notices under `/usr/share/licenses/vocum/`. [MIT license](LICENSE) · [Third-party credits](THIRD-PARTY.md) · [Provenance review](PROVENANCE.md)
