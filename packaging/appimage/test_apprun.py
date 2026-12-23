"""Exercise AppRun without a display, installed Qt, GPU or audio session."""
from pathlib import Path
import subprocess
import tempfile
import unittest

LAUNCHER = Path(__file__).with_name("AppRun").resolve()
OLD_QT = "libQt6Core.so.6: version `Qt_6.12' not found (required by vocum)"


class AppRunTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="Vocum test ")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.bin = self.root / "usr/bin"
        self.bin.mkdir(parents=True)
        self.write_tool("vocum", """
if [ "$1" = --version ]; then
    if [ -n "$ERROR" ]; then echo "$ERROR" >&2; exit 42; fi
    echo 'Vocum test'
else
    printf '%s\\n' "$@" "$QT_PLUGIN_PATH" "$QT_QPA_PLATFORM_PLUGIN_PATH" "$VOCUM_APPIMAGE_EXTRACTED"
fi
""")
        self.env = dict(APPDIR=str(self.root), PATH=str(self.bin), WAYLAND_DISPLAY="test",
                        QT_PLUGIN_PATH="plugins", QT_QPA_PLATFORM_PLUGIN_PATH="platforms",
                        ERROR=OLD_QT)

    def write_tool(self, name, script):
        path = self.bin / name
        path.write_text("#!/bin/sh\n" + script)
        path.chmod(0o755)

    def launch(self, *args, status=42, **overrides):
        result = subprocess.run(["/bin/sh", LAUNCHER, *args], capture_output=True, text=True,
                                env={**self.env, **overrides}, timeout=5)
        self.assertEqual(result.returncode, status, result)
        return result

    def test_desktop_warns_and_preserves_loader_error(self):
        self.write_tool("kdialog", 'echo "Dialog: $*"')
        result = self.launch()
        self.assertIn("Dialog:", result.stdout)
        self.assertIn("Qt 6.12", result.stdout)
        self.assertIn("https://vocum.app/downloads/#bundled", result.stdout)
        self.assertIn(OLD_QT, result.stderr)

    def test_fallback_and_unattended_login(self):
        self.write_tool("kdialog", "exit 1")
        self.write_tool("zenity", 'echo "Zenity"')
        self.write_tool("notify-send", 'echo "Notification"')
        self.assertEqual(self.launch().stdout, "Zenity\n")
        for arg in ("--login", "--login-filter"):
            self.assertEqual(self.launch(arg).stdout, "Notification\n")
        (self.bin / "zenity").unlink()
        self.assertEqual(self.launch().stdout, "Notification\n")
        self.assertEqual(self.launch(WAYLAND_DISPLAY="").stdout, "")

    def test_terminal_never_opens_dialog(self):
        self.write_tool("kdialog", 'echo "Unexpected dialog"')
        for arg in ("--version", "--check", "--check-classic", "--list-inputs", "--help"):
            result = self.launch(arg)
            self.assertEqual(result.stdout, "")
            self.assertIn("Qt 6.12", result.stderr)
            self.assertIn(OLD_QT, result.stderr)

    def test_follows_the_version_requested_by_the_loader(self):
        error = OLD_QT.replace("Qt_6.12", "Qt_6.13")
        self.assertIn("Qt 6.13", self.launch(ERROR=error).stderr)

    def test_old_glibc_does_not_recommend_an_incompatible_appimage(self):
        error = "libc.so.6: version `GLIBC_2.38' not found (required by vocum)"
        result = self.launch(ERROR=error)
        self.assertIn("#flatpak", result.stderr)
        self.assertNotIn("#bundled", result.stderr)

    def test_missing_library_is_distinct_from_old_qt(self):
        for lib in ("libQt6Widgets.so.6", "libKF6WindowSystem.so.6"):
            error = lib + ": cannot open shared object file: No such file or directory"
            result = self.launch(ERROR=error)
            self.assertIn(error, result.stderr)
            self.assertNotIn("too old", result.stderr)
            self.assertEqual("required Qt 6 libraries" in result.stderr, lib.startswith("libQt6"))

    def test_system_passes_arguments_and_extraction_flag(self):
        self.assertEqual(self.launch("--version", status=0, ERROR="").stdout, "Vocum test\n")
        result = self.launch("--check", "two words", status=0, ERROR="", APPIMAGE_EXTRACT_AND_RUN="1")
        self.assertEqual(result.stdout.splitlines(), ["--check", "two words", "plugins", "platforms", "1"])

    def test_bundled_skips_host_probe_and_isolates_plugins(self):
        (self.bin / "qt.conf").touch()
        result = self.launch("--help", status=0)
        self.assertEqual(result.stdout.splitlines(), ["--help", "", "", ""])

    def test_identity_needs_no_qt_and_cli_never_starts_supervisor(self):
        self.write_tool("cat", 'exec /usr/bin/cat "$@"')
        updates = self.root / "usr/updates"
        updates.mkdir()
        (updates / "build.json").write_text('{"app":"Vocum"}')
        (updates / "supervisor.py").write_text("raise SystemExit(77)")
        self.env["APPIMAGE"] = str(self.root / "demo.AppImage")
        self.assertEqual(self.launch("--update-info", status=0).stdout, '{"app":"Vocum"}\n')
        for arg in ("--version", "--check", "--check-classic", "--list-inputs", "--help"):
            self.launch(arg, status=0, ERROR="")

    def test_gui_and_login_use_supervisor(self):
        updates = self.root / "usr/updates"
        updates.mkdir()
        (updates / "supervisor.py").write_text(
            "import os, sys\nassert 'VOCUM_UPDATE_FD' not in os.environ\nprint(['supervised', *sys.argv[1:]])")
        for args in ([], ["--login"], ["--login-filter"]):
            result = self.launch(*args, status=0, ERROR="", APPIMAGE="/test", VOCUM_UPDATE_FD="4,5")
            self.assertEqual(result.stdout.strip(), repr(["supervised", *args]))


if __name__ == "__main__":
    unittest.main()
