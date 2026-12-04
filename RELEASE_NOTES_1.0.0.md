# Vocum 1.0.0

Vocum turns a physical microphone into a noise-filtered PipeWire input for calls, streams, and recordings. Its bundled speech model runs locally on your NVIDIA GPU. Open Vocum, choose your microphone, click **Start filtering**, then select **Vocum Microphone** in your audio app.

## In this release

- **Tune the filter by ear.** Put on headphones and enable **Listen to filtered microphone**. At 0% suppression you hear the original signal. Raise the slider while speaking to find a balance between background noise and voice clarity. The input and filtered peak meters show both levels.
- **Start with your desktop.** The **At login** setting can open the panel or start filtering with your saved microphone and strength. If the microphone fails to appear, Vocum opens the panel so you can choose an input. Listening is off at the start of each session.
- **Make the panel yours.** Pick Dark, Retro Terminal, Aero, or Vapourwave. The 1.0 artwork pairs a new launcher icon with a matching repository header. The animated **by iruixos** footer opens the project website.

## Download and install

Use an x86-64 desktop with PipeWire, WirePlumber, and an NVIDIA GPU with a working CUDA driver (compute capability 5.2 or newer). Quit any running copy of Vocum before upgrading.

**CachyOS.** Download the binary package from the release assets, then run this command in your download directory.

```sh
sudo pacman -U ./vocum-1.0.0-1-x86_64.pkg.tar.zst
```

The matching `vocum-1.0.0-1.src.tar.gz` contains the Arch package recipe and its sources.

**Bazzite.** Download the `vocum-1.0.0.tar.gz` source bundle. In Desktop Mode, run the following from the download directory in a host terminal. The builder uses Podman and a matching Fedora environment to create a native RPM.

```sh
tar -xzf vocum-1.0.0.tar.gz
cd vocum-1.0.0
./packaging/rpm/build.sh
rpm-ostree install ./vocum-1.0.0-1.fc*.x86_64.rpm
```

Reboot Bazzite to activate the package. The Bazzite RPM build and end-to-end microphone playback still await verification on a Bazzite host.

## Filter scope

Vocum targets one foreground voice and common background sounds such as fans, hiss, hum, and typing. Music and other voices can still come through. To check your setup, run `vocum --check` to exercise the CUDA model and `vocum --list-inputs` to see the microphones available to PipeWire.

Vocum’s own code, model weights, and project artwork are available under the MIT License.
