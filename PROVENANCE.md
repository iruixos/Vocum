# Vocum 1.0.0 provenance review

Vocum is an iruixos project developed with Codex. The review found no evidence that Vocum copied application code or model weights from the NV Broadcast release examined below. It covers a specific comparison and build. It cannot establish exclusive authorship, detect every rewrite, or certify non-infringement against all software.

## Reference project

The project brief named DocZeus’s NV Broadcast for its virtual-microphone workflow. We compared Vocum with NV Broadcast 1.5.4 as installed from Snap revision 192. Upstream identifies that release with commit `755ee61384583303cf0ab469d02600c85f1e2b3b`. Its audio implementation uses Python and GStreamer and supports RNNoise and DeepFilterNet. Vocum uses C++, native PipeWire streams and a spectral-mask network executed through the CUDA driver. [Upstream release](https://github.com/Hkshoonya/nvidia-broadcast-linux/releases/tag/v1.5.4) · [Upstream audio implementation](https://github.com/Hkshoonya/nvidia-broadcast-linux/blob/v1.5.4/src/nvbroadcast/audio/effects.py)

We compared 34 Vocum source, build and interface-resource files, including the generated weights and PTX, with 87 upstream project files from the installed Snap. No whole files had identical SHA-256 hashes. Among the 81 upstream text files, we found no match for five consecutive nonblank lines after removing whitespace, or for 25 consecutive case-sensitive tokens (words or punctuation). Vocum documentation, third-party notices, the preview screenshot and package archives were excluded. The upstream set excludes bundled dependencies and bytecode. Unshipped upstream sources, development history and unrelated projects are outside the comparison.

## Model and visual assets

The 1.0.0 repository header was generated for Vocum with OpenAI image generation. It depicts a magenta-to-orange ribbon folded into a V. The companion launcher mark was drawn as SVG and exported as a 512-pixel PNG. The code and text comparison above does not assess visual similarity or trademark availability.

Vocum’s training code synthesizes English speech with eSpeak NG, mixes it with procedurally generated noise and trains a 1,089-parameter network from an initialized set of weights. Retraining with the recorded seeds, tools and voice data reproduced the shipped weight header byte for byte. Recompiling the CUDA kernel from the local sources also reproduced the embedded PTX header byte for byte. The ALSA speech clips used for evaluation, eSpeak voices and training audio are absent from the binary package. [Training inputs, commands and hashes](engine/MODEL.md)

The angled cube, gradient and hinged lid in the footer come from the iruixos website supplied in the same workspace. The paths are in `website-iruixos/index.html` and the hover and keyboard-focus motion is in `website-iruixos/assets/site.css`. The three additional palettes and their visual details come from the same site. The footer renders “by iruixos” with the selected theme’s font. It credits the project. Ownership of the supplied branding was not independently authenticated.

## Third-party code and public distribution

The reviewed 0.3.2 binary linked FFTW, a GPL-2.0-or-later library. Subsequent themed releases use GStreamer FFT for runtime transforms and retain an FFTW backend for exact offline model reproduction. Training and evaluation also use NumPy, eSpeak NG, Clang and FFmpeg. [FFTW license and copyright](https://www.fftw.org/doc/License-and-Copyright.html)

The current project is released under MIT, including its model weights and CUDA kernel. Its Qt, KDE, PipeWire, GStreamer and platform libraries come from the operating system. Vocum loads the separately installed NVIDIA driver. Distribute the matching Vocum source package alongside the binary to make the audited assets and build inputs available. The package includes the project license, third-party notices and applicable library license texts in `/usr/share/licenses/vocum/`.
