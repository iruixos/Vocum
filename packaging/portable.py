"""Stage Vocum's Qt and PipeWire clients from Debian or Arch packages."""
import os
from pathlib import Path
import re
import shutil
import subprocess
from urllib.parse import quote

# Fontconfig must understand the desktop's own cache format and /etc/fonts.
# The host also owns glibc, graphics libraries and its NVIDIA driver.
HOST_LIBRARY = re.compile(
    r"ld-linux-.*|linux-vdso.*|lib(c|m|dl|rt|pthread|resolv|util|mvec|anl)\.so\..*"
    r"|libfontconfig\.so\..*"
    r"|lib(GL|EGL|GLX|OpenGL|GLdispatch|GLESv[12]|drm\w*|gbm|vulkan|cuda|nvidia-.*)\.so\..*"
)
QT_PLUGINS = (
    "platforms/libqxcb.so", "platforms/libqoffscreen.so", "wayland-shell-integration/libxdg-shell.so",
    "wayland-decoration-client/libbradient.so", "imageformats/libqsvg.so",
    "iconengines/libqsvgicon.so", "kf6/kwindowsystem/KF6WindowSystemX11Plugin.so",
    "kf6/kwindowsystem/KF6WindowSystemKWaylandPlugin.so",
)
PW_MODULES = ("protocol-native", "client-node", "client-device", "adapter", "metadata",
              "session-manager", "rt")
SPA_PLUGINS = ("support/libspa-support.so", "support/libspa-dbus.so",
               "audioconvert/libspa-audioconvert.so", "audiomixer/libspa-audiomixer.so")


def output(*command):
    return subprocess.check_output(command, text=True, env={**os.environ, "LC_ALL": "C"}).strip()


def copy(source, dest):
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, dest)


def qt_plugins(directory):
    # Qt 6.8 separates the Wayland backends, newer Qt ships a single plugin.
    wayland = ("platforms/libqwayland.so",)
    if not (directory / wayland[0]).is_file():
        wayland = ("platforms/libqwayland-generic.so", "platforms/libqwayland-egl.so",
                   "wayland-graphics-integration-client/libqt-plugin-wayland-egl.so")
    portal = "platformthemes/libqxdgdesktopportal.so"
    paths = QT_PLUGINS + wayland + ((portal,) if (directory / portal).is_file() else ())
    missing = [name for name in paths if not (directory / name).is_file()]
    if missing:
        raise SystemExit("Missing Qt plugins: " + ", ".join(missing))
    return paths


def bundle_libraries(prefix):
    libdir = prefix / "lib"
    seeds = [prefix / "bin/vocum", libdir / "vocum/vocum-engine"]
    inputs = set()
    qt = Path(output("qmake6", "-query", "QT_INSTALL_PLUGINS"))
    plugins = (
        (qt, "qt6/plugins", qt_plugins(qt)),
        (Path(output("pkg-config", "--variable=moduledir", "libpipewire-0.3")), "pipewire-0.3",
         [f"libpipewire-module-{name}.so" for name in PW_MODULES]),
        (Path(output("pkg-config", "--variable=plugindir", "libspa-0.2")), "spa-0.2", SPA_PLUGINS),
    )
    for source_dir, subdir, files in plugins:
        for name in files:
            source = source_dir / name
            copy(source, libdir / subdir / name)
            seeds.append(source)
            inputs.add(source.resolve())

    # Resolve fresh executables before adding libraries to their relative search paths.
    libraries = {}
    for seed in seeds:
        for line in output("ldd", str(seed)).splitlines():
            if "=> not found" in line:
                raise SystemExit(f"{seed}: {line}")
            match = re.match(r"\s*([^/\s]+) => (/.+) \(0x[\da-f]+\)$", line)
            if match and not HOST_LIBRARY.fullmatch(match[1]):
                source = Path(match[2]).resolve()
                previous = libraries.setdefault(match[1], source)
                if previous != source:
                    raise SystemExit(f"Different providers of {match[1]}: {source}, {previous}")
    for soname, source in libraries.items():
        copy(source, libdir / soname)
        inputs.add(source)
    config = Path("/usr/share/pipewire/client.conf")
    copy(config, prefix / "share/pipewire/client.conf")
    inputs.add(config)
    return inputs


def debian_notices(inputs, licenses):
    """Keep the exact Debian source versions, including epochs and binary rebuilds."""
    remaining = set(inputs)
    owners = set()
    for line in output("dpkg-query", "-S", "--", *sorted(remaining)).splitlines():
        owner, _, path = line.partition(": ")
        if not re.fullmatch(r"[\w+.-]+(?::amd64)?", owner) or Path(path) not in remaining:
            raise SystemExit(f"Unexpected package owner: {line}")
        owners.add(owner)
        remaining.remove(Path(path))
    if remaining:
        raise SystemExit(f"Unowned package inputs: {remaining}")
    rows = ["Package\tVersion\tArchitecture\tPackage base\tUpstream\tLicense notice\tSource version\tSource URL"]
    fmt = r"${binary:Package}\t${Version}\t${Architecture}\t${source:Package}\t${Homepage}\t${source:Version}\n"
    for line in output("dpkg-query", "-W", "-f=" + fmt, "--", *sorted(owners)).splitlines():
        owner, version, arch, base, url, source_version = line.split("\t")
        if not base or not source_version or owner not in owners or arch not in ("amd64", "all"):
            raise SystemExit(f"Unexpected Debian package: {line}")
        owners.remove(owner)
        name = owner.partition(":")[0]
        copy(Path("/usr/share/doc") / name / "copyright", licenses / name / "copyright")
        snapshot = f"https://snapshot.debian.org/package/{quote(base)}/{quote(source_version)}/"
        rows.append("\t".join((name, version, arch, base, url, f"{name}/copyright", source_version, snapshot)))
    if owners:
        raise SystemExit(f"Missing package metadata: {owners}")
    shutil.copytree("/usr/share/common-licenses", licenses / "common-licenses", dirs_exist_ok=True)
    return rows


def write_notices(prefix, inputs):
    shared = prefix / "share"
    docs = shared / "doc/vocum"
    licenses = shared / "licenses"
    copy(Path(__file__).with_name("KissFFT-COPYING"), licenses / "gst-plugins-base-libs/KissFFT-COPYING")
    if not inputs or not all(path.is_file() for path in inputs):
        raise SystemExit("Expected installed files for the portable package inventory.")
    if Path("/etc/debian_version").is_file() and Path("/var/lib/dpkg/status").is_file():
        rows = debian_notices(inputs, licenses)
        (docs / "PORTABLE-PACKAGES.tsv").write_text("\n".join(rows) + "\n")
        return 1
    packages = set(output("pacman", "-Qqo", *sorted(inputs)).splitlines())
    rows = ["Package\tVersion\tArchitecture\tPackage base\tUpstream\tDeclared package licenses"]
    baseline = 1
    for desc in sorted(Path("/var/lib/pacman/local").glob("*/desc")):
        fields = {}
        for block in desc.read_text().strip().split("\n\n"):
            key, *values = block.splitlines()
            fields[key.strip("%")] = values
        name = fields["NAME"][0]
        if name not in packages:
            continue
        packages.remove(name)
        arch = fields["ARCH"][0]
        tier = re.fullmatch(r"x86_64(?:_v([234]))?|any", arch)
        if not tier:
            raise SystemExit(f"Unsupported package architecture {name} ({arch})")
        baseline = max(baseline, int(tier[1] or 1))
        base = fields.get("BASE", [name])[0]
        metadata = [name, fields["VERSION"][0], arch, base,
                    fields.get("URL", [""])[0], " ".join(fields.get("LICENSE", []))]
        rows.append("\t".join(metadata))
        for pkg in {name, base}:
            source = Path("/usr/share/licenses") / pkg
            if source.is_dir():
                shutil.copytree(source, licenses / pkg, dirs_exist_ok=True)
        for identifier in fields.get("LICENSE", []):
            source = Path("/usr/share/licenses/spdx") / (identifier + ".txt")
            if source.is_file():
                copy(source, licenses / "spdx" / source.name)
    if packages:
        raise SystemExit(f"Missing package metadata: {', '.join(sorted(packages))}")
    (docs / "PORTABLE-PACKAGES.tsv").write_text("\n".join(rows) + "\n")
    return baseline
