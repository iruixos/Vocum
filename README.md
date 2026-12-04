![Vocum](resources/vocum-header.png)

# Vocum

Vocum turns a physical microphone into **Vocum Microphone**, a noise-filtered input for calls, recording, and streaming on Linux. A small speech model runs on your NVIDIA GPU. Audio stays on your machine, and the model ships with the app. [Control panel screenshot](resources/preview.png) · [1.0.0 release notes](RELEASE_NOTES_1.0.0.md)

## Install

Vocum targets x86-64 CachyOS and Bazzite desktops. You need a working NVIDIA driver with CUDA support for compute capability 5.2 or newer, plus a PipeWire session managed by WirePlumber. Run `nvidia-smi -L` in your desktop terminal to check that the driver sees your GPU.

### CachyOS

Download `vocum-1.0.0-1-x86_64.pkg.tar.zst` from the 1.0.0 release assets. Install it from the download directory.

```sh
sudo pacman -U ./vocum-1.0.0-1-x86_64.pkg.tar.zst
```

### Bazzite

In Desktop Mode on a Bazzite NVIDIA image, download the release asset named `vocum-1.0.0.tar.gz`. Build and install the RPM from a host terminal in the download directory.

```sh
tar -xzf vocum-1.0.0.tar.gz
cd vocum-1.0.0
./packaging/rpm/build.sh
rpm-ostree install ./vocum-1.0.0-1.fc*.x86_64.rpm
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

The **Theme** selector offers **Dark**, **Retro Terminal**, **Aero**, and **Vapourwave**. You can switch while filtering, and Vocum remembers your choice. The animated **by iruixos** footer opens the project website. [iruixos](https://iruixos.com)

## What the filter handles

Vocum’s 1,089-parameter spectral-mask network estimates how much speech to preserve in each frequency bin. It processes mono audio at 48 kHz in 10 ms steps. It was trained on synthetic English speech mixed with fan noise, hiss, motor hum, and clicks. Competing speakers and music can still come through. The model notes include recorded-speech measurements, training inputs, and commands to reproduce the weights. [Model notes](engine/MODEL.md)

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

## License and credits

The MIT license covers Vocum’s code, model weights, kernel, documentation, and project artwork. Third-party components retain their own licenses. The package installs notices under `/usr/share/licenses/vocum/`. [MIT license](LICENSE) · [Third-party credits](THIRD-PARTY.md) · [Provenance review](PROVENANCE.md)
