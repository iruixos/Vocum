"""Cross-check the release identity, source manifest and model payload."""

import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SOURCE / "packaging"))
from vocum_build import VERSION, changes, release_tag

sys.path.pop(0)


class Beta(unittest.TestCase):
    def test_delay_during_rising_volume(self):
        import numpy as np

        if __package__:
            from .graph import lag
        else:
            from graph import lag

        samples = np.arange(96000)
        tone = 0.12 * np.sin(2 * np.pi * samples / 241)
        noise = np.random.default_rng(1).normal(0, 0.002, len(samples))
        direct = (tone + noise) * (0.05 + samples / len(samples))
        for delay in (0, 1344, 2528, 6000):
            with self.subTest(delay=delay):
                delayed = np.pad(direct, (delay, 0))[: len(direct)]
                data = np.column_stack((direct, delayed)).astype("f")
                result = lag(data)
                self.assertEqual(result["samples"], [delay] * 6)
                self.assertEqual(result["spread_samples"], 0)
                self.assertEqual(result["lag_ms"], round(delay / 48, 3))
        with self.assertRaisesRegex(ValueError, "Too few"):
            lag(np.zeros_like(data))

    def test_delay_during_gate_closure(self):
        import numpy as np

        if __package__:
            from .graph import lag
        else:
            from graph import lag

        rng = np.random.default_rng(6)
        direct = rng.normal(0, .04, 144000)
        delayed = np.pad(direct, (3168, 0))[:len(direct)]
        # A fading syllable leaves a tiny tail with no useful timing data.
        delayed[77496:] = rng.normal(0, 1.e-9, len(delayed) - 77496)
        result = lag(np.column_stack((direct, delayed)).astype("f"))
        self.assertEqual(result["samples"], [3168] * 5)

        # A real one-quantum shift after the gap must still be detected.
        delayed[96000:] = direct[96000 - 4192:-4192]
        result = lag(np.column_stack((direct, delayed)).astype("f"))
        self.assertEqual(result["samples"], [3168] * 5 + [4192] * 3)
        self.assertEqual(result["spread_samples"], 1024)

    def test_versions(self):
        self.assertEqual("beta-1.3.0-1", release_tag("1.3.0beta1"))
        self.assertEqual("beta-1.3.0-2", release_tag("1.3.0beta2"))
        self.assertEqual("beta-1.3.0-3", release_tag("1.3.0beta3"))
        self.assertEqual("beta-1.3.0-4", release_tag("1.3.0beta4"))
        self.assertEqual("beta-1.3.0-5", release_tag("1.3.0beta5"))
        self.assertEqual("beta-1.3.0-6", release_tag("1.3.0beta6"))
        self.assertEqual("beta-1.3.0-7", release_tag("1.3.0beta7"))
        self.assertEqual("beta-1.3.0-8", release_tag("1.3.0beta8"))
        self.assertEqual("beta-1.3.0-9", release_tag("1.3.0beta9"))
        self.assertEqual("beta-1.3.0-10", release_tag("1.3.0beta10"))
        self.assertEqual("beta-1.3.0-11", release_tag("1.3.0beta11"))
        self.assertEqual("beta-1.3.0-12", release_tag("1.3.0beta12"))
        self.assertEqual("beta-1.3.0-13", release_tag("1.3.0beta13"))
        self.assertEqual("beta-1.3.0-14", release_tag("1.3.0beta14"))
        self.assertEqual("beta-1.3.0-15", release_tag("1.3.0beta15"))
        self.assertEqual("beta-1.3.0-1-r2", release_tag("1.3.0beta1", 2))
        self.assertEqual("release-1.3.0", release_tag("1.3.0"))
        self.assertEqual("beta-1.3.0-16", release_tag("1.3.0beta16"))
        self.assertEqual("release-1.2.4", release_tag("1.2.4"))
        self.assertEqual("release-1.2.4-r2", release_tag("1.2.4", 2))
        spec = (SOURCE / "packaging/rpm/vocum.spec").read_text()
        self.assertEqual(re.search(r"^Version:\s+(\S+)", spec, re.MULTILINE)[1], VERSION.replace("beta", "~beta"))
        info = ET.parse(SOURCE / "packaging/flatpak/com.iruixos.Vocum.metainfo.xml")
        release = info.find("./releases/release")
        self.assertEqual(release.attrib["version"], VERSION.replace("beta", "~beta"))
        self.assertEqual(release.attrib["type"], "development" if "beta" in VERSION else "stable")
        name = "Vocum Beta" if "beta" in VERSION else "Vocum"
        self.assertEqual(info.findtext("name"), name)
        self.assertIn(f"Name={name}", (SOURCE / "resources/vocum.desktop").read_text().splitlines())
        self.assertTrue(changes().strip())
        self.assertNotIn(b"## Testing", changes())

    @staticmethod
    def source_files(root):
        return subprocess.check_output(
            ["bash", "packaging/source.sh", "--list"], text=True, cwd=root
        ).splitlines()

    def test_source_inventory(self):
        files = self.source_files(SOURCE)
        self.assertEqual(len(files), len(set(files)))
        retired = {
            "engine/kernel.hpp", "engine/mask.cu", "engine/network.hpp", "engine/weights.hpp",
            "engine/training/frontend.cpp", "engine/training/reference.cpp",
            "engine/training/embed-kernel.sh",
        }
        self.assertFalse(retired.intersection(files))
        for path in (
            "ui/identity.hpp",
            "audio/mic_check.hpp",
            "audio/timing.hpp",
            "tests/profiles.py",
            "tests/speech_calls.py",
            "resources/preview-mic-check.png",
            "engine/temporal.f32",
            "engine/cadence.cpp",
            "engine/cadence_model.cpp",
            "engine/CADENCE.md",
            "engine/quality48.safetensors",
            "engine/cadence.sha256",
            "resources/Accordance-COPYING",
            "resources/GigaEdge-COPYING",
            "engine/temporal.cu",
            "engine/temporal_ptx.hpp",
            "engine/training/temporal/fit.py",
            "engine/training/temporal/activity.py",
            "engine/training/activity_inputs.cpp",
            "engine/training/call_reference.cpp",
            "engine/activity_weights.hpp",
            "engine/echo_weights.hpp",
            "engine/echo_evidence.cpp",
            "engine/training/echo_inputs.cpp",
            "engine/training/temporal/echo_guard.py",
            "engine/VOICE.md",
            "resources/preview-voice.png",
            "resources/preview-gpu.png",
            "resources/preview-compatibility.png",
            "resources/cachyos.svg",
            "resources/preview-aero.png",
            "resources/preview-aero-dock.png",
            "resources/preview-aero-settings.png",
            "ui/aero.cpp",
            "ui/aero.hpp",
            "ui/wayland_blur.cpp",
            "ui/wayland_blur.hpp",
            "ui/wayland_icons.cpp",
            "ui/wayland_icons.hpp",
            "resources/Wayland-icons-COPYING",
            "ui/ext-background-effect-v1.xml",
            "engine/voice.cpp",
            "engine/sample.hpp",
            "service/voice_options.hpp",
            "engine/training/speaker/study.py",
            "resources/KAD-COPYING",
            "resources/AXI-COPYING",
            "resources/skyline.png",
            "ui/instruments.cpp",
            "ui/instruments.hpp",
            "ui/panel.cpp",
            "ui/preferences.cpp",
            "tests/graph.py",
            "tests/models.cpp",
            "tests/cadence.py",
            "engine/training/cadence_reference.cpp",
            "tests/discovery.py",
            "tests/session_recovery.py",
            "tests/test_portable.py",
            "packaging/appimage/portable_release.py",
            "packaging/appimage/component_sources.py",
            "packaging/appimage/source-files.tsv",
            "tests/panel.cpp",
            "resources/preview-orbit.png",
            "resources/preview-spectrum.png",
            "resources/preview-spectrum-dock.png",
            "packaging/flatpak/bundle.py",
            "resources/preview-dock.png",
            "resources/preview-appearance.png",
            "resources/preview-themes.png",
            "resources/preview-updates.png",
            "resources/preview-about.png",
            "resources/preview-attributions.png",
            "resources/preview-highlights.png",
            f"resources/readme-header-{VERSION}.png",
            f"RELEASE_NOTES_{VERSION}.md",
        ):
            self.assertIn(path, files)
        self.assertEqual([p for p in files if p.endswith(".pem")], ["packaging/updater/public.pem"])
        self.assertNotIn("ui/brandheader.cpp", files)
        for old in ("studio-1978", "sakura", "deep-space", "obsidian"):
            self.assertNotIn(f"resources/vocum-ribbon-{old}.png", files)
        manifest = ET.parse(SOURCE / "resources/vocum.qrc")
        for item in manifest.findall("./qresource/file"):
            self.assertIn("resources/" + item.text, files)
        variants = {item.text for item in manifest.findall("./qresource/file")}
        ribbons = {hashlib.sha256((SOURCE / "resources/vocum-ribbon.png").read_bytes()).digest()}
        for theme in ("celestial", "singularity", "reference", "mastering"):
            filename = f"vocum-ribbon-{theme}.png"
            self.assertIn(filename, variants)
            png = (SOURCE / "resources" / filename).read_bytes()
            self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
            self.assertEqual(png[25], 6, "Logo requires RGBA transparency")
            ribbons.add(hashlib.sha256(png).digest())
        self.assertEqual(len(ribbons), 5)
        self.assertFalse(
            any(p.endswith((".wav", ".npy", ".npz", ".pt", ".flac", ".AppImage")) for p in files)
        )

    def test_only_matching_release_note_is_packaged(self):
        current = f"RELEASE_NOTES_{VERSION}.md"
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for name in self.source_files(SOURCE):
                (root / name).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(SOURCE / name, root / name)
            (root / "RELEASE_NOTES_0.0.1.md").write_text("Old release")
            notes = [p for p in self.source_files(root) if p.startswith("RELEASE_NOTES_")]
            self.assertEqual(notes, [current])
            subprocess.run(
                ["make", "-s", "install-docs", "PREFIX=/usr", f"DESTDIR={root / 'out'}"],
                cwd=root,
                check=True,
            )
            docs = root / "out/usr/share/doc/vocum"
            self.assertEqual(list(docs.glob("RELEASE_NOTES_*.md")), [docs / current])
            self.assertEqual((docs / current).read_bytes(), (SOURCE / current).read_bytes())
            for name in ("CADENCE.md", "TEMPORAL.md", "VOICE.md", "MODEL.md"):
                self.assertEqual((docs / "engine" / name).read_bytes(), (SOURCE / "engine" / name).read_bytes())
            for credit in ("Accordance-COPYING", "GigaEdge-COPYING"):
                notice = root / "out/usr/share/licenses/vocum" / credit
                self.assertEqual(notice.read_bytes(), (SOURCE / "resources" / credit).read_bytes())
            banner = f"resources/readme-header-{VERSION}.png"
            self.assertEqual((docs / banner).read_bytes(), (SOURCE / banner).read_bytes())
            for preview in (SOURCE / "resources").glob("preview-*.png"):
                self.assertEqual((docs / "resources" / preview.name).read_bytes(), preview.read_bytes())
            for name in ("README.md", current):
                self.assertIn(banner, (docs / name).read_text())
            self.assertNotIn(banner.encode(), changes())

    def test_model(self):
        data = (SOURCE / "engine/temporal.f32").read_bytes()
        expected = (SOURCE / "engine/temporal.sha256").read_text().split()
        self.assertEqual(expected, [hashlib.sha256(data).hexdigest(), "engine/temporal.f32"])
        self.assertEqual(len(data), 2094112 * 4)
        self.assertTrue(
            all((word & 0x7F800000) != 0x7F800000 for (word,) in struct.iter_unpack("<I", data))
        )

    def test_quality48_layout(self):
        import numpy as np
        name = "engine/quality48.safetensors"
        data = (SOURCE / name).read_bytes()
        digest = "ea1d31203b9a957b51f6e2bf203edfb6a78393dafa638bd344131d4771f65a15"
        self.assertEqual(hashlib.sha256(data).hexdigest(), digest)
        self.assertEqual((SOURCE / "engine/cadence.sha256").read_text().split(), [digest, name])
        start = 8 + int.from_bytes(data[:8], "little")
        self.assertEqual(start, 7536)
        header = json.loads(data[8:start])
        self.assertIn("MIT", header.pop("__metadata__")["license"])
        self.assertEqual(len(header), 79)
        self.assertEqual(list(header), sorted(header))
        offset = 0
        for key, entry in header.items():
            self.assertEqual(entry["dtype"], "F32")
            end = offset + 4 * int(np.prod(entry["shape"]))
            self.assertEqual(entry["data_offsets"], [offset, end], key)
            offset = end
        self.assertEqual(offset, 2249684 * 4)
        self.assertEqual(len(data), start + offset)
        self.assertTrue(np.isfinite(np.frombuffer(data, "<f4", offset=start)).all())

    def test_reject_unverified_library_bundle(self):
        sys.path[:0] = [str(SOURCE / "packaging"), str(SOURCE / "packaging/appimage")]
        try:
            from v3 import stage
        finally:
            del sys.path[:2]
        with tempfile.TemporaryDirectory() as temp:
            work = Path(temp)
            with self.assertRaisesRegex(SystemExit, "Expected Vocum-1.2.4"):
                stage(SOURCE / "PKGBUILD", work, work / "app")
            self.assertFalse((work / "v3").exists())

    def test_speaker_split(self):
        folder = SOURCE / "engine/training/temporal"

        def ids(key):
            return [
                int(line.split()[1][1:4])
                for line in (folder / (key + ".sha256")).read_text().splitlines()
            ]

        test = ids("holdout")
        dev = ids("development")
        self.assertEqual(len(test), 64)
        self.assertEqual(set(test), set(range(225, 233)))
        self.assertFalse(set(dev).intersection(test))
        self.assertEqual(sum(i > 240 for i in dev), 3793)
        self.assertEqual(sum(232 < i <= 240 for i in dev), 272)


if __name__ == "__main__":
    unittest.main()
