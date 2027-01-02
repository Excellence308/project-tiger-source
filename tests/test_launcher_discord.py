# SPDX-License-Identifier: GPL-2.0-or-later
"""Discord rich presence on Linux and macOS (the Windows launcher's D1_LAUNCHER_DISCORD / D1_DISCORD / D1_DISCORD_STATE), offline.

The two shell functions are extracted from the real scripts and run with a fake activities.tsv; nothing starts an emulator.
"""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_macos_tools import _func, find_bash

ROOT = Path(__file__).resolve().parents[1]
SCRIPTS = {"linux": ROOT / "linux" / "d1-linux.sh", "macos": ROOT / "macos" / "d1-mac.sh"}
LAUNCHER = (ROOT / "linux" / "d1-launcher.py").read_text(encoding="utf-8")
BASH = find_bash()
TSV = "# comment\nindex\tkind\tname\tidentifier\tunlock\tlab\n164\tstory\tA Guardian Rises\tact\t-\tx\n166\tstory\tRestoration\tact\t-\tx\r\n"


def knobs(script, env, session="orbit", activity="", tsv=TSV):
    """(D1_DISCORD, D1_DISCORD_STATE) after export_discord_knobs, for a caller whose $session / $activity are these."""
    text = SCRIPTS[script].read_text(encoding="utf-8")
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp)
        (src / "tools" / "launcher").mkdir(parents=True)
        (src / "tools" / "launcher" / "activities.tsv").write_text(tsv, encoding="utf-8", newline="")
        code = (f'set -u\nD1_SRC="{src.as_posix()}"\nsession="{session}"\nactivity="{activity}"\n' + _func(text, "discord_state") + "\n}\n"
                + _func(text, "export_discord_knobs") + "\n}\n"
                + 'export_discord_knobs\nprintf "%s|%s" "${D1_DISCORD-unset}" "${D1_DISCORD_STATE-unset}"\n')
        r = subprocess.run([BASH, "-c", code], capture_output=True, text=True, timeout=30, env={"PATH": "/usr/bin:/bin", **env})
        assert r.returncode == 0, r.stderr
        on, state = r.stdout.split("|", 1)
        return on, state


@unittest.skipUnless(BASH, "needs bash")
class Knobs(unittest.TestCase):
    def test_on_by_default_with_the_state_named_after_the_session(self):
        for script in SCRIPTS:
            for session, state in (("orbit", "In orbit"), ("together", "In orbit"), ("tower", "The Tower"),
                                   ("mission1", "A Guardian Rises")):
                self.assertEqual(knobs(script, {}, session), ("1", state), (script, session))

    def test_a_picked_activity_is_named_from_activities_tsv_and_a_bad_one_falls_back(self):
        for script in SCRIPTS:
            self.assertEqual(knobs(script, {}, "mission1", "166"), ("1", "Restoration"), script)      # a CRLF row too
            self.assertEqual(knobs(script, {}, "mission1", "999"), ("1", "A Guardian Rises"), script)
            self.assertEqual(knobs(script, {}, "mission1", "x; rm -rf"), ("1", "A Guardian Rises"), script)
            self.assertEqual(knobs(script, {}, "mission1", "166", tsv=""), ("1", "A Guardian Rises"), script)

    def test_the_settings_switch_turns_it_off_and_the_testers_own_values_win(self):
        for script in SCRIPTS:
            self.assertEqual(knobs(script, {"D1_LAUNCHER_DISCORD": "0"})[0], "0", script)
            self.assertEqual(knobs(script, {"D1_LAUNCHER_DISCORD": "0", "D1_DISCORD": "1"})[0], "0", script)   # the switch is the setting
            self.assertEqual(knobs(script, {"D1_DISCORD": "0"})[0], "0", script)                             # an older D1_DISCORD=0 still counts
            self.assertEqual(knobs(script, {"D1_DISCORD_STATE": "Testing"})[1], "Testing", script)
            self.assertEqual(knobs(script, {"D1_LAUNCHER_DISCORD": ""})[0], "1", script)

    def test_a_session_without_a_state_line_sets_none(self):
        for script in SCRIPTS:
            self.assertEqual(knobs(script, {}, "some-profile"), ("1", "unset"), script)


class Wiring(unittest.TestCase):
    def test_every_start_of_the_game_gets_the_knobs(self):
        # apply_emu_env ends with them, and each place that starts the game calls it before it writes down the game's knobs
        for script, starts in (("linux", ("start_emulator",)), ("macos", ("start_emulator_hosted", "cmd_run"))):
            text = SCRIPTS[script].read_text(encoding="utf-8")
            self.assertTrue(_func(text, "apply_emu_env").rstrip().endswith("export_discord_knobs"), script)
            self.assertEqual(text.count("--show-fps -p"), len(starts), f"{script}: a new place starts the game")
            for name in starts:
                sub = _func(text, name)
                sub = sub[sub.index('( cd "$D1_EMU"'):]
                self.assertLess(sub.index("apply_emu_env"), sub.index("emulator-environment.txt"), (script, name))

    @unittest.skipUnless(BASH, "needs bash")
    def test_this_pc_on_macos_names_the_session_although_the_relay_loop_reuses_the_arguments(self):
        text = SCRIPTS["macos"].read_text(encoding="utf-8")
        run = _func(text, "cmd_run")
        keep = next(line for line in run.splitlines() if line.strip().startswith("local want="))
        self.assertLess(run.index(keep), run.index("set -- $r"))
        for args, state in (("", "In orbit"), ("orbit", "In orbit"), ("mission1", "A Guardian Rises")):
            code = (_func(text, "discord_state") + "\n}\n" + _func(text, "export_discord_knobs") + "\n}\n"
                    + f'cmd_run() {{\n{keep}\nset -- 443 8443\nexport_discord_knobs\n}}\ncmd_run {args}\nprintf "%s|%s" "$D1_DISCORD" "$D1_DISCORD_STATE"\n')
            r = subprocess.run([BASH, "-c", code], capture_output=True, text=True, timeout=30, env={"PATH": "/usr/bin:/bin"})
            self.assertEqual(r.stdout, f"1|{state}", (args, r.stderr))


class HostedStatus(unittest.TestCase):
    """On hosted servers the relay client writes D1_DISCORD_STATUS_FILE, the file the game reads."""

    def test_linux_and_macos_give_the_relay_the_emulators_own_file(self):
        for script, path in SCRIPTS.items():
            text = path.read_text(encoding="utf-8")
            lines = text.splitlines()
            start = next(i for i, line in enumerate(lines) if '"$bin/d1-relay" ' in line and "_d1_relay_args[@]" in line)
            self.assertIn('D1_DISCORD_STATUS_FILE="$statusfile" D1_DIRECT="$direct" "$bin/d1-relay"', lines[start], script)
            before = "\n".join(lines[start - 8:start])
            self.assertIn("s/^D1_DISCORD_STATUS_FILE=//p", before, script)
            self.assertIn('"$out/profile/emulator.env"', before, script)
            self.assertNotIn('D1_LAUNCHER_DISCORD', before, script)  # switched off, the Crucible bots still need the file
            self.assertIn('local direct=1; [[ "${D1_LAUNCHER_DIRECT:-}" != 0 ]] || direct=0', before, script)

    def test_windows_hands_it_down_in_the_environment(self):
        # the emulator's knobs are in the environment before the boot starts, and the boot's relay inherits them
        game = (ROOT / "tools" / "ps4_setup" / "d1-full-game.ps1").read_text(encoding="utf-8")
        self.assertLess(game.index("The emulator inherits this process's environment"), game.index("$bootProc = Start-Process"))
        boot = (ROOT / "tools" / "ps4_setup" / "Start-D1ContainedBoot.ps1").read_text(encoding="utf-8")
        relay = boot[boot.index("function Start-D1Relay("):boot.index("$p.Id | Set-Content")]
        for word in ("D1_DISCORD", "UseNewEnvironment", "-Environment "):
            self.assertNotIn(word, relay)
        session = (ROOT / "tools" / "launcher" / "Start-D1Session.ps1").read_text(encoding="utf-8")
        self.assertIn("$env_['D1_DISCORD_STATUS_FILE'] = $statusFilePath", session)
        # no emulator has this one: as a knob the profile dropped it, and no Windows player was ever connected directly (until 0.1.49)
        self.assertIn("$env:D1_DIRECT = if ($own['D1_LAUNCHER_DIRECT'] -eq '0') { '0' } else { '1' }", session)
        self.assertNotIn("$knobs['D1_DIRECT']", session)


class Setting(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        ns = {}
        exec(LAUNCHER[LAUNCHER.index("def discord_on(env):"):LAUNCHER.index("def data_dir(")], ns)
        cls.on, cls.lines = staticmethod(ns["discord_on"]), staticmethod(ns["discord_lines"])

    def test_the_switch_shows_what_the_start_scripts_do(self):
        for env in ({}, {"D1_LAUNCHER_DISCORD": "0"}, {"D1_LAUNCHER_DISCORD": ""}, {"D1_DISCORD": "0"}, {"D1_DISCORD": "1"}, {"D1_DISCORD": ""},
                    {"D1_LAUNCHER_DISCORD": "0", "D1_DISCORD": "1"}, {"D1_LAUNCHER_DISCORD": "1", "D1_DISCORD": "0"}):
            if BASH:
                for script in SCRIPTS:
                    self.assertEqual("1" if self.on(env) else "0", knobs(script, env)[0], (script, env))

    def test_a_saved_d1_discord_0_can_be_turned_on_again(self):
        old = {"D1_DISCORD": "0"}
        self.assertFalse(self.on(old))
        saved = {k: v for k, v in {**old, **self.lines(True, old)}.items() if v}          # write_env removes the empty ones
        self.assertEqual(saved, {})
        self.assertTrue(self.on(saved))
        self.assertFalse(self.on({**old, **self.lines(False, old)}))
        self.assertEqual(self.lines(True, {"D1_DISCORD": "1"}), {"D1_LAUNCHER_DISCORD": ""})      # any other value of the tester's own stays

    def test_the_settings_window_uses_them(self):
        self.assertIn('self.f["D1_LAUNCHER_DISCORD"] = Switch()', LAUNCHER)
        self.assertIn('self.f["D1_LAUNCHER_DISCORD"].setChecked(discord_on(env))', LAUNCHER)
        self.assertIn('upd.update(discord_lines(self.f["D1_LAUNCHER_DISCORD"].isChecked(), old))', LAUNCHER)


if __name__ == "__main__":
    unittest.main()
