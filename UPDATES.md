# Publishing Vocum 1.3.0 Beta 3

[User controls](README.md#appimage-updates) · [Release notes](RELEASE_NOTES_1.3.0beta3.md) · [GitHub Releases](https://github.com/iruixos/Vocum/releases)

Use **`beta-1.3.0-3`** for the tag, **`1.3.0beta3`** for the application version and **1** for the packaging revision. Publish as a **pre-release**. Keep 1.2.4 as Latest. The AppImage update channel is `preview`. A new beta profile starts with automatic checks and **Include pre-releases** switched off. To look for the next beta, enable **Include pre-releases** and click **Check for updates**.

## Beta assets

| File | Purpose |
| --- | --- |
| `Vocum-1.3.0beta3-x86_64-v3.AppImage` | Recommended portable build with bundled libraries |
| `Vocum-1.3.0beta3-x86_64-system-libs.AppImage` | Baseline executables with host libraries |
| Each corresponding `.AppImage.sha256` | Verify an individual download |
| `vocum-1.3.0beta3.tar.gz` | Source, model, notices, tests and packaging recipes |
| `updates-v1.json` and `updates-v1.json.sig` | Signed AppImage update channel |

Attach files individually with names and case preserved. Without the signed pair, only manual downloads are available. The optional transfer ZIP belongs in the maintainer workspace. Keep it out of the download checksums unless you also attach it. Keep private keys, training recordings, checkpoints and local verification material out of the release.

## Build and check

Run in a clean checkout. Use a trusted standalone Type 2 runtime. The original runtime for this release is revision `fedfad5` with SHA-256 `617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46`. The following settings target the release build machine. Check [dependencies](README.md#build-from-source) and [training inputs](engine/TEMPORAL.md) separately. Building the app uses the included weights.

```bash
set -euo pipefail
runtime=/path/to/runtime-x86_64
libraries=/path/to/Vocum-1.2.4-x86_64-v3.AppImage
build=$(mktemp -d)
version=$(sed -n 's/^pkgver=//p' PKGBUILD)
tag=$(PYTHONPATH=packaging python3 -B -c 'from vocum_build import VERSION,release_tag; print(release_tag(VERSION))')
sha256sum -c engine/temporal.sha256
make -j2 test
export CXX='g++ -fuse-ld=lld -Wa,-march=generic64+ibt'
python3 -B tests/upgrade_pilot.py --runtime "$runtime"
python3 -B packaging/appimage/build.py --runtime "$runtime" --system-libs --output-dir "$build"
python3 -B tests/upgrade_pilot.py --runtime "$runtime" --bundled --v3-libraries "$libraries"
python3 -B packaging/appimage/build.py --runtime "$runtime" --v3-libraries "$libraries" --output-dir "$build"
unset CXX
bash packaging/source.sh --release "$build/vocum-$version.tar.gz"
for file in "$build"/*.AppImage; do
    "$file" --appimage-extract-and-run --version
    "$file" --appimage-extract-and-run --update-info
    "$file" --appimage-extract-and-run --check
    "$file" --appimage-extract-and-run --check-classic
done
```

The bundled beta uses [the 1.2.4 v3 library set](https://github.com/iruixos/Vocum/releases/download/release-1.2.4/Vocum-1.2.4-x86_64-v3.AppImage). The builder checks the entire original AppImage against SHA-256 fcf69b16d3e6a7115f522c26d8612d56d028b614f40dbd704a92f30ff0160435 before extracting it with unsquashfs. It reuses libraries, plugins, client configuration, the package inventory and third-party notices. Both Vocum programs, the updater, runtime and application files come from the new build. The builder checks both fresh binaries for baseline ISA compatibility and missing library providers. Revisit this pin when libraries need updating. On a compatible native v3 build host, omit the library option to bundle the installed dependencies.

For the Dock regression test, run `python3 -IB tests/panel.py build/test-panel --wayland` after `make test`. It needs `dbus-run-session` and `kwin_wayland`. It switches layouts with a simulated microphone inside a private virtual desktop. Repeat with `--scale 1.25` to test fractional scaling.

The pilot builds a temporary app and uses disposable signing keys, a simulated network, an offscreen panel and a mock audio helper. It exercises both update channels, restart consent, failure recovery and rollback. It cannot authenticate a public release. Check the real microphone, speaker echo and headphones before inviting testers.

## Sign the finished builds

Use the original Vocum signing key corresponding to [the embedded public key](packaging/updater/public.pem). Keep encrypted signing material and its passphrase separate, outside the checkout and all release folders. The signer asks for the passphrase. To use already built images, set `build` to the directory containing both original AppImages and the tarball. Use a fresh directory for signed staging.

```bash
version=1.3.0beta3
tag=beta-1.3.0-3
out="dist/signed/$tag"
images=("$build/Vocum-$version-x86_64-v3.AppImage" "$build/Vocum-$version-x86_64-system-libs.AppImage")
python3 -B sign_updates.py create --key /protected/path/to/private.pem --tag "$tag" --out "$out" "${images[@]}"
cp -- "${images[@]}" "$build/vocum-$version.tar.gz" "$out/"
python3 -B sign_updates.py verify --out "$out" "$out"/*.AppImage
(
    cd "$out"
    for image in *.AppImage; do sha256sum -- "$image" > "$image.sha256"; done
    sha256sum -- *.AppImage *.AppImage.sha256 *.tar.gz updates-v1.json updates-v1.json.sig > SHA256SUMS
    sha256sum -c SHA256SUMS
)
```

The signature covers the metadata bytes that bind each edition, filename, size, version, revision and digest. Testers who only download an AppImage can use the individual checksum. Checksums alone do not verify a publisher.

## Verify after publication

The signer discovers the public tag using GitHub’s [Atom feed](https://github.com/iruixos/Vocum/releases.atom) for preview builds. The publisher can check the uploaded bytes from the same source tree and signed staging directory.

```bash
python3 -B sign_updates.py verify --github --out "$out" "$out"/*.AppImage
```

[Latest](https://github.com/iruixos/Vocum/releases/latest) serves stable builds. Opted-in clients also check up to five recent distinct release links from this repository. Only authenticated version and revision values determine which compatible upgrade is newer. For a numeric version marked as a pre-release use `--prerelease` with `verify --github`.

## Next beta

1. Update `pkgver` in [PKGBUILD](PKGBUILD), the [RPM spec](packaging/rpm/vocum.spec), [Flatpak metadata](packaging/flatpak/com.iruixos.Vocum.metainfo.xml), the README and these instructions. The UI uses the package version. For Beta 4, `1.3.0beta4` produces `beta-1.3.0-4`. A stable version continues to produce `release-<version>`.
2. Write `RELEASE_NOTES_<version>.md` before building. The source package and installed documentation include only the note matching the build version. Keep older notes in the release history. The post-update confirmation embeds up to 64 KiB of the **What’s new** section, stopping at the next level-two heading. Reuse [the Beta header](resources/readme-header-beta.png) for the next beta and update the tag in the GitHub release description.
3. Each version starts at packaging revision 1. A packaging-only rebuild of an existing version uses `--revision 2` and appends `-r2`. A new beta increments the beta number. Retain byte-identical original files for any unchanged editions. Never reuse an existing version and revision for different bytes.

## Installation and recovery

The [supervisor](packaging/updater/supervisor.py) uses a private control channel with the [panel](ui/updates.cpp). Diagnostics bypass the updater. The [installer](packaging/updater/installation.py) stages a compatible candidate next to the current AppImage, verifies its digest and checks its version. **Restart & install** approves that specific build. The panel stops the audio helper, the supervisor exchanges files atomically and waits for the new GUI to acknowledge the expected build. Listening always starts off. Resuming filtering requires explicit consent and a saved beta input.

If startup fails before acknowledgement, the supervisor attempts to restore the previous file and skip the failed digest. A slow, still-running process is left alone. If recovery fails, quit all copies and restore a known-good AppImage. Keep the adjacent `.vocum-update-*` directory until diagnosis is complete. It may hold the previous executable.
