# Vocum licensing and credits

The MIT License covers the Vocum project’s own application code, training code, released model weights, CUDA kernel, documentation and project artwork. Keep the copyright and permission notice when redistributing copies or substantial portions of the project. The iruixos name and logo identify the project. Trademark rights remain with their respective owners. [Vocum license](LICENSE)

## Interface

- The Developer adapts colour tokens, swatches and visual rules from [Axi design](https://github.com/darkharasho/axi-design), © 2026 darkharasho. [MIT notice](resources/AXI-COPYING).
- The Skyline waterfront, palette values, Settings conventions and additional highlights come from iruixos LinkWatch and DiskLens, © 2026 iruixos, under the [MIT licence](LICENSE). The controls and line artwork are implemented locally in Qt.

## Libraries used by the native Linux packages

Vocum uses shared libraries supplied by system packages. For the LGPL components, users can substitute compatible modified versions and reverse engineer Vocum to debug those changes. The package includes the LGPLv3 and GPLv3 texts. [LGPLv3](COPYING.LGPL-3.0) · [GPLv3](COPYING.GPL-3.0)

| Component | Use and license |
| --- | --- |
| Qt 6 | Qt Core, GUI, Widgets, D-Bus and SVG support provide the interface and process integration. Vocum uses the LGPLv3 option for these Qt modules. [Qt licensing](https://doc.qt.io/qt-6/licensing.html) |
| KDE Frameworks 6 | KDBusAddons and KWindowSystem handle single-instance launches and window activation. Their used interfaces permit LGPLv3. [KDBusAddons source](https://invent.kde.org/frameworks/kdbusaddons) · [KWindowSystem source](https://invent.kde.org/frameworks/kwindowsystem) |
| PipeWire and SPA | The engine uses the shared PipeWire library and MIT-licensed PipeWire/SPA headers. The package includes Wim Taymans’s copyright and permission notice in `PipeWire-COPYING`. [PipeWire source](https://gitlab.freedesktop.org/pipewire/pipewire) |
| GStreamer FFT | The engine dynamically links the float Fourier transform functions in `libgstfft-1.0` from GStreamer Base Plug-ins. Sebastian Dröge’s FFT interface uses the Kiss FFT implementation by Mark Borgerding. GStreamer offers the library under the GNU Library GPL version 2 or later, with the Kiss FFT implementation under BSD terms. The distribution supplies the library. [GStreamer licensing](https://gstreamer.freedesktop.org/documentation/frequently-asked-questions/licensing.html) · [FFT source](https://gitlab.freedesktop.org/gstreamer/gstreamer/-/tree/1.28.9/subprojects/gst-plugins-base/gst-libs/gst/fft) |
| NVIDIA driver | The engine opens `libcuda.so.1` from the host driver. NVIDIA’s license covers that driver. Vocum ships its own PTX kernel. [NVIDIA licensing](https://docs.nvidia.com/cuda/eula/index.html) |

## Portable packages

The AppImage update supervisor uses the host Python standard library and the host OpenSSL executable. The update scripts are distributed under the Vocum MIT license.

The system-libs AppImage uses the host’s Qt, KDE and audio libraries. The bundled AppImage and the Freedesktop-based Flatpak include shared Qt, KDE, PipeWire, GStreamer and supporting libraries. Each contains a package inventory with the exact versions, package bases, architectures, upstream sites and declared licenses at `share/doc/vocum/PORTABLE-PACKAGES.tsv`, alongside the dependency notices under `share/licenses/`. These paths are relative to `usr/` inside the bundled AppImage and `/app/` inside the Flatpak. The Flatpak also carries a private glibc for its executables, while both AppImages use the host glibc. The SDK-built Flatpak obtains libraries from the KDE runtime.

For redistribution, use the inventory to identify the matching upstream sources, distribution patches and build instructions for bundled libraries and make the required corresponding source available with the binaries. The Vocum source archive contains Vocum’s code and packaging scripts. [Arch package sources](https://gitlab.archlinux.org/archlinux/packaging/packages) · [CachyOS package sources](https://github.com/CachyOS/CachyOS-PKGBUILDS)

## Classic model development

The offline trainer can use FFTW to reproduce the historical training run. FFTW is GPL-2.0-or-later. A binary built and distributed with the FFTW backend must satisfy its applicable terms, including the corresponding-source obligations when distributed under the GPL. The separate BSD notice for the FFTW header is included in `FFTW-header-COPYING`. The released audio helper uses GStreamer FFT. [FFTW license and copyright](https://www.fftw.org/doc/License-and-Copyright.html)

NumPy, eSpeak NG, FFTW, Clang and FFmpeg are development tools obtained separately. The model notes list the training and evaluation inputs. Both packages contain the trained weights and compiled kernel within the Vocum engine.

## Temporal training and evaluation

- [CSTR VCTK Corpus 0.92](https://doi.org/10.7488/ds/2645), Junichi Yamagishi, Christophe Veaux and Kirsten MacDonald, University of Edinburgh. Speech © 2019 Junichi Yamagishi, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). We selected mic1 recordings, cut and normalized segments, simulated different microphone responses and mixed noise or second voices.
- [Mechanical keyboard recordings from KAD](https://github.com/spatam/kad/tree/5d8bb4b3bfa217be3cf6253609814885fbc3a528), © 2025 spatam, [MIT notice](resources/KAD-COPYING). We extracted individual impacts, varied their level and timing and assembled training mixtures.
- [Audio dataset of keyboard keystrokes, version 4](https://doi.org/10.5281/zenodo.15148876), Pedro Pinto, Diogo Rafael Gonçalves Rodrigues and Gonçalo da Costa Macedo, Polytechnic Institute of Viana do Castelo, 2025, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). We resampled, normalized, assembled and mixed keyboard examples.
- [Keyboard Sound Dataset](https://zenodo.org/records/16564409), Yoshiyuki Kobayashi, © 2020 Sony Corporation, MIT. The test split supplies independent keyboard families. The separate listening examples include the original notice with the processed clips.
- PyTorch, NumPy, SciPy and SoundFile are optional development tools. The desktop filter uses the native libraries listed above. Its model is trained from scratch and embedded in the helper. No dataset files, Python training framework or third-party speech checkpoints are distributed with the desktop binaries.

## Echo cancellation

Thanks to Zazen9 for the [Vocom echo implementation](https://github.com/Zazen9/Vocom/commit/bb1937d5b). The adaptive filter, reference capture and room test are adapted under [MIT](LICENSE). See [provenance](PROVENANCE.md#speaker-echo-cancellation) for the source revision and changes.
