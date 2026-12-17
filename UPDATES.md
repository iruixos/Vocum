# Publishing Vocum AppImage updates

[User controls](README.md#appimage-updates) · [Release notes](RELEASE_NOTES_1.2.3.md) · [GitHub Releases](https://github.com/iruixos/Vocum/releases)

**Vocum 1.2.3 is the first version with the updater.** Install it manually once. Both AppImages share one Vocum feed. Filtering and the **Listen** control belong to the audio session. The update process has no microphone input.

## Upload checklist for release-1.2.3

Commit the contents of the source tree, including `sign_updates.py`, `packaging/updater/public.pem`, the tests, and release notes. If working from the export, extract `vocum-1.2.3.tar.gz` and copy the **contents** of its `vocum-1.2.3/` directory, including dotfiles, into the repository. The source archive contains all package recipes. The private key and its passphrase must stay off GitHub.

Create a draft for the source commit with tag **release-1.2.3**. Paste the release notes and attach the following files individually, preserving names, case and bytes.

| File | Purpose |
| --- | --- |
| `Vocum-1.2.3-x86_64-v3.AppImage` | Bundled Qt, KDE and audio libraries |
| `Vocum-1.2.3-x86_64-system-libs.AppImage` | Baseline Vocum binaries with host libraries |
| `updates-v1.json` | Signed metadata for both editions |
| `updates-v1.json.sig` | Raw 64-byte Ed25519 signature |
| `vocum-1.2.3.tar.gz` | Source code, assets, tests and build recipes |
| `Vocum-1.2.3-x86_64-v3.flatpak` | Manual Flatpak installation |
| `Vocum-1.2.3-SHA256SUMS.txt` | Checksums of the preceding six files |

Mark the stable release **Latest**. A tag by itself or a single ZIP containing the files cannot serve the updater. Once the assets are public, run the [public verification](#verify-the-published-release).

## Prepare a new version

1. Keep the original Vocum signing key. Only the [public key](packaging/updater/public.pem) belongs in the project. Store protected backups of the encrypted private PEM and the passphrase separately. Losing the key requires a new trust path for existing users. Never put release secrets in a source tree, build logs, workflow files, or upload directories.
2. Change `pkgver` in [PKGBUILD](PKGBUILD). The panel, AppImage builders, Flatpak builders and signer read this version. Update [the RPM spec](packaging/rpm/vocum.spec), [Flatpak metadata](packaging/flatpak/com.iruixos.Vocum.metainfo.xml), README and release notes. For preview AppImages use a version such as `1.2.4rc1`.
3. Write `RELEASE_NOTES_<version>.md` **before building**. Put the user-facing changes under `## What’s new`. The builder takes the Markdown up to the next level-two heading, with a limit of 64 KiB, and embeds it in each AppImage. The confirmation works offline. Changes made later on GitHub do not alter installed notes.
4. Keep each edition’s CPU and library requirements stable. Start each version at revision 1. For a packaging fix to an existing version, pass `--revision 2` to the affected build and include the original, byte-identical file for any unchanged edition. The filename gains `-r2` only for rebuilt editions. Never assign different bytes to a previously published version and revision.

### Build and test

Run these Bash commands from a clean Vocum source tree with the [build dependencies](README.md#rebuild-the-portable-packages). Use a trusted executable standalone Type 2 runtime and matching notices. The x86-64 runtime used for 1.2.3 is revision `fedfad5`, SHA-256 `617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46`.

```bash
set -euo pipefail
version=$(sed -n 's/^pkgver=//p' PKGBUILD)
runtime=/path/to/runtime-x86_64
build=$(mktemp -d)
out="dist/release-$version"
python3 -B -m unittest discover -s tests
python3 -B packaging/appimage/test_apprun.py
# This toolchain setting keeps the system-libs build at baseline on the release machine.
export CXX='g++ -fuse-ld=lld -Wa,-march=generic64+ibt'
python3 -B tests/upgrade_pilot.py --runtime "$runtime"
python3 -B tests/upgrade_pilot.py --runtime "$runtime" --bundled
python3 -B packaging/appimage/build.py --system-libs --runtime "$runtime" --output-dir "$build"
unset CXX
python3 -B packaging/appimage/build.py --runtime "$runtime" --output-dir "$build"
./packaging/rpm/build.sh --source-only --output "$build"
python3 -B packaging/flatpak/build-local.py --output-dir "$build"
images=("$build/Vocum-$version-x86_64-system-libs.AppImage" "$build/Vocum-$version-x86_64-v3.AppImage")
for image in "${images[@]}"; do
    "$image" --appimage-extract-and-run --version
    "$image" --appimage-extract-and-run --update-info
done
openssl pkey -pubin -in packaging/updater/public.pem -outform DER | sha256sum
```

The pilot compiles a temporary copy and uses disposable keys, a simulated HTTPS connection, an offscreen Qt driver and a mock audio helper. It checks the schedule, hidden panel, optional previews, signature and hash handling, Later, the restart handshake, profile retention, audio consent, release notes, rollback and rejection of a failed build. It never contacts GitHub, opens your microphone or replaces an installed copy. Add `--screenshots /path/to/empty-directory` to retain test screenshots.

Before signing, check each trusted build on representative hardware. Run `--check` and `--list-inputs`, exercise your saved microphone and headphones, and test a second launch in a session with D-Bus. Test ordinary FUSE and extraction launches, the tray and **At login**. Compare the version, revision, edition and public key fingerprint with your trusted inputs. The signer checks the embedded identity and bytes, but cannot judge the functionality of a release.

### Sign the finished AppImages

Use the same Bash session. Change the key path to your encrypted Vocum Ed25519 PKCS#8 file. OpenSSL prompts for the passphrase. You can supply `--passphrase-file /protected/path` for offline signing. Keep both files owner-only (mode 600) and the enclosing directory private (700). Only the public key goes into the AppImages. The signer refuses to reuse a metadata directory.

```bash
key=/protected/path/to/private.pem
python3 -B sign_updates.py create --key "$key" --out "$out" "${images[@]}"
cp -- "${images[@]}" "$build/vocum-$version.tar.gz" "$build/Vocum-$version-x86_64-v3.flatpak" "$out/"
python3 -B sign_updates.py verify --out "$out" "$out"/*.AppImage
(
    cd "$out"
    sha256sum -- *.AppImage *.flatpak *.tar.gz updates-v1.json updates-v1.json.sig > "Vocum-$version-SHA256SUMS.txt"
    sha256sum -c "Vocum-$version-SHA256SUMS.txt"
)
```

The signature covers the exact metadata bytes, which bind the version, revision, edition, filename, byte count and SHA-256 of each AppImage. The Flatpak and source archive have checksums only. Metadata expires after 180 days by default. Use `--days N` for 1–365 days. Publish fresh signed metadata before expiry. An expired manifest cannot authorize a new install.

### Verify the published release

Run this from the corresponding source tree with the same trusted local assets. Everything except `verify --github` in the signer runs offline.

```bash
out=dist/release-1.2.3
python3 -B sign_updates.py verify --github --out "$out" "$out"/*.AppImage
```

Stable clients and the verifier use [GitHub Latest](https://github.com/iruixos/Vocum/releases/latest) and its `/download/<filename>` links. No tag prefix is inferred from a version. The signer's default label is `release-<version>`, plus the revision suffix for rebuilds. The stable release must include every supported edition, the JSON and the signature.

Mark preview builds as **pre-release** on GitHub. Opted-in clients also consult the five most recent distinct release links in [Vocum’s Atom feed](https://github.com/iruixos/Vocum/releases.atom). Only same-repository release links are used. Titles and dates do not select executable code. A preview suffix selects this verification path automatically. For a numeric build marked as a GitHub pre-release, add `--prerelease` to `verify --github`. Stable-only users wait for a newer stable version or revision.

## Installation and recovery

The [AppImage supervisor](packaging/updater/supervisor.py) starts the primary panel with a private pair of pipes. The [Qt controller](ui/updates.cpp) handles preferences and prompts. File selection, networking and signature checks remain in the supervisor. Help, version, diagnostics and audio commands bypass it.

The [installer](packaging/updater/installation.py) verifies a compatible candidate beside the current AppImage, including a version probe. Approval names that specific file digest. After a second verification the GUI stops its helper, closes and returns a dedicated status. A normal quit, crash or interrupted download cannot authorize replacement. The supervisor exchanges the files atomically at the original path and waits for the new primary GUI to acknowledge its version and revision. Resuming filtering also requires consent and a successful settings save. Listening remains off.

If the new process exits before acknowledgement, the supervisor attempts to restore the old AppImage, reopen it, and skip that failed digest. A slow, still-running process is left alone. If recovery fails, quit all copies and manually replace the file with a known-good AppImage. Keep the private `.vocum-update-*` directory while diagnosing a failed installation. It contains local recovery state and may hold the previous executable.
