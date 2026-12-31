# Vocum provenance notes

Vocum is an iruixos project developed with Codex. These notes cover the source comparison for Vocum 1.0.0 and the origins of the models, artwork and software components through Vocum 1.3.0.

## 1.3.0 stable

Vocum 1.3.0 promotes [Beta 16](https://github.com/iruixos/Vocum/tree/7ac26dc8ec6f18b77b926e0cb30cf5e8fce30427) with the existing audio engine, model files, service and signing key. The stable build has separate profile and login defaults. Manual version discovery can use a previous stable tag from GitHub’s release index. All installation decisions still require the publisher’s signed metadata.

The Spectrum colours come from [Verity’s Spectrum palette](https://github.com/iruixos/Verity/blob/db7c234/crates/desktop/ui/theme.cpp) and the corresponding five iruixos Plasma schemes. Vocum paints the split gallery tile, meters and ribbon in Qt. The [release banner](resources/readme-header-1.3.0.png) uses the project’s ribbon, cube and wordmark. The preview panels use a simulated microphone.

The release Flatpak uses the portable Debian build tree before AppImage staging. It keeps the existing application ID, stable branch and Freedesktop 25.08 runtime. The host-library and KDE SDK recipes remain separate build options.

## Beta 16, shared update choices

The AppImage supervisor can exchange a small local JSON record with Verity. The update service, authentication key, audio engine and models are unchanged. The [versioned header](resources/readme-header-1.3.0beta16.png) uses the original brand art with a new version badge exported with Qt.

## Beta 15, local comparison and call controls

We implemented the mic check, mute, processing counters, buffer retry logic and relative speech level option in Vocum’s existing C++ engine and Qt interface. We reviewed [OpenKrisp](https://github.com/OpenKrisp/OpenKrisp) and [HushMic](https://github.com/Fovty/hushmic) for ideas about usability and testing. No code or model from either project is distributed in Vocum. The new two-voice regression runs on locally supplied speech samples. The project’s existing training and evaluation credits remain in [Third-party notices](THIRD-PARTY.md).

Cadence is the default from this beta. The historical Classic model and its dedicated kernel have been retired. Existing Temporal and Cadence weights are unchanged.

## Beta 14, desk fans and isolated breaths

The [voice detector](engine/VOICE.md#sensitivity-and-gain) checks for airflow across several low frequency bands and for short bursts of high-frequency hiss. The [detector tests](tests/voice.cpp) and [Cadence tests](tests/cadence.py) generate their signals locally. This release keeps the existing model weights, training features and dependencies.

## Beta 13 and rumble

The [automatic sensitivity check](engine/VOICE.md#sensitivity-and-gain) reuses the existing frequency bands. The [regression tests](tests/voice.cpp) generate low pressure waves and noise locally. The model weights, training features and bundled dependencies are unchanged.

## Beta 12 and speech levels

The [gain release](engine/VOICE.md#sensitivity-and-gain) uses existing speech and impact measurements. The regression cases generate their own inputs. The [Updates page](resources/preview-updates.png) reuses the existing AppImage supervisor, signed release format and public key. The gallery, controls and update confirmation use native Qt widgets. This version adds no new models or third-party dependencies.

## Beta 11 and attributions

The [Attributions window](resources/preview-attributions.png) summarises the existing [third-party credits](THIRD-PARTY.md). The models, weights and audio processing are unchanged from Beta 10. The separate Vocum Sampler now recognises the `cadence` model in the live settings that Vocum publishes.

## Beta 10 and Cadence

The [Cadence filter](engine/CADENCE.md) adapts the [rustyedge-ultra crate in Accordance](https://github.com/Zazen9/accordance/tree/2dd99cd4d1f6e72dbf6c3d02bf39d051dcded15e/crates/rustyedge-ultra) by Zazen9 to C++20. Its quality48 parameters come from [GigaEdge Enhance](https://github.com/salute-developers/giga-edge-enhance/tree/48e5ddf0313dbca7c10110af533da81063163ae3) by Giga. The checked-in weights matched an independent conversion of the pinned original ONNX file using Accordance’s converter. The [two MIT notices](THIRD-PARTY.md#cadence) ship with every edition. Vocum adds Temporal guidance, dual-window synthesis at a 480-sample step, switching, CPU fallback, controls and tests. The original Vocum models and CUDA kernel remain unchanged.

The comparison used synthetic signals, Giga’s test fixture, ALSA speaker-test clips, public VCTK speech and keyboard samples. The bundled numerical test uses a generated waveform. The optional shorter buffer setting uses [PipeWire’s node latency request](https://docs.pipewire.org/page_man_pipewire-props_7.html) and leaves scheduling to the server. The Accordance call client, speech gate, WebRTC processing and media transport are outside this integration.

## Beta 9 review

Beta 9 revises Vocum’s signal processing, audio routing, settings and AppImage updater. It uses the same model weights, CUDA kernels and artwork as Beta 8. The new regression cases use generated test data and disposable profiles.

## Beta 8 themes, gain and updates

Celestial, Singularity, Reference and Mastering use native Qt painting. OpenAI ImageGen created the four transparent ribbon variants from the original Vocum mark and the matching Dock designs. The [version picker](UPDATES.md#version-selection-checks) uses Vocum’s signed AppImage updater. The [gain controller](engine/VOICE.md) now remembers a recent speech level across short pauses. The denoising, speech and echo model weights are unchanged. The PipeWire integration lets a separate local recorder read the current processing settings. Vocum includes no sample recordings.

## Beta 7 listening and GPU selection

The original capture and processed output now have separate headphone routing. The automatic sensitivity stage responds to suppression below 85%. The noise models and their training data are unchanged. The GPU selector uses the host CUDA driver. The Compatibility page identifies the Linux build and test desktop with the unmodified [CachyOS website logo](https://github.com/CachyOS/website/blob/11514bee62930a05b2932f97c9626f6e31080d43/src/assets/images/logo.svg). See [licensing and credits](THIRD-PARTY.md#interface).

## Beta 6 live controls and window icons

The combined [Voice & Filter page](engine/VOICE.md) adds live preview, temporary headphone playback and software microphone volume. It uses the existing speech, echo and denoising models. The [Qt 6.8 window icon fallback](ui/wayland_icons.cpp) adapts the MIT-licensed implementation in [DiskLens](https://github.com/iruixos/DiskLens) by iruixos. The build generates Wayland client bindings from the system protocol definitions. See the [protocol notices](resources/Wayland-icons-COPYING).

## Beta 5 voice processing

The [speech activity and echo detectors](engine/VOICE.md) were trained locally from random weights using public speech, keyboard recordings and simulated rooms. The gain controller, gate, peak limiter and low cut use local signal processing. The original Temporal and Classic denoising weights are unchanged. WebRTC audio processing was an offline comparison for echo cancellation. No WebRTC library or Discord service is needed at runtime.

For separate offline checks we used paired microphone and playback recordings from the [ICASSP 2022 Acoustic Echo Cancellation Challenge](https://github.com/microsoft/AEC-Challenge/tree/8f861f0f8ffca26a3d1d16f17f2594ea89abe7ac/datasets/test_set_icassp2022) and the [48 kHz AECMOS evaluator](https://github.com/microsoft/AEC-Challenge/tree/8f861f0f8ffca26a3d1d16f17f2594ea89abe7ac/AECMOS/AECMOS_local). All scoring ran locally. The recordings and evaluator are excluded from model fitting and distribution. See [Cutler et al.](https://arxiv.org/abs/2202.13290) and [Purin et al.](https://arxiv.org/abs/2110.03010) for the research methods.

## Beta 4 and 5 distribution builds

Vocum’s Debian 13 AppImage build and component source checks draw on [DiskLens](https://github.com/iruixos/DiskLens), also by iruixos under the MIT license. The Vocum scripts handle the audio helper, PipeWire modules, and existing update editions. See [third-party notices](THIRD-PARTY.md#portable-packages) and the [release build instructions](UPDATES.md) for the bundled inputs and packaging changes.

## Source comparison for Vocum 1.0.0

DocZeus’s NV Broadcast was a reference for the virtual microphone workflow. We found no evidence that Vocum 1.0.0 copied application code or model weights from NV Broadcast 1.5.4 (Snap revision 192, commit `755ee61384583303cf0ab469d02600c85f1e2b3b`).

NV Broadcast uses Python and GStreamer and supports RNNoise and DeepFilterNet. Vocum uses C++, native PipeWire streams and a spectral mask model that runs through the CUDA driver.

We compared 34 Vocum files, including source code, build files, interface resources, model weights and CUDA PTX, with 87 project files from the installed Snap. No files had identical SHA-256 hashes. Across the 81 upstream text files, we found no matches for five consecutive nonblank lines after removing whitespace or for 25 consecutive case-sensitive tokens (words or punctuation).

The comparison excluded Vocum documentation, third-party notices, the preview screenshot and package archives. It also excluded bundled dependencies, bytecode and upstream sources absent from the Snap. We did not review development history, other projects, visual similarity or trademark availability. The results apply only to the files examined and cannot establish exclusive authorship or certify non-infringement.

- [NV Broadcast 1.5.4 release](https://github.com/Hkshoonya/nvidia-broadcast-linux/releases/tag/v1.5.4)
- [NV Broadcast audio implementation](https://github.com/Hkshoonya/nvidia-broadcast-linux/blob/v1.5.4/src/nvbroadcast/audio/effects.py)

## Classic speech model

Vocum 1.0.0 used a model with 1,089 parameters. For 1.2.0, we trained a new 1,601-parameter model from scratch using speech synthesized by eSpeak NG and procedurally generated noise, including mechanical keyboard sounds and variable-speed appliances.

Retraining with the recorded seeds, tools and voice data reproduced the shipped model weights header byte for byte. Recompiling the CUDA kernel from source also reproduced the embedded PTX header byte for byte. The binary packages exclude training audio, eSpeak voices and the ALSA recordings used for evaluation.

- [Training inputs, commands and checksums](engine/MODEL.md)

## Vocum artwork

Beta 5 draws the Aero frame, lens, reflections, light bands and controls in Qt. The visual references were a supplied Vista desktop screenshot, [Windows Aero](https://en.wikipedia.org/wiki/Windows_Aero) and [Jhon Araldy’s retrospective](https://medium.com/@jhonaraldy/windows-vista-and-aero-design-liquid-glass-18-years-ago-d87b9299c160). The previews use an original test wallpaper and a private KDE desktop. No Microsoft wallpaper, icon, font or window decoration ships with Vocum.

Vocum prepares [translucent Qt windows](https://doc.qt.io/qt-6/qwidget.html#creating-translucent-windows) before the first show. [KWindowEffects](https://api.kde.org/kwindoweffects.html) requests the compositor’s blur effect. The portable bundles include a fallback client for [ext-background-effect-v1](https://wayland.app/protocols/ext-background-effect-v1) because their Debian 13 version of KWindowSystem predates that interface. It uses the bundled Qt build’s matching Wayland surface headers. Native builds and the system-libraries AppImage use the desktop’s own KDE integration.

We used OpenAI image generation to create the original Vocum header and the standalone ribbon V introduced in the 1.0.2 control panel. That V served as the reference for the Retro Terminal, Aero and Vapourwave header artwork introduced in 1.2.1. We used the same ribbon as a reference to generate six more variants for 1.2.2. The beta retains six ribbon variants and draws the live panel in Qt. The system tray uses the vector paths from the hand-drawn SVG launcher icon, which was also exported as a 512-pixel PNG.

The [GitHub Beta header](resources/readme-header-beta.png) uses the LinkWatch and DiskLens banner layout. OpenAI image generation produced the waveform and ribbon illustration. The Qt export uses Vocum’s original iruixos vector marks and the LinkWatch Beta badge.

## Orbit, Dock and Settings

The Folded V, suppression dial, signal artwork and controls are native Qt drawings based on the Vocum design studies. The two layouts share one audio session. The Settings navigation and colour picker follow iruixos LinkWatch and DiskLens. Skyline reuses their identical city panorama and palette. The Developer adapts [Axi design](https://github.com/darkharasho/axi-design), its [visual rules](https://github.com/darkharasho/axi-design/blob/main/docs/RULES.md) and [gallery](https://darkharasho.github.io/axi-design/). The 16 presets and contrast treatment match LinkWatch’s Trace interface. See the [MIT notice](resources/AXI-COPYING).

The screenshots use the native controls and the [test microphone fixture](tests/panel.py). The waveform behind the dial is illustrative. The two peak meters use audio-helper events. The name explanation in About links to the [Latin entry for vōx](https://en.wiktionary.org/wiki/vox#Latin).

## Software and distribution

Vocum’s source code, model weights and CUDA kernel are released under the [MIT license](LICENSE). The Arch and RPM packages use Qt, KDE, PipeWire, GStreamer and other libraries supplied by the operating system. Portable packages include additional libraries listed in their inventories. Vocum loads the separately installed NVIDIA driver or the matching Flatpak extension.

Vocum 0.3.2 linked against FFTW, licensed under GPL-2.0-or-later. Vocum 1.2.4 uses GStreamer FFT for live audio and retains FFTW for offline model reproduction. Training and evaluation also use NumPy, eSpeak NG, Clang and FFmpeg.

The AppImage release verifier, installer and signer were adapted from [iruixos LinkWatch](https://github.com/iruixos/LinkWatch) under the same MIT license. Vocum has its own update feed, Ed25519 key and C++/Qt controls. The audio engine has no update responsibilities.

When distributing Vocum binaries, include the matching source package so recipients have the project assets and build inputs.

- [Third-party credits and library notices](THIRD-PARTY.md)
- [FFTW license and copyright](https://www.fftw.org/doc/License-and-Copyright.html)

## Temporal and speaker experiments

The beta includes the [Temporal training recipe and model card](engine/TEMPORAL.md), the exported float32 weights, the CUDA implementation and the CPU reference. The network was initialized and trained here. DeepFilterNet3, DPDFNet, RNNoise and VoxLock served as external comparisons. None of their checkpoints, kernels or runtimes is in the app. The training and evaluation corpora are public. No personal microphone recordings were used. See [model development credits](THIRD-PARTY.md#temporal-training-and-evaluation) for attribution.

The separate speaker experiment learns from distinct example and target utterances. Its offline recipe is included for development. The application neither enrolls speakers nor loads those experimental weights.

## Speaker echo cancellation

The optional echo canceller, its simulated room test and the reference stream in the PipeWire routing are adapted from [Zazen9’s Vocom snapshot](https://github.com/Zazen9/Vocom/tree/916e7f5186a41cd1bceff4c41f3bf9095e9bd456), in particular [the echo change](https://github.com/Zazen9/Vocom/commit/bb1937d5b). Vocum uses its own name, filter selection and update format. The reference stream is opt-in and pauses during monitoring. The beta drops filter history when the playback reference is lost. The fork’s Rust speech gate and extra output buffer are excluded.

The archive used for the port had SHA-256 0e7d7ee613a2997757d91269e02430830411fe97a638ad15c02c5568bf36a281. Its [MIT notice](https://github.com/Zazen9/Vocom/blob/916e7f5186a41cd1bceff4c41f3bf9095e9bd456/LICENSE) matches the project's [LICENSE](LICENSE).
