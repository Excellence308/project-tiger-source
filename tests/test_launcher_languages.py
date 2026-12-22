# SPDX-License-Identifier: GPL-2.0-or-later
"""The game languages a copy has data for (linux/d1_ui_bridge.py package_languages), read from package headers (offline, synthetic files)."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "linux"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import d1_ui_bridge as B  # noqa: E402
from test_launcher_live_updates import load  # noqa: E402


def pkg(folder: Path, name: str, locale: int, size: int = 0x140):
    head = bytearray(size)
    head[0x22:0x24] = locale.to_bytes(2, "little")
    (folder / name).write_bytes(bytes(head))


class PackageLanguages(unittest.TestCase):
    def test_the_locale_of_each_package_maps_to_the_launchers_language_ids(self):
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            for n, loc in enumerate((0, 1, 2, 3, 4, 5, 6, 7)):
                pkg(d, f"p{n}.pkg", loc)
            self.assertEqual(B.package_languages([d]), [0, 1, 2, 3, 4, 5, 17])      # the launcher bridge order: the ids ascending
            self.assertEqual(sorted(B.PACKAGE_LOCALES.values()), sorted(B.LANGUAGES))

    def test_only_the_languages_present_and_the_update_folder_counts_too(self):
        with tempfile.TemporaryDirectory() as tmp:
            base, upd = Path(tmp) / "g", Path(tmp) / "u"
            base.mkdir(); upd.mkdir()
            pkg(base, "a.pkg", 0); pkg(base, "a_en.pkg", 1); pkg(base, "a_de.pkg", 4)
            pkg(upd, "b_pt.PKG", 7)
            self.assertEqual(B.package_languages([base, upd]), [1, 4, 17])
            self.assertEqual(B.package_languages([base]), [1, 4])

    def test_unknown_when_the_base_was_not_fully_read(self):
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            self.assertIsNone(B.package_languages([d / "missing"]))
            self.assertIsNone(B.package_languages([d]))                               # no package at all
            (d / "short.pkg").write_bytes(b"\x00" * 10)                               # too short for a header: skipped
            (d / "note.txt").write_text("x")
            self.assertIsNone(B.package_languages([d]))
            pkg(d, "neutral.pkg", 0)
            self.assertEqual(B.package_languages([d]), [])                            # read, but none is a language package
            pkg(d, "odd.pkg", 99)                                                      # a locale the game never shipped is ignored
            self.assertEqual(B.package_languages([d]), [])

    def test_a_base_that_cannot_be_read_gives_no_list_even_when_the_update_can(self):
        with tempfile.TemporaryDirectory() as tmp:
            base, upd = Path(tmp) / "g", Path(tmp) / "u"
            upd.mkdir()
            pkg(upd, "b_pt.pkg", 7)
            self.assertIsNone(B.package_languages([base, upd]))                       # base folder missing
            base.mkdir()
            self.assertIsNone(B.package_languages([base, upd]))                       # base folder empty
            pkg(base, "a_en.pkg", 1)
            self.assertEqual(B.package_languages([base, upd]), [1, 17])
            blocked = base / "z_fr.pkg"
            pkg(base, "z_fr.pkg", 2)
            real_open = open

            def deny(path, *a, **k):
                if Path(path) == blocked:
                    raise PermissionError(13, "denied")
                return real_open(path, *a, **k)
            with mock.patch("builtins.open", deny):
                self.assertIsNone(B.package_languages([base, upd]))                   # one base package unreadable: the list may be short
            pkg(upd, "u_de.pkg", 4)
            denied_update = upd / "u_de.pkg"

            def deny_update(path, *a, **k):
                if Path(path) == denied_update:
                    raise PermissionError(13, "denied")
                return real_open(path, *a, **k)
            with mock.patch("builtins.open", deny_update):
                self.assertEqual(B.package_languages([base, upd]), [1, 2, 17])        # an unreadable update file only adds nothing

    def test_a_folder_that_lists_but_cannot_be_searched_is_an_unreadable_folder_not_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            base, upd = Path(tmp) / "g", Path(tmp) / "u"
            base.mkdir(); upd.mkdir()
            pkg(base, "a_en.pkg", 1); pkg(upd, "b_pt.pkg", 7)
            real = Path.is_file

            def broken(self):                                   # Python before 3.14: is_file raises on EACCES and on a disk error
                if self.parent == upd:
                    raise PermissionError(13, "denied")
                return real(self)
            with mock.patch.object(Path, "is_file", broken):
                self.assertEqual(B.package_languages([base, upd]), [1])               # the update's file adds nothing
            def broken_base(self):
                if self.parent == base:
                    raise OSError(5, "input/output error")
                return real(self)
            with mock.patch.object(Path, "is_file", broken_base):
                self.assertIsNone(B.package_languages([base, upd]))                   # the base cannot be read: no list

    def test_only_two_bytes_of_each_file_matter_and_a_directory_named_pkg_is_skipped(self):
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            (d / "dir.pkg").mkdir()
            pkg(d, "big.pkg", 2, size=0x2000)
            self.assertEqual(B.package_languages([d]), [2])


class LauncherWiring(unittest.TestCase):
    def test_the_folders_and_the_key_follow_the_game_and_the_default_update_folder(self):
        L = load()
        with tempfile.TemporaryDirectory() as tmp:
            game, upd = Path(tmp) / "CUSA00219-app", Path(tmp) / "CUSA00219-app-UPDATE"
            self.assertEqual(L.game_package_dirs({}), (None, None))
            dirs, key = L.game_package_dirs({"D1_GAME": str(game)})
            self.assertEqual(dirs, [game / "packages", upd / "packages"])
            (game / "packages").mkdir(parents=True)
            self.assertNotEqual(L.game_package_dirs({"D1_GAME": str(game)})[1], key)  # a folder appearing changes the key
            dirs2, _k = L.game_package_dirs({"D1_GAME": str(game), "D1_UPDATE": str(Path(tmp) / "other")})
            self.assertEqual(dirs2[1], Path(tmp) / "other" / "packages")

    def test_a_patch_folder_is_the_update_when_there_is_no_update_folder(self):
        L = load()
        with tempfile.TemporaryDirectory() as tmp:
            game, upd, patch = (Path(tmp) / n for n in ("g", "g-UPDATE", "g-patch"))
            (game / "packages").mkdir(parents=True)
            (patch / "packages").mkdir(parents=True)
            pkg(game / "packages", "a_en.pkg", 1)
            pkg(patch / "packages", "b_de.pkg", 4)
            dirs, key = L.game_package_dirs({"D1_GAME": str(game) + "/"})
            self.assertEqual(dirs[1], patch / "packages")
            self.assertEqual(B.package_languages(dirs), [1, 4])
            (upd / "packages").mkdir(parents=True)
            dirs2, key2 = L.game_package_dirs({"D1_GAME": str(game)})
            self.assertEqual(dirs2[1], upd / "packages")                              # both: -UPDATE, as the emulator probes it first
            self.assertNotEqual(key2, key)

    def test_the_scan_runs_off_the_window_thread_and_the_page_gets_the_list_when_it_is_ready(self):
        L = load()
        with tempfile.TemporaryDirectory() as tmp:
            game = Path(tmp) / "g"
            (game / "packages").mkdir(parents=True)
            pkg(game / "packages", "a_fr.pkg", 2)
            env = {"D1_GAME": str(game)}
            L._languages_cache[:] = [None, None]
            launcher = mock.MagicMock()
            launcher.languages_scanning = False
            launched = []
            launcher.ui_call.side_effect = lambda fn, args, then: launched.append((fn, args, then))
            ui_languages = L.Launcher.ui_languages
            self.assertIsNone(ui_languages(launcher, env))                              # not scanned yet: all seven are offered
            self.assertEqual(len(launched), 1)
            self.assertIs(launched[0][0], L.scan_game_languages)
            self.assertIsNone(ui_languages(launcher, env))                              # one scan at a time
            self.assertEqual(len(launched), 1)
            fn, args, then = launched[0]
            then(fn(*args))                                                             # the worker finished
            launcher.ui_push.assert_called_once()
            self.assertFalse(launcher.languages_scanning)
            self.assertEqual(ui_languages(launcher, env), [2])                          # now from the cache, no new scan
            self.assertEqual(len(launched), 1)
            self.assertIsNone(ui_languages(launcher, {}))                               # no game folder: unknown, no scan
            self.assertEqual(len(launched), 1)


class FailedScan(unittest.TestCase):
    def test_a_scan_that_raises_is_remembered_as_no_list_and_never_started_again(self):
        L = load()
        with tempfile.TemporaryDirectory() as tmp:
            game = Path(tmp) / "g"
            (game / "packages").mkdir(parents=True)
            env = {"D1_GAME": str(game)}
            L._languages_cache[:] = [None, None]
            launcher = mock.MagicMock()
            launcher.languages_scanning = False
            launched = []
            # CallThread hands `then` None when the function raised; the function is not run here
            launcher.ui_call.side_effect = lambda fn, args, then: launched.append(then)
            self.assertIsNone(L.Launcher.ui_languages(launcher, env))
            self.assertEqual(len(launched), 1)
            launched[0](None)                                                          # the scan failed
            launcher.ui_push.assert_called_once()
            for _ in range(5):                                                         # every later push asks again: no new scan
                self.assertIsNone(L.Launcher.ui_languages(launcher, env))
            self.assertEqual(len(launched), 1)
            os.utime(game / "packages", ns=(0, 0))                                     # a changed folder is tried once more (its time set: two changes can share a clock tick)
            self.assertIsNone(L.Launcher.ui_languages(launcher, env))
            self.assertEqual(len(launched), 2)

    def test_closing_the_window_waits_for_the_workers_of_the_page(self):
        text = (Path(__file__).resolve().parents[1] / "linux" / "d1-launcher.py").read_text(encoding="utf-8")
        self.assertIn("self.stage_thread, *self.calls)", text)


class InfoMessage(unittest.TestCase):
    def test_languages_are_sent_only_when_known_and_in_the_usual_order(self):
        self.assertNotIn("languages", json.loads(B.info_message())["payload"])
        self.assertEqual(json.loads(B.info_message(languages=[17, 1, 2]))["payload"]["languages"], [1, 2, 17])
        self.assertEqual(json.loads(B.info_message(languages=[1, 99]))["payload"]["languages"], [1])


if __name__ == "__main__":
    unittest.main()
