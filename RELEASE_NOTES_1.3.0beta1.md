![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 1

[Bundled AppImage](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-1/Vocum-1.3.0beta1-x86_64-v3.AppImage) · [Checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-1/Vocum-1.3.0beta1-x86_64-v3.AppImage.sha256) · [Quick start](https://github.com/iruixos/Vocum/blob/beta-1.3.0-1/README.md#quick-start) · [Stable release](https://github.com/iruixos/Vocum/releases/latest)

## What’s new

**Try talking over your keyboard.** Temporal, Vocum’s new locally trained noise filter, is the default. Choose **Classic · 1.2.4** to compare it with the previous model. Stop filtering to change models.

- A shorter startup buffer reduces delay on the tested PipeWire configurations. If audio runs short, Vocum restores the larger buffer.
- **Cancel speaker echo** can help when your microphone picks up computer speakers. It starts off and pauses while you listen to your filtered microphone. Thanks to Zazen9 for the echo cancellation work.
- The beta keeps its own settings and login entry. Automatic checks start off. Listening starts off each time you start filtering.

## Testing the beta

1. Save the beta separately from stable. Stop filtering in any other copy. Both use **Vocum Microphone**.
2. Use headphones. Select your mic, keep Temporal at **85%** and click **Start filtering**. Check **Listen to filtered microphone**.
3. Type while reading a sentence, pause for a few seconds, then start again quietly. Try **100%** and repeat the same test with Classic. Listen for clicks and missing syllables.
4. For echo, switch listening off. Play speech through your speakers, enable echo cancellation while stopped and compare the result in a recording app.

Other people talking in your room can still come through. No personal voice profile is collected. Please [report issues](https://github.com/iruixos/Vocum/issues) with your microphone, GPU, filter, strength and PipeWire quantum if known. Include whether the sound happens between words or while you speak.

## Compatibility and updates

This is a Linux x86-64 **pre-release**. It requires an NVIDIA CUDA GPU, PipeWire and WirePlumber. The bundled AppImage needs an x86-64-v3 CPU and glibc 2.43 or later. The [system libraries build](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-1/Vocum-1.3.0beta1-x86_64-system-libs.AppImage) uses host Qt, KDE and audio libraries. Check its [checksum](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-1/Vocum-1.3.0beta1-x86_64-system-libs.AppImage.sha256).

Click the version in the footer and enable **Include pre-releases** to check for later signed previews. To go back to stable, disable any beta login action, quit the beta and open your saved stable AppImage.

[Model and test notes](https://github.com/iruixos/Vocum/blob/beta-1.3.0-1/engine/TEMPORAL.md) · [Source archive](https://github.com/iruixos/Vocum/releases/download/beta-1.3.0-1/vocum-1.3.0beta1.tar.gz)
