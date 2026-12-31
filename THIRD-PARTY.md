# Vocum licensing and credits

The MIT License covers the Vocum project’s own application code, training code, released model weights, CUDA kernel, documentation and project artwork. Keep the copyright and permission notice when redistributing copies or substantial portions of the project. The iruixos name and logo identify the project. Trademark rights remain with their respective owners. [Vocum license](LICENSE)

## Interface

- [CachyOS logo](https://github.com/CachyOS/website/blob/11514bee62930a05b2932f97c9626f6e31080d43/src/assets/images/logo.svg) © the CachyOS project. The unmodified file `resources/cachyos.svg` identifies the distribution used to build and test Vocum. Its artwork and trademarks remain with their owners and are outside Vocum’s MIT grant. See the [CachyOS trademark policy, sections 3 and 6](https://wiki.cachyos.org/policy/trademark_policy/). Vocum is independent of CachyOS and has no official endorsement.

- For window icons on Qt 6.8, the build uses `wayland-scanner` with `xdg-shell` and `xdg-toplevel-icon-v1` from wayland-protocols. The [copyright and permission notices](resources/Wayland-icons-COPYING) ship under `share/licenses/vocum/`. The adapter comes from [DiskLens](https://github.com/iruixos/DiskLens), © 2026 iruixos, under the [MIT licence](LICENSE).
- The portable bundles use the [Wayland background effect protocol](https://wayland.app/protocols/ext-background-effect-v1) for blur on newer Wayland desktops. The [protocol definition and MIT notice](ui/ext-background-effect-v1.xml) come from wayland-protocols 1.50, © Martin Gräßlin, Marco Martin, Vlad Zahorodnii and Xaver Hugl. The XML also ships under `share/licenses/vocum/`.

- The Developer adapts colour tokens, swatches and visual rules from [Axi design](https://github.com/darkharasho/axi-design), © 2026 darkharasho. [MIT notice](resources/AXI-COPYING).
- The Skyline waterfront, palette values, Settings conventions and additional highlights come from iruixos LinkWatch and DiskLens, © 2026 iruixos, under the [MIT licence](LICENSE). The controls and line artwork are implemented locally in Qt.

## Libraries used by the native Linux packages

Vocum uses shared libraries supplied by system packages. For the LGPL components, users can substitute compatible modified versions and reverse engineer Vocum to debug those changes. The package includes the LGPLv3 and GPLv3 texts. [LGPLv3](COPYING.LGPL-3.0) · [GPLv3](COPYING.GPL-3.0)

| Component | Use and license |
| --- | --- |
| Qt 6 | Qt Core, GUI, Widgets, D-Bus and SVG support provide the interface and process integration. Vocum uses the LGPLv3 option for these Qt modules. [Qt licensing](https://doc.qt.io/qt-6/licensing.html) |
| KDE Frameworks 6 | KDBusAddons and KWindowSystem handle single-instance launches, window activation and desktop blur. Their used interfaces permit LGPLv3. [KDBusAddons source](https://invent.kde.org/frameworks/kdbusaddons) · [KWindowSystem source](https://invent.kde.org/frameworks/kwindowsystem) |
| PipeWire and SPA | The engine uses the shared PipeWire library and MIT-licensed PipeWire/SPA headers. The package includes Wim Taymans’s copyright and permission notice in `PipeWire-COPYING`. [PipeWire source](https://gitlab.freedesktop.org/pipewire/pipewire) |
| GStreamer FFT | The engine dynamically links the float Fourier transform functions in `libgstfft-1.0` from GStreamer Base Plug-ins. Sebastian Dröge’s FFT interface uses the Kiss FFT implementation by Mark Borgerding. GStreamer offers the library under the GNU Library GPL version 2 or later, with the Kiss FFT implementation under BSD terms. The distribution supplies the library. [GStreamer licensing](https://gstreamer.freedesktop.org/documentation/frequently-asked-questions/licensing.html) · [FFT source](https://gitlab.freedesktop.org/gstreamer/gstreamer/-/tree/1.28.9/subprojects/gst-plugins-base/gst-libs/gst/fft) |
| NVIDIA driver | The engine opens `libcuda.so.1` from the host driver. NVIDIA’s license covers that driver. Vocum ships its own PTX kernel. [NVIDIA licensing](https://docs.nvidia.com/cuda/eula/index.html) |

## Portable packages

The AppImage update supervisor uses the host Python standard library and the host OpenSSL executable. The update scripts are distributed under the Vocum MIT license.

All three 1.3.0 AppImages use the host glibc. CUDA acceleration uses the host NVIDIA driver. The system-libs edition also uses the host’s Qt, KDE and audio libraries. The two bundled editions contain shared Qt, KDE, PipeWire, GStreamer and supporting libraries from Debian 13. See `usr/share/doc/vocum/PORTABLE-PACKAGES.tsv` for their exact binary and source versions, architectures and [Debian snapshot](https://snapshot.debian.org/) links. The copyright files are under `usr/share/licenses/<package>/copyright` and shared license texts are in `usr/share/licenses/common-licenses/`.

Redistribute the matching [component source archive](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/Vocum-1.3.0-third-party-sources.tar) alongside the AppImages and release Flatpak. It covers the Debian sources and packaging, the [AppImage type 2 runtime](https://github.com/AppImage/type2-runtime/tree/fedfad51acc2860b2916a1eef32ba4a500ff31ef) and its dependencies. The [Vocum source archive](https://github.com/iruixos/Vocum/releases/download/release-1.3.0/vocum-1.3.0.tar.gz) includes the build scripts and [component checksums](packaging/appimage/source-files.tsv). During assembly `packaging/appimage/build.py` runs `patchelf --remove-rpath` on the private copies of PipeWire modules so their dependencies can load from the bundle.

The release Flatpak uses the same Debian components as the portable AppImage, with its inventory in `/app/share/doc/vocum/PORTABLE-PACKAGES.tsv` and notices in `/app/share/licenses/`. Freedesktop 25.08 provides glibc. The separate `build-local.py` recipe includes shared libraries, a private glibc, an inventory in `/app/share/doc/vocum/PORTABLE-PACKAGES.tsv` and notices under `/app/share/licenses/`. For local builds use the inventory to match [Arch package sources](https://gitlab.archlinux.org/archlinux/packaging/packages) or [CachyOS package sources](https://github.com/CachyOS/CachyOS-PKGBUILDS). The SDK-built Flatpak obtains libraries from the KDE runtime.

## Cadence

- **GigaEdge Enhance quality48** © 2026 Giga. [Project and original model](https://github.com/salute-developers/giga-edge-enhance/tree/48e5ddf0313dbca7c10110af533da81063163ae3) · [MIT notice](resources/GigaEdge-COPYING). The source contains the converted `engine/quality48.safetensors` weights. The engine embeds the float32 payload.
- **Accordance, rustyedge-ultra** © 2026 Zazen9. [Source and conversion tools](https://github.com/Zazen9/accordance/tree/2dd99cd4d1f6e72dbf6c3d02bf39d051dcded15e/crates/rustyedge-ultra) · [MIT notice](resources/Accordance-COPYING). Vocum adapts the streaming inference and overlap-add code to C++ and uses the same converted weights. Keep both notices with copies. They install as `Accordance-COPYING` and `GigaEdge-COPYING` in `share/licenses/vocum/`.
- **Reduced delay.** The [dual-window approach](https://zqwang7.github.io/publications/TASLP2022_STFTlowlat.pdf) described by Zhong-Qiu Wang, Gordon Wichern, Shinji Watanabe and Jonathan Le Roux informed the choice of different analysis and synthesis lengths. Vocum implements its own window normalization and Temporal guidance. See [Cadence](engine/CADENCE.md).
- [Silero VAD](https://github.com/snakers4/silero-vad/tree/446da2ad95fc90d67a3b12e12ea3f5410b9b3ec4) and ONNX Runtime served as offline comparisons. Neither is bundled. The speech and keyboard evaluation sources are credited [below](#temporal-training-and-evaluation).

## Classic model development

Earlier builds included Classic. Its offline trainer could use FFTW to reproduce the historical training run. FFTW is GPL-2.0-or-later. A binary built and distributed with the FFTW backend must satisfy its applicable terms, including the corresponding-source obligations when distributed under the GPL. The separate BSD notice for the FFTW header is included in `FFTW-header-COPYING`. The released audio helper uses GStreamer FFT. [FFTW license and copyright](https://www.fftw.org/doc/License-and-Copyright.html)

NumPy, eSpeak NG, FFTW, Clang and FFmpeg are development tools obtained separately. The model notes list the training and evaluation inputs. Vocum 1.3.0 continues to omit the Classic weights, CUDA kernel and reference executable.

## Temporal training and evaluation

- [CSTR VCTK Corpus 0.92](https://doi.org/10.7488/ds/2645), Junichi Yamagishi, Christophe Veaux and Kirsten MacDonald, University of Edinburgh. Speech © 2019 Junichi Yamagishi, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). We selected mic1 recordings, cut and normalized segments, simulated different microphone responses and mixed noise or second voices.
- [Mechanical keyboard recordings from KAD](https://github.com/spatam/kad/tree/5d8bb4b3bfa217be3cf6253609814885fbc3a528), © 2025 spatam, [MIT notice](resources/KAD-COPYING). We extracted individual impacts, varied their level and timing and assembled training mixtures.
- [Audio dataset of keyboard keystrokes, version 4](https://doi.org/10.5281/zenodo.15148876), Pedro Pinto, Diogo Rafael Gonçalves Rodrigues and Gonçalo da Costa Macedo, Polytechnic Institute of Viana do Castelo, 2025, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). We resampled, normalized, assembled and mixed keyboard examples.
- [Keyboard Sound Dataset](https://zenodo.org/records/16564409), Yoshiyuki Kobayashi, © 2020 Sony Corporation, MIT. The test split supplies independent keyboard families. The separate listening examples include the original notice with the processed clips.
- PyTorch, NumPy, SciPy and SoundFile are optional development tools. The desktop filter uses the native libraries listed above. Temporal was trained from scratch and is embedded in the helper. Dataset files and the Python training framework stay outside the desktop binaries. The separate Cadence model includes the GigaEdge weights credited above.

## Echo cancellation

Beta 5 also uses the training sources above for Vocum’s [activity and echo classifiers](engine/VOICE.md). We mixed recordings at different levels with generated room responses and used scikit-learn to fit small classifiers. The application includes the resulting weights. Audio, scikit-learn and reference software used for comparisons stay outside the packages.

Thanks to Zazen9 for the [Vocom echo implementation](https://github.com/Zazen9/Vocom/commit/bb1937d5b). The adaptive filter, reference capture and room test are adapted under [MIT](LICENSE). See [provenance](PROVENANCE.md#speaker-echo-cancellation) for the source revision and changes.
