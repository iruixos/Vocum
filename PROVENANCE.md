# Vocum 1.0.0 provenance review

Vocum is an iruixos project developed with Codex. The review found no evidence that Vocum copied application code or model weights from the NV Broadcast release examined below. It covers a specific comparison and build. It cannot establish exclusive authorship, detect every rewrite, or certify non-infringement against all software.

## Reference project

The project brief named DocZeus’s NV Broadcast for its virtual-microphone workflow. We compared Vocum with NV Broadcast 1.5.4 as installed from Snap revision 192. Upstream identifies that release with commit `755ee61384583303cf0ab469d02600c85f1e2b3b`. Its audio implementation uses Python and GStreamer and supports RNNoise and DeepFilterNet. Vocum uses C++, native PipeWire streams and a spectral-mask network executed through the CUDA driver. [Upstream release](https://github.com/Hkshoonya/nvidia-broadcast-linux/releases/tag/v1.5.4) · [Upstream audio implementation](https://github.com/Hkshoonya/nvidia-broadcast-linux/blob/v1.5.4/src/nvbroadcast/audio/effects.py)

We compared 34 Vocum source, build and interface-resource files, including the generated weights and PTX, with 87 upstream project files from the installed Snap. No whole files had identical SHA-256 hashes. Among the 81 upstream text files, we found no match for five consecutive nonblank lines after removing whitespace, or for 25 consecutive case-sensitive tokens (words or punctuation). Vocum documentation, third-party notices, the preview screenshot and package archives were excluded. The upstream set excludes bundled dependencies and bytecode. Unshipped upstream sources, development history and unrelated projects are outside the comparison.

## Model and visual assets

The 1.0.0 repository header was generated for Vocum with OpenAI image generation. It depicts a magenta-to-orange ribbon folded into a V. The 1.0.1 control panel displays the V from the right half of that image alongside the cube and wordmark used by iruixos Theme Control and LinkWatch. The companion launcher mark was drawn as SVG and exported as a 512-pixel PNG. The code and text comparison above does not assess visual similarity or trademark availability.

For the 1.0.2 panel, the built-in OpenAI image generator used the original repository header as a visual reference to create a standalone ribbon V. The app composites the PNG’s alpha channel over its own gradient.

<details>
<summary>Generation prompt for the 1.0.2 ribbon</summary>

> Create a standalone Vocum V on true transparency. Use the right-hand symbol in the reference as the brand direction. Draw a fresh, broad, shallow capital V sculpted from three close parallel satin-metal ribbons, deep fuchsia on the left folding through coral into vivid tangerine on the right. Keep the graceful rounded bend, layered depth and fine edge highlights legible at 130 pixels wide. Frame the entire mark with clear transparent padding on every side. Isolate the V completely: no lettering, ground, shadow plate, backdrop, vignette, border or waveform.

</details>

The original 1.0.0 model had 1,089 parameters. The 1.2.0 update trains a 1,601-parameter network from scratch on eSpeak NG speech and procedurally generated noise, including mechanical keys and variable-speed appliances. Retraining with the recorded seeds, tools and voice data reproduced the shipped weight header byte for byte. Recompiling the CUDA kernel from the local sources also reproduced the embedded PTX header byte for byte. The ALSA speech clips used for evaluation, eSpeak voices and training audio are absent from the binary package. [Training inputs, commands and hashes](engine/MODEL.md)

The angled cube, gradient and hinged lid in the footer come from the iruixos website supplied in the same workspace. The paths are in `website-iruixos/index.html` and the hover and keyboard-focus motion is in `website-iruixos/assets/site.css`. The three additional palettes and their visual details come from the same site. The footer renders “by iruixos” with the selected theme’s font. It credits the project. Ownership of the supplied branding was not independently authenticated.

## Third-party code and public distribution

The reviewed 0.3.2 binary linked FFTW, a GPL-2.0-or-later library. Subsequent themed releases use GStreamer FFT for runtime transforms and retain an FFTW backend for exact offline model reproduction. Training and evaluation also use NumPy, eSpeak NG, Clang and FFmpeg. [FFTW license and copyright](https://www.fftw.org/doc/License-and-Copyright.html)

The current project is released under MIT, including its model weights and CUDA kernel. The native Arch and RPM packages use Qt, KDE, PipeWire, GStreamer and platform libraries from the operating system. Portable bundles also include distribution libraries, which are identified in their package inventories. Vocum loads the separately installed NVIDIA driver or its matching Flatpak extension. Distribute the matching Vocum source package alongside the binary to make the project assets and build inputs available. See the credits for the bundled library notices, source information and install locations. [Third-party credits](THIRD-PARTY.md)
