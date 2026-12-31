"""Exercise the portable release guards without a Debian root or a graphics card."""
import csv
import io
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parents[1] / "packaging/appimage"
old_path = sys.path[:]
sys.path.insert(0, str(HERE))
import build
sys.path.insert(0, str(HERE.parent / "flatpak"))
import bundle
import component_sources as components
import portable
sys.path[:] = old_path


class PortableTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def file(self, name, data=b""):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def test_flatpak_uses_baseline_tree_without_appimage_updater_or_host_libc(self):
        target = self.root / "out.flatpak"
        prefix = self.root / "stage"
        for file in ("bin/vocum", "bin/qt.conf", "lib/vocum/vocum-engine",
                     "lib/vocum/vocum-engine.bin", "share/doc/vocum/README.md"):
            self.file("stage/" + file, b"release")
        def initialise(work):
            stage = work / "bundle"
            files = stage / "files"
            files.mkdir(parents=True)
            return stage, files
        def export(stage, output):
            self.assertEqual(output, target)
            self.assertEqual((stage / "files/bin/vocum").read_bytes(), b"release")
            self.assertEqual({p.name for p in (stage / "files").iterdir()}, {"lib", "bin", "share"})
        with patch.object(bundle, "initialise", side_effect=initialise), \
             patch.object(bundle, "export_bundle", side_effect=export) as submit:
            bundle.baseline(prefix, target)
            for bad in ("lib/libc.so.6", "lib/private/ld-linux-x86-64.so.2", "updates"):
                extra = self.file("stage/" + bad)
                with self.assertRaises(ValueError):
                    bundle.baseline(prefix, target)
                extra.unlink()
            submit.assert_called_once()

    def test_wayland_both_plugin_layouts_and_portal(self):
        for plugin in portable.QT_PLUGINS:
            self.file(plugin)
        with self.assertRaisesRegex(SystemExit, "wayland-generic"):
            portable.qt_plugins(self.root)
        for plugin in ("platforms/libqwayland-generic.so", "platforms/libqwayland-egl.so",
                       "wayland-graphics-integration-client/libqt-plugin-wayland-egl.so"):
            self.file(plugin)
        self.assertIn("platforms/libqwayland-egl.so", portable.qt_plugins(self.root))
        self.file("platforms/libqwayland.so")
        self.file("platformthemes/libqxdgdesktopportal.so")
        paths = portable.qt_plugins(self.root)
        self.assertNotIn("platforms/libqwayland-egl.so", paths)
        self.assertIn("platforms/libqwayland.so", paths)
        self.assertIn("platformthemes/libqxdgdesktopportal.so", paths)
        self.assertIn("platforms/libqxcb.so", paths)

    def test_system_owns_graphics_but_not_audio_or_qt(self):
        for lib in ("libGL.so.1", "libEGL.so.1", "libfontconfig.so.1", "libc.so.6", "libcuda.so.1"):
            self.assertTrue(portable.HOST_LIBRARY.fullmatch(lib), lib)
        for lib in ("libQt6Core.so.6", "libpipewire-0.3.so.0", "libselinux.so.1", "libstdc++.so.6"):
            self.assertFalse(portable.HOST_LIBRARY.fullmatch(lib), lib)

    def test_inspect_dynamic_plugins_not_just_executables(self):
        self.file("lib/pipewire-0.3/protocol.so", b"\x7fELF")
        self.file("lib/client.conf", b"not code")

        def inspect(version="2.39", dynamic="", notes=""):
            def read(tool, *args):
                self.assertEqual(tool, "readelf")
                if "--notes" in args:
                    return notes
                if "--version-info" in args:
                    return "Name: GLIBC_2.44\nVersion needs section\nName: GLIBC_" + version + " Flags: none"
                return dynamic
            with patch.object(build, "output", side_effect=read):
                return build.check_portable(self.root, [], True)

        self.assertEqual(inspect(dynamic="Shared library: [libc.so.6]"), "2.39")
        with self.assertRaisesRegex(SystemExit, "exceeds glibc"):
            inspect("2.40")
        with self.assertRaisesRegex(SystemExit, "x86-64-v3"):
            inspect(notes="x86 ISA needed: x86-64-v3")
        with self.assertRaisesRegex(SystemExit, "libselinux"):
            inspect(dynamic="Shared library: [libselinux.so.1]")
        self.file("lib/libselinux.so.1")
        with self.assertRaisesRegex(SystemExit, "search path"):
            inspect(dynamic="(RUNPATH) Library runpath: [/usr/lib/x86_64-linux-gnu/pipewire-0.3]")

    def test_debian_source_versions_and_runtime(self):
        rows = list(csv.DictReader(components.INDEX.read_text().splitlines(), delimiter="\t"))
        inventory = io.StringIO()
        writer = csv.writer(inventory, delimiter="\t")
        writer.writerow(("Package base", "Source version"))
        for row in rows:
            if row["Path"].endswith(".dsc"):
                writer.writerow((row["Component"], row["Source version"]))
        data = inventory.getvalue().encode()
        files = components.sources(data)
        self.assertEqual(len(files), len(rows))
        self.assertTrue(any(f.package[0] == "pipewire" for f in files.values()))
        with self.assertRaisesRegex(ValueError, "Update the source index"):
            components.sources(data + b"new-library\t1.0\n")
        path, descriptor = next((p, f) for p, f in files.items() if p.endswith(".dsc"))
        name, version = descriptor.package
        text = f"Source: {name}\nVersion: {version}\nChecksums-Sha256:\n"
        with self.assertRaisesRegex(ValueError, "Unlisted source files"):
            components.check_descriptor(text, descriptor.package, files)
        with self.assertRaisesRegex(ValueError, "Missing or mismatched"):
            components.check_descriptor(text + " 0 1 missing.tar\n", descriptor.package, files)


if __name__ == "__main__":
    unittest.main()
