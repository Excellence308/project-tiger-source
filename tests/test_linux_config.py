# SPDX-License-Identifier: GPL-2.0-or-later
"""First-run emulator configuration (config.json, users.json, set_npid, status) in linux/d1-linux.sh and macos/d1-mac.sh.

Offline: runs the real `config` and `status` subcommands and the extracted `update_users_json` + `set_npid` functions
against a temporary HOME / XDG_DATA_HOME. Nothing starts an emulator or a server.
"""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_macos_tools import _func, find_bash

REPO = Path(__file__).resolve().parents[1]
LINUX_SH = REPO / "linux" / "d1-linux.sh"
MAC_SH = REPO / "macos" / "d1-mac.sh"
BASH = find_bash()
WANT_USER_1000 = {
    "shadnet_enabled": True,
    "shadnet_npid": "D1Guardian",
    "shadnet_password": "d1-local",
}
EXPECTED_DEFAULT_KEYS = {
    "user_id",
    "user_color",
    "user_name",
    "player_index",
    "shadnet_npid",
    "shadnet_password",
    "shadnet_token",
    "shadnet_email",
    "shadnet_enabled",
    "np_country",
    "np_language",
    "np_age",
    "np_date_of_birth",
}


def make_env(tmp: Path) -> dict:
    shim = tmp / "shim"
    shim.mkdir(exist_ok=True)
    # Give bash a python3 pointing at this test interpreter (needed on Windows Git Bash runners).
    py3 = shim / "python3"
    if not py3.exists():
        py3.write_text(f'#!/bin/sh\nexec "{Path(sys.executable).as_posix()}" "$@"\n', encoding="utf-8", newline="\n")
        py3.chmod(0o755)
    env = {k: v for k, v in os.environ.items() if not k.startswith("D1_")}
    env.update(
        PATH=f"{shim.as_posix()}{os.pathsep}{os.environ['PATH']}",
        HOME=(tmp / "home").as_posix(),
        XDG_CONFIG_HOME=(tmp / "cfg").as_posix(),
        XDG_DATA_HOME=(tmp / "xdg_data").as_posix(),
        D1_SRC=REPO.as_posix(),
        D1_DATA=(tmp / "data").as_posix(),
    )
    return env


def run_set_npid(script: Path, emu_user: Path, env: dict, player_name: str | None = None):
    text = script.read_text(encoding="utf-8")
    snippet = "\n".join([
        "set -euo pipefail",
        "say() { printf '%s\\n' \"$*\"; }",
        f'EMU_USER="{emu_user.as_posix()}"',
        _func(text, "update_users_json"),
        "}",
        _func(text, "set_npid"),
        "}",
        "set_npid",
    ])
    run_env = dict(env)
    if player_name is None:
        run_env.pop("D1_PLAYER_NAME", None)
    else:
        run_env["D1_PLAYER_NAME"] = player_name
    return subprocess.run(
        [BASH, "-c", snippet],
        capture_output=True,
        text=True,
        env=run_env,
        stdin=subprocess.DEVNULL,
        timeout=60,
    )


@unittest.skipUnless(BASH, "no bash to run d1-linux.sh / d1-mac.sh")
class EmulatorConfigCreationTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.tmp = Path(self._tmp.name)
        self.env = make_env(self.tmp)
        self.linux_user = self.tmp / "xdg_data" / "shadPS4"
        self.mac_user = self.tmp / "home" / "Library" / "Application Support" / "shadPS4"

    def run_sh(self, script: Path, *args, **extra_env):
        env = dict(self.env)
        env.update(extra_env)
        return subprocess.run(
            [BASH, str(script), *args],
            capture_output=True,
            text=True,
            env=env,
            stdin=subprocess.DEVNULL,
            timeout=60,
        )

    def assert_default_users_schema(self, users_path: Path, expected_npid: str = "D1Guardian"):
        data = json.loads(users_path.read_text(encoding="utf-8"))
        self.assertEqual(set(data), {"Users"})
        self.assertEqual(set(data["Users"]), {"commit_hash", "user"})
        self.assertEqual(data["Users"]["commit_hash"], "")
        users = data["Users"]["user"]
        self.assertEqual([u["user_id"] for u in users], [1000, 1001, 1002, 1003])
        for i, u in enumerate(users):
            self.assertEqual(set(u), EXPECTED_DEFAULT_KEYS)
            self.assertEqual(u["user_color"], i + 1)
            self.assertEqual(u["player_index"], i + 1)
            self.assertEqual(u["user_name"], f"shadPS4-{i + 1}" if i else "shadPS4")
            self.assertEqual(u["np_country"], "us")
            self.assertEqual(u["np_language"], "en")
            self.assertEqual(u["np_age"], 30)
            self.assertEqual(u["np_date_of_birth"], "1994-01-01")
            self.assertEqual(u["shadnet_token"], "")
            self.assertEqual(u["shadnet_email"], "")
        u0 = users[0]
        self.assertIs(u0["shadnet_enabled"], True)
        self.assertEqual(u0["shadnet_npid"], expected_npid)
        self.assertEqual(u0["shadnet_password"], "d1-local")
        for u in users[1:]:
            self.assertIs(u["shadnet_enabled"], False)
            self.assertEqual(u["shadnet_npid"], "")
            self.assertEqual(u["shadnet_password"], "")

    def test_fresh_config_creates_config_and_users_json_on_linux_and_macos(self):
        tmpl = json.loads((REPO / "tools" / "ps4_setup" / "shadps4-config.d1.json").read_text(encoding="utf-8"))
        for label, script, emu_user in (("linux", LINUX_SH, self.linux_user), ("macos", MAC_SH, self.mac_user)):
            with self.subTest(platform=label):
                r = self.run_sh(script, "config")
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertNotIn("no users.json yet", r.stdout)
                self.assertIn("created users.json", r.stdout)

                cfg = json.loads((emu_user / "config.json").read_text(encoding="utf-8"))
                for sec, kv in tmpl.items():
                    for k, v in kv.items():
                        self.assertEqual(cfg[sec][k], v)
                self.assert_default_users_schema(emu_user / "users.json")

                for uid in range(1000, 1004):
                    for sub in ("savedata", "trophy", "inputs"):
                        self.assertTrue((emu_user / "home" / str(uid) / sub).is_dir())

    def test_config_respects_valid_player_name_and_never_prints_it(self):
        for label, script, emu_user in (("linux", LINUX_SH, self.linux_user), ("macos", MAC_SH, self.mac_user)):
            with self.subTest(platform=label):
                secret_name = "My_Guard-7"
                r = self.run_sh(script, "config", D1_PLAYER_NAME=secret_name)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertNotIn(secret_name, r.stdout + r.stderr)
                self.assert_default_users_schema(emu_user / "users.json", expected_npid=secret_name)

                # Invalid names fall back to D1Guardian.
                r2 = self.run_sh(script, "config", D1_PLAYER_NAME="bad name!")
                self.assertEqual(r2.returncode, 0, r2.stderr)
                self.assert_default_users_schema(emu_user / "users.json", expected_npid="D1Guardian")

    def test_config_preserves_existing_users_and_keys_and_backs_up_users_json(self):
        for label, script, emu_user in (("linux", LINUX_SH, self.linux_user), ("macos", MAC_SH, self.mac_user)):
            with self.subTest(platform=label):
                emu_user.mkdir(parents=True, exist_ok=True)
                doc = {
                    "Users": {
                        "commit_hash": "abc1234",
                        "extra": 7,
                        "user": [
                            {
                                "user_id": 1000,
                                "user_name": "Me",
                                "user_color": 3,
                                "shadnet_enabled": False,
                                "shadnet_npid": "",
                                "shadnet_password": "",
                                "custom": "keep",
                            },
                            {"user_id": 1001, "user_name": "Other", "shadnet_enabled": False},
                        ],
                    },
                    "Other": {"a": 1},
                }
                users_p = emu_user / "users.json"
                # Also verify UTF-8 BOM input is tolerated.
                users_p.write_text("\ufeff" + json.dumps(doc), encoding="utf-8")

                r = self.run_sh(script, "config")
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertIn("ok: users.json user 1000 signs in to the local shadNet", r.stdout)
                self.assertTrue(list(emu_user.glob("users.json.d1-backup-*")))

                got = json.loads(users_p.read_text(encoding="utf-8"))
                expect = json.loads(json.dumps(doc))
                expect["Users"]["user"][0].update(WANT_USER_1000)
                self.assertEqual(got, expect)

    def test_config_rejects_invalid_users_json_or_missing_user_1000_without_overwriting(self):
        for label, script, emu_user in (("linux", LINUX_SH, self.linux_user), ("macos", MAC_SH, self.mac_user)):
            emu_user.mkdir(parents=True, exist_ok=True)
            users_p = emu_user / "users.json"
            for case, raw in (
                ("malformed", '{"Users": '),
                ("not-object", "[]"),
                ("no-user-1000", json.dumps({"Users": {"commit_hash": "", "user": [{"user_id": 1001}]}})),
            ):
                with self.subTest(platform=label, case=case):
                    users_p.write_text(raw, encoding="utf-8")
                    r = self.run_sh(script, "config")
                    self.assertNotEqual(r.returncode, 0, r.stdout)
                    self.assertEqual(users_p.read_text(encoding="utf-8"), raw)

    def test_set_npid_creates_heals_and_renames_users_json(self):
        for label, script, emu_user in (("linux", LINUX_SH, self.linux_user), ("macos", MAC_SH, self.mac_user)):
            with self.subTest(platform=label):
                users_p = emu_user / "users.json"
                self.assertFalse(users_p.exists())

                # 1. Missing users.json: created with user 1000 signed in under D1_PLAYER_NAME.
                r = run_set_npid(script, emu_user, self.env, "AlphaOne")
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertEqual(r.stdout.strip(), "")
                self.assertNotIn("AlphaOne", r.stdout + r.stderr)
                self.assert_default_users_schema(users_p, expected_npid="AlphaOne")

                # 2. Same name again: file bytes stay unchanged.
                before = users_p.read_bytes()
                r2 = run_set_npid(script, emu_user, self.env, "AlphaOne")
                self.assertEqual(r2.returncode, 0, r2.stderr)
                self.assertEqual(users_p.read_bytes(), before)

                # 3. Case-only rename is written.
                r3 = run_set_npid(script, emu_user, self.env, "alphaone")
                self.assertEqual(r3.returncode, 0, r3.stderr)
                self.assert_default_users_schema(users_p, expected_npid="alphaone")

                # 4. Existing unconfigured users.json (shadnet_enabled=False, blank password) is healed at launch.
                broken = json.loads(users_p.read_text(encoding="utf-8"))
                broken["Users"]["user"][0].update(shadnet_enabled=False, shadnet_npid="", shadnet_password="")
                users_p.write_text(json.dumps(broken, indent=4) + "\n", encoding="utf-8")
                r4 = run_set_npid(script, emu_user, self.env, "BetaTwo")
                self.assertEqual(r4.returncode, 0, r4.stderr)
                self.assert_default_users_schema(users_p, expected_npid="BetaTwo")

    def test_linux_status_reports_config_and_users_json_state(self):
        # Avoid 2 s TCP connect timeouts per port to unreachable 10.77.0.2 during status's listener loop.
        nc_shim = self.tmp / "shim" / "nc"
        nc_shim.write_text("#!/bin/sh\nexit 1\n", encoding="utf-8", newline="\n")
        nc_shim.chmod(0o755)
        self.addCleanup(nc_shim.unlink, missing_ok=True)

        r_before = self.run_sh(LINUX_SH, "status")
        self.assertEqual(r_before.returncode, 0, r_before.stderr)
        self.assertIn("config.json missing, users.json missing; run d1-linux.sh config", r_before.stdout)
        self.assertNotIn("start the emulator once", r_before.stdout)

        r_cfg = self.run_sh(LINUX_SH, "config")
        self.assertEqual(r_cfg.returncode, 0, r_cfg.stderr)

        r_after = self.run_sh(LINUX_SH, "status")
        self.assertEqual(r_after.returncode, 0, r_after.stderr)
        self.assertIn("config.json present, users.json present)", r_after.stdout)

    def test_linux_config_uses_portable_user_dir_when_present_and_sets_render_size(self):
        emu_dir = self.tmp / "emu"
        portable_user = emu_dir / "user"
        portable_user.mkdir(parents=True)

        r = self.run_sh(LINUX_SH, "config", D1_EMU=emu_dir.as_posix(), D1_WIDTH="2560", D1_HEIGHT="1440")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertFalse((self.linux_user / "users.json").exists())
        self.assert_default_users_schema(portable_user / "users.json")
        cfg = json.loads((portable_user / "config.json").read_text(encoding="utf-8"))
        self.assertEqual(cfg["D1Video"], {"width": 2560, "height": 1440})
        # what the F10 panel saved survives the next start, at either size
        cfg["D1Video"]["fov"] = 90
        (portable_user / "config.json").write_text(json.dumps(cfg), encoding="utf-8")
        for size, want in ((("2560", "1440"), {"width": 2560, "height": 1440, "fov": 90}), (("1920", "1080"), {"fov": 90})):
            r = self.run_sh(LINUX_SH, "config", D1_EMU=emu_dir.as_posix(), D1_WIDTH=size[0], D1_HEIGHT=size[1])
            self.assertEqual(r.returncode, 0, r.stderr)
            cfg = json.loads((portable_user / "config.json").read_text(encoding="utf-8"))
            self.assertEqual(cfg["D1Video"], want)


if __name__ == "__main__":
    unittest.main()
