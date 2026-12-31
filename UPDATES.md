# Publishing Vocum 1.3.0

[User controls](README.md#appimage-updates) · [Release notes](RELEASE_NOTES_1.3.0.md) · [GitHub Releases](https://github.com/iruixos/Vocum/releases)

The stable tag is **`release-1.3.0`** on **`main`**. Its application version is **`1.3.0`**, packaging revision **1**. After approval, publish it as a stable release and select **Latest**. A new independent stable profile checks at startup and every six hours. **Include pre-releases** starts off. Saved preferences and linked Verity choices remain in force.

AppStream and RPM use `~beta` for future previews so they sort below the corresponding stable build. The RPM recipe maps that suffix back to the upstream source name. Filename and Git tag conventions are unchanged. The build version selects the settings profile, login flags and update defaults. Test a new profile, Classic migration to Cadence and a saved Temporal choice with `python3 -IB tests/profiles.py build/vocum`. Check that a login action for the other channel cannot start a microphone.

## Release assets

Upload these sixteen files with their exact names. The updater needs both manifest files and uses the edition recorded in each image. Keep the optional source ZIP for local transfer and review.

| Files | Count | Purpose |
| --- | ---: | --- |
| `Vocum-1.3.0-x86_64.AppImage` and its `.sha256` | 2 | Recommended bundled build |
| `Vocum-1.3.0-x86_64-v3.AppImage` and its `.sha256` | 2 | Same baseline payload, dedicated identity for earlier v3 installations |
| `Vocum-1.3.0-x86_64-system-libs.AppImage` and its `.sha256` | 2 | Host Qt, KDE and audio libraries |
| `Vocum-1.3.0-x86_64.flatpak` and its `.sha256` | 2 | Freedesktop 25.08, stable branch, baseline x86-64 |
| `vocum-1.3.0.tar.gz` | 1 | Vocum source, models, notices, tests and packaging recipes |
| `Vocum-1.3.0-third-party-sources.tar` | 1 | Source packages for bundled libraries and the Type 2 runtime |
| `verity-compat-v1.json` and `verity-compat-v1.json.sig` | 2 | Vocum’s signed historical download list for Verity |
| `updates-v1.json` and `updates-v1.json.sig` | 2 | One signed stable manifest covering all three AppImages |
| `SHA256SUMS` and `SHA256SUMS.sig` | 2 | Signed checksums covering the fourteen files above |

Renaming a file cannot change its embedded identity. The v3 build carries a distinct, authenticated marker. Check [the source inventory](packaging/appimage/source-files.tsv) before changing any bundled dependencies.

## Build and check

Use a trusted, separate **Debian 13 amd64** development root. The release builder runs in a network-isolated Bubblewrap namespace, with the root mounted read-only. It copies only the files listed by `bash packaging/source.sh --list`. The host needs unprivileged user namespaces, Bubblewrap, Bash, Python 3.11+, OpenSSL 3, GNU tar and coreutils. Fetching missing component sources also needs curl.

For the release Flatpak, the host also needs Flatpak, the installed `org.freedesktop.Platform/x86_64/25.08` runtime, `desktop-file-validate`, `appstreamcli` and `rsvg-convert`. The `--flatpak` option takes the checked Debian install tree before staging AppImage files. The bundle keeps the existing `app/com.iruixos.Vocum/x86_64/stable` ref and desktop permissions. It excludes the AppImage supervisor, runtime and private glibc. Check the bundle in a disposable profile, including an upgrade from 1.2.4, before signing the release checksums.

On a Debian host with the current archive keyring and [mmdebstrap](https://manpages.debian.org/trixie/mmdebstrap/mmdebstrap.1.en.html), one way to create the build root is the following.

```bash
tools=build-essential,pkg-config,python3,python3-numpy,openssl,ca-certificates,binutils,dpkg-dev,patchelf,squashfs-tools
qt=qt6-base-dev,qt6-base-private-dev,qt6-base-dev-tools,qt6-qpa-plugins,qt6-svg-dev,qt6-svg-plugins,qt6-wayland,qmake6,qt6-xdgdesktopportal-platformtheme,libwayland-dev,libwayland-bin,wayland-protocols
desktop=libkf6dbusaddons-dev,libkf6windowsystem-dev,fontconfig,fonts-dejavu-core,libegl1,libgl1,libopengl0,libgles2,libxcb-cursor0,dbus-daemon,desktop-file-utils
audio=libgstreamer-plugins-base1.0-dev,libpipewire-0.3-dev,libpipewire-0.3-common,libpipewire-0.3-modules,libspa-0.2-modules,pipewire-bin
mmdebstrap --mode=unshare --variant=minbase --architectures=amd64 \
  --include="$tools,$qt,$desktop,$audio" trixie vocum-debian13.tar https://deb.debian.org/debian
```

Extract the trusted archive once, as your normal user, into a new directory outside the source tree. Retain the symlinks, package owner lists and copyright notices.

```bash
export DEBIAN_ROOT="$HOME/.cache/vocum-debian13"
mkdir -p "$DEBIAN_ROOT"
tar --no-same-owner --exclude='./dev/*' --exclude='dev/*' -xf vocum-debian13.tar -C "$DEBIAN_ROOT"
```

Use the upstream [AppImage Type 2 runtime](https://github.com/AppImage/type2-runtime) at revision `fedfad5`. Its standalone x86-64 SHA-256 is `617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46`. Run from the reviewed Vocum source tree with a fresh output directory.

```bash
set -euo pipefail
version=1.3.0
tag=release-1.3.0
runtime=/path/to/runtime-x86_64
build="$PWD/dist/local/$tag"
python3 -IB packaging/appimage/portable_release.py --runtime "$runtime" --check
python3 -IB packaging/appimage/portable_release.py --runtime "$runtime" --flatpak --output-dir "$build"
bash packaging/source.sh --release "$build/vocum-$version.tar.gz"
python3 -IB packaging/appimage/component_sources.py --output-dir "$build" --cache "$HOME/.cache/vocum-sources" --fetch
python3 -IB packaging/appimage/component_sources.py --output-dir "$build" --verify
(cd "$build" && sha256sum -c -- *.AppImage.sha256 *.flatpak.sha256)
```

A newer Debian point release may change the source package versions. The source check intentionally stops on a mismatch. Resolve those versions from the same Debian snapshot as the binary packages and review the [component index](packaging/appimage/source-files.tsv). Check each source descriptor and all its files against the signed Debian Sources index. Preserve the runtime component rows when the runtime is unchanged. `--fetch` uses the listed HTTPS mirrors and checks sizes and digests. The same directory layout can be populated from an existing verified source archive for offline builds.

The builder audits linked Vocum instructions and ELF architecture notes. It checks versioned glibc imports through 2.39 on all ELF files, dependencies and search paths on the bundled plugins, and both executable entry points. Debian’s absolute PipeWire module search paths are removed from the private copies so dependencies such as libselinux resolve inside the bundle. The system-libraries edition has separate host requirements. The old `--v3-libraries` recipe is incompatible with the portable target.

### Regression checks

On a development system with the [native dependencies](README.md#build-from-source), test the build with a private profile. The discovery check starts a private PipeWire server. Session recovery requires the NVIDIA driver and WirePlumber’s policy profile. The Wayland test uses a virtual KWin session and requires `dbus-run-session` and `kwin_wayland`.

```bash
make -j3 all test
build/test-models --gpu
python3 -IB tests/discovery.py build/vocum-engine
python3 -IB tests/session_recovery.py build/vocum-engine
python3 -IB tests/panel.py build/test-panel --wayland --scale 1.25
python3 -IB tests/panel.py build/test-panel --blur
python3 -B tests/upgrade_pilot.py --runtime "$runtime"
python3 -B tests/upgrade_pilot.py --runtime "$runtime" --bundled
for image in "$build"/*.AppImage; do
    "$image" --appimage-extract-and-run --check-runtime
    "$image" --appimage-extract-and-run --check
    "$image" --appimage-extract-and-run --check-temporal
    "$image" --appimage-extract-and-run --check-cadence
    CUDA_VISIBLE_DEVICES="" "$image" --appimage-extract-and-run --check-cadence
done
```

Test the system and bundled editions with a separate KDE Wayland session. Confirm that the title bars for the main window, Settings and the post-update confirmation show the V where the compositor supports `xdg-toplevel-icon-v1`. Qt 6.8 builds generate the client code for this protocol using `wayland-scanner`. The default panel test checks the opaque fallback. The additional `--blur` check requires KWin with OpenGL and background blur. Check the Wayland blur requests in the final bundled images too. Only the two portable bundles build `BUNDLED_WAYLAND_BLUR=1` using the matching Qt private headers and `wayland-scanner`. Use separate build directories for the two configurations.

Exercise the call preset with the [voice checks](engine/VOICE.md#reproducing-the-checks). Use a public test recording and a private graph. Verify opening and closing, quiet word starts, live updates with no restart, and the separate speaker echo option. Check 0%, 50% and 85% on the virtual microphone. Confirm raw listening in standby creates only headphone playback and that switching sources while filtering leaves the outgoing microphone intact.

Check [Cadence framing and timing](engine/CADENCE.md#reproduce-the-checks) with both buffer requests. Test the CPU-only path with CUDA hidden and the GPU set to Automatic. Confirm that a missing pinned card stays unavailable.

In 1.3.0 `--check` and `--check-cadence` both test Cadence. The Temporal test requires CUDA. List GPUs locally with `--list-gpus`. Pass a returned identifier to `--check --gpu ID`, `--check-temporal --gpu ID` and `--check-cadence --gpu ID` to test that specific device. Keep identifiers out of public reports. The simulated driver in `make test` covers duplicate models, reordering and missing cards.

Run the upgrade pilots inside a compatible build environment. They compile temporary apps, sign with disposable keys, simulate GitHub and check update consent, rollback and recovery. No release key or live microphone is needed. Check Orbit and Dock at 100%, 125%, 150% and 200%, including focus after Settings closes. Repeat the hardware tests on each target desktop where possible.

## Sign the finished builds

Sign only the final, tested images with the original Vocum key corresponding to the [embedded public key](packaging/updater/public.pem). Keep keys and passphrases outside the checkout, the build root and all release directories. For every stable and preview release, the project maintainer signs locally through Vocum’s KDE Wallet entry using the shared release tools. Set `release_tools` to the trusted directory containing `sign_from_store.py` and `check_release.py`. If the wallet or key is unavailable, stop before publishing. Verify any existing signature instead of replacing it.

```bash
out="$PWD/dist/signed/$tag"
images=("$build/Vocum-$version-x86_64.AppImage" "$build/Vocum-$version-x86_64-v3.AppImage" "$build/Vocum-$version-x86_64-system-libs.AppImage")
python3 -IB "$release_tools/sign_from_store.py" Vocum --tag "$tag" --out "$out" "${images[@]}"
# Place the two reviewed, already signed historical files in the build directory.
cp -n -- "$build"/verity-compat-v1.json{,.sig} "$out/"
cp -- "${images[@]}" "$build"/*.AppImage.sha256 "$build"/*.flatpak{,.sha256} "$build/vocum-$version.tar.gz" "$build/Vocum-$version-third-party-sources.tar" "$out/"
python3 -IB sign_updates.py verify --out "$out" "$out"/*.AppImage
(
    cd "$out"
    sha256sum -- *.AppImage *.AppImage.sha256 *.flatpak *.flatpak.sha256 *.tar.gz *.tar updates-v1.json updates-v1.json.sig verity-compat-v1.json verity-compat-v1.json.sig > SHA256SUMS
    sha256sum -c SHA256SUMS
)
# Sign SHA256SUMS separately with the same Vocum Ed25519 release identity.
openssl pkeyutl -verify -pubin -inkey packaging/updater/public.pem -rawin \
  -in "$out/SHA256SUMS" -sigfile "$out/SHA256SUMS.sig"
python3 -IB "$release_tools/check_release.py" Vocum --version "$version" --channel stable \
  --tag "$tag" --out "$out" --inventory "$out/SHA256SUMS" "${images[@]}"
```

The standalone `sign_updates.py verify` command above needs only the public key. The signature authenticates the manifest bytes that bind edition, filename, size, version, revision and digest. The individual checksums and source archives are separate from this update signature.

## Verify after publication

The signer discovers the public tag using GitHub’s [Atom feed](https://github.com/iruixos/Vocum/releases.atom) for preview builds. The publisher can check the uploaded bytes from the same source tree and signed staging directory.

```bash
python3 -B sign_updates.py verify --github --out "$out" "$out"/*.AppImage
```

[Latest](https://github.com/iruixos/Vocum/releases/latest) serves stable builds. Opted-in clients also check up to five recent distinct release links from this repository. Only authenticated version and revision values determine which compatible upgrade is newer. For a numeric version marked as a pre-release use `--prerelease` with `verify --github`.

## Next release

1. Update `pkgver` in [PKGBUILD](PKGBUILD), the [RPM spec](packaging/rpm/vocum.spec), [Flatpak metadata](packaging/flatpak/com.iruixos.Vocum.metainfo.xml), the README and these instructions. The UI uses the package version. For example, `1.3.0` produces `release-1.3.0`. For a future beta, use `1.4.0beta1` in PKGBUILD, `1.4.0~beta1` in AppStream and the RPM spec, and `beta-1.4.0-1` as the tag.
2. Write `RELEASE_NOTES_<version>.md` before building. The source package and installed documentation include only the note matching the build version. Keep older notes in the release history. The post-update confirmation embeds up to 64 KiB of the **What’s new** section, stopping at the next level-two heading. Export a versioned header for each beta, following [the Beta 16 header](resources/readme-header-1.3.0.png). Update the links and release tag.
3. Each version starts at packaging revision 1. A packaging-only rebuild of an existing version uses `--revision 2` and appends `-r2`. A new beta increments the beta number. Retain byte-identical original files for any unchanged editions. Never reuse an existing version and revision for different bytes.

## Installation and recovery

The [supervisor](packaging/updater/supervisor.py) uses a private control channel with the [panel](ui/updates.cpp). Diagnostics bypass the updater. The [installer](packaging/updater/installation.py) stages a compatible candidate next to the current AppImage, verifies its digest and checks its version. For targets from 1.3.0 Beta 4 onwards it also checks the audio helper with `--check-runtime` before the panel offers a restart. Older builds lack that diagnostic.

**Restart & install** approves that specific build. The panel stops the audio helper, the supervisor exchanges files atomically and waits for the new GUI to acknowledge the expected build. Listening always starts off. Resuming filtering requires explicit consent, a saved input and a newer build in the same known profile. A switch between beta and stable, a downgrade or a target with an unknown profile starts idle. This policy takes effect when the installed updater is Beta 9 or newer.

If startup fails before acknowledgement, the supervisor attempts to restore the previous file and skip the failed digest. A slow, still-running process is left alone. If recovery fails, quit all copies and restore a known-good AppImage. Keep the adjacent `.vocum-update-*` directory until diagnosis is complete. It may hold the previous executable.

## Version selection checks

The **Choose version…** command lists up to ten other signed releases from Latest and the recent repository feed. At Latest, a full ten-tag Atom window may hide the previous stable version. In that case, the picker reserves a place for the preceding published stable tag using the same bounded 30-release request as the optional date labels. It ignores draft, pre-release and malformed entries and builds every download URL locally. A hint must match the authenticated stable version, revision and tag. Ordinary checks never use this endpoint. It verifies the actual manifest, its expiry and the target for this installation. Tag metadata may be cached in memory for five minutes. **Refresh** requests a new list. A partial response shows a warning. Selecting an entry re-reads and verifies the chosen manifest and digest before downloading anything executable.

- A preview requires **Include pre-releases**. A numeric build newer than Latest also counts as a preview. For an installed beta, a newer stable release takes priority in automatic checks.
- Only a deliberate selection can go backwards. The manual switch is bound to the verified digest, preview permission and edition confirmation. It preserves the highest versions recorded for automatic checks. A rejected or changed file cannot replace the installed image.
- Vocum 1.2.3, 1.2.4 and 1.3.0 Betas 1–9 require NVIDIA. The picker checks the current helper’s GPU list. After an explicit choice and download verification, it runs the signed target’s own `--check` diagnostic before preparing a switch. It never passes new diagnostics to those earlier versions.
- The original 1.2.3, 1.2.4 and 1.3.0 Betas 1–3 bundles require x86-64-v3 and glibc 2.43. If a standard build has no same-edition target, the chooser can offer that specific older bundle when the loader reports v3 support. It checks compatibility again before installation, requires an explicit switch and tests the downloaded executable. A switch changes the edition for future checks. Ordinary checks never take that path.
- Open **Settings → Updates** from the footer, tray and About. Check that the page can list versions and track downloads while another page has unsaved edits. Cancel an in-flight preview opt-in and confirm a late response cannot offer that build on the stable channel. Exercise the restart warning with an unsaved change and verify that cancelling preserves the draft.
- Verify **Back**, **Later**, **Review download** and **Refresh**, including a change of selection after ticking the v3 box. Confirm downgrades start idle. A successful switch to stable disables pre-release checks in the beta profile on restart. Failed startup and recovery restore that preference. The stable profile remains independent. Test only on disposable copies.

## Sharing update choices

The [AppImage supervisor](packaging/updater/supervisor.py) uses [coordination v1](packaging/updater/coordination.py) after explicit linking in Verity. The file is `$XDG_STATE_HOME/org.iruixos.verity/coordination-v1/vocum.json`, falling back to `~/.local/state`. The shared directory is private. Writes use an exclusive advisory lock, a checked generation and atomic replacement. A separate `verity.json` supplies the global pause. The on-disk record contains release preferences and SHA-256 identifiers derived from absolute paths, never a launch command or download location.

Automatic checks move to Verity while linked. Manual operations still require this app’s normal approval and signature checks. Keep the original signing key and existing replay, failed-build and pending-trial checks. A version selection holds that copy. Selecting stable opts linked clients out of previews. A pause delays scheduled checks and reminders. A hold keeps routine upgrades off until resumed. A global pause and an app pause can overlap.

The supervisor listens for local changes while the GUI is open and checks again before acting. A changed generation invalidates existing offers and version selections. Reopen the update panel and review the current choices after a conflict. A malformed or insecure profile blocks the shared operation. Unlinking restores the independent client preferences. A release that predates coordination cannot read the profile. Use Verity to manage an older copy without an updater.

Run `python3 -B -m unittest discover -s tests -p test_coordination.py` to exercise both directions, stale edits, live linking, holds and calendar deadlines under a temporary account.

This release also supplies `verity-compat-v1.json` and `verity-compat-v1.json.sig`. These are a separate, signed list of specific historical assets. They authorize only Verity’s explicit version picker. They are never input to this app’s ordinary update client. Verify the exact bytes against this project’s public key before distribution.

```sh
openssl pkeyutl -verify -pubin -inkey packaging/updater/public.pem -rawin \
  -in "$out/verity-compat-v1.json" -sigfile "$out/verity-compat-v1.json.sig"
```
