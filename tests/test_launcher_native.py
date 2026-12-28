# SPDX-License-Identifier: GPL-2.0-or-later
"""Settings > "Run without the emulator" on Linux (D1_LAUNCHER_NATIVE, as on the Windows launcher), offline.

The native functions are extracted from the real d1-linux.sh and run with a fake native/ folder and a fake `make`; nothing is built or started.
"""
from pathlib import Path
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_macos_tools import _func, find_bash

ROOT = Path(__file__).resolve().parents[1]
SH = (ROOT / "linux" / "d1-linux.sh").read_text(encoding="utf-8")
LAUNCHER = (ROOT / "linux" / "d1-launcher.py").read_text(encoding="utf-8")
BASH = find_bash()
# `make` as a shell function: it writes a small script as d1native (an empty file is not executable under Git Bash, whatever chmod says)
FAKE_MAKE = r"""make() {
    echo "make $*" >> "$T/make.log"
    if [ -n "$FAIL" ]; then echo "fatal error: vulkan/vulkan.h: No such file or directory"; return 2; fi
    while [ "$1" != "-C" ]; do shift; done
    printf '#!/bin/sh\n' > "$2/d1native"; chmod +x "$2/d1native"
}
"""
HELPERS = "".join(_func(SH, n) + "\n}\n" for n in ("can_load", "native_libs", "native_ready", "native_build", "native_build_stop", "native_prepare")) + "\n".join(
    line for line in SH.splitlines() if re.match(r"(is_native_emu|native_files|native_wanted)\(\)", line)) + "\n"
SAY = 'say() { printf "%s\\n" "$*"; }\ndie() { printf "d1-linux: %s\\n" "$*" >&2; exit 1; }\n'


def script(path, text="#!/bin/sh\n"):
    path.write_text(text, encoding="utf-8", newline="\n")
    path.chmod(0o755)


def prepare(built=False, folder=True, missing="", fail=False, emu_bin="", switch="1", marker="", lost="", absent=""):
    """(exit code, stdout, stderr, D1_EMU_BIN, D1_FPS60, the make lines) of cmd_hosted's native step for a source folder like these."""
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        root = t.as_posix()
        nd = t / "src" / "native"
        nd.mkdir(parents=True)
        (t / "data").mkdir()
        if folder:
            (nd / "Makefile").write_text("all:\n")
            script(nd / "d1native-emu.sh")
        if built:
            script(nd / "d1native")
        if marker:          # a release: RELEASE.txt and the ready-built d1native's marker
            (t / "src" / "RELEASE.txt").write_text(f"Project Tiger tester release 0.0.0\n\nSource commit (project-tiger-source): {'a' * 40}\n",
                                                   newline="\n")
            (nd / "d1native.release").write_text(marker + "\n", newline="\n")
        if os.name == "nt":
            missing += " flock"          # Git Bash has none; the start goes on without the lock
        code = (f'set -euo pipefail\nT="{root}"\nFAIL="{"1" if fail else ""}"\n{SAY}has_cmd() {{ [[ " {missing} " != *" $1 "* ]]; }}\n'
                f'D1_SRC="$T/src"\nD1_DATA="$T/data"\nD1_EMU_BIN="{emu_bin}"\nD1_FPS60=""\nD1_LAUNCHER_NATIVE="{switch}"\n'
                + f'ldd() {{ printf "%s\\n" "libc.so.6 => /lib/libc.so.6" "{lost}"; }}\n'
                + FAKE_MAKE + HELPERS
                + f'can_load() {{ [[ " {absent} " != *" $1 "* ]]; }}\n' + "! native_wanted || native_prepare\nprintf '%s|%s\\n' \"$D1_EMU_BIN\" \"$D1_FPS60\" > \"$T/result.txt\"\n")
        r = subprocess.run([BASH, "-c", code], capture_output=True, text=True, timeout=30, stdin=subprocess.DEVNULL)
        out, log = t / "result.txt", t / "make.log"
        res = out.read_text().strip().split("|") if out.exists() else ["", ""]
        makes = log.read_text().splitlines() if log.exists() else []
        return r.returncode, r.stdout, r.stderr, res[0].replace(root, "<T>"), res[1], [m.replace(root, "<T>") for m in makes]


@unittest.skipUnless(BASH, "needs bash")
class NativePrepare(unittest.TestCase):
    def test_builds_then_stands_in_for_the_emulator_with_the_60hz_clock(self):
        rc, out, err, emu, fps, makes = prepare()
        self.assertEqual(rc, 0, err)
        self.assertEqual((emu, fps), ("<T>/src/native/d1native-emu.sh", "1"))
        self.assertEqual(len(makes), 1)
        self.assertRegex(makes[0], r"^make -C <T>/src/native -j\d+ d1native$")
        self.assertIn("d1native stands in for the emulator", out)

    def test_an_already_built_copy_still_goes_through_make_so_changed_sources_rebuild(self):
        rc, _out, err, _emu, fps, makes = prepare(built=True)
        self.assertEqual((rc, fps, len(makes)), (0, "1", 1), err)

    def test_a_failed_build_stops_with_the_output_and_never_falls_back(self):
        rc, _out, err, emu, fps, _makes = prepare(fail=True)
        self.assertEqual(rc, 1)
        self.assertIn("vulkan/vulkan.h", err)
        self.assertIn("building d1native failed", err)
        self.assertIn("vulkan-loader-devel", err)
        self.assertIn("ctype.h", err)
        self.assertIn("turn off Run without the emulator in Settings", err)
        self.assertEqual((emu, fps), ("", ""))

    def test_a_release_starts_its_ready_built_d1native_without_make(self):
        for missing in ("", "gcc make python3"):
            rc, out, err, emu, fps, makes = prepare(built=True, marker="a" * 40, missing=missing)
            self.assertEqual((rc, emu, fps, makes), (0, "<T>/src/native/d1native-emu.sh", "1", []), err)
            self.assertIn("ready-built", out)

    def test_a_ready_built_d1native_that_cannot_start_names_what_is_missing(self):
        rc, _out, err, emu, _fps, makes = prepare(built=True, marker="a" * 40, lost="libfoo.so.1 => not found")
        self.assertEqual((rc, emu, makes), (1, "", []))
        self.assertIn("ready-built d1native cannot start", err)
        self.assertIn("libfoo.so.1 => not found", err)
        self.assertNotIn("libc.so.6", err)

    def test_a_missing_dlopened_library_stops_the_start_and_is_named(self):
        for ready in ("a" * 40, ""):
            rc, _out, err, emu, _fps, makes = prepare(built=True, marker=ready, absent="libSDL3.so.0 libssl.so.3")
            self.assertEqual((rc, emu, makes), (1, "", []))
            self.assertIn("libSDL3.so.0: SDL3", err)
            self.assertIn("libssl.so.3: OpenSSL 3", err)
            self.assertNotIn("libvulkan", err)

    @unittest.skipIf(os.name == "nt", "the Linux loader")
    def test_the_loader_is_asked_for_a_library(self):
        code = _func(SH, "can_load") + "\n}\ncan_load libd1nothere.so.9 libc.so.6 && ! can_load libd1nothere.so.9 && echo ok\n"
        r = subprocess.run([BASH, "-c", code], capture_output=True, text=True, timeout=30)
        self.assertEqual(r.stdout, "ok\n", r.stderr)

    def test_the_names_checked_are_the_ones_d1native_opens(self):
        src = "".join((ROOT / "native" / "src" / f).read_text(encoding="utf-8") for f in ("input.c", "vk.c", "hle_net.c"))
        for name in re.findall(r"can_load (lib\S+) (lib\S+) \|\|", SH):
            for so in name:
                self.assertIn(f'"{so}"', src)

    def test_a_ready_built_d1native_of_another_commit_is_built_from_the_source(self):
        rc, _out, err, _emu, _fps, makes = prepare(built=True, marker="b" * 40)
        self.assertEqual((rc, len(makes)), (0, 1), err)

    def test_no_native_files_plays_with_the_emulator_and_says_so(self):
        # a release zip on the linux.env of a source checkout: Settings does not show the switch there
        rc, out, err, emu, fps, makes = prepare(folder=False, emu_bin="/rel/bin/linux/shadPS4.AppImage")
        self.assertEqual((rc, emu, fps, makes), (0, "/rel/bin/linux/shadPS4.AppImage", "", []), err)
        self.assertRegex(out, r"^Run without the emulator: not used, this install has no native files .*; Play uses the emulator\n$")

    def test_the_separate_native_launcher_keeps_its_own_d1native(self):
        # native/Play-Native.sh runs a copy of d1-linux.sh with its own D1_EMU_BIN and the same saved switch
        for folder in (True, False):
            rc, out, err, emu, _fps, makes = prepare(folder=folder, emu_bin="/mine/native/d1native-emu.sh")
            self.assertEqual((rc, out, emu, makes), (0, "", "/mine/native/d1native-emu.sh", []), err)

    def test_off_does_nothing(self):
        for switch in ("", "0"):
            self.assertEqual(prepare(switch=switch)[1:], ("", "", "", "", []), switch)

    def test_missing_build_tools_are_named(self):
        rc, _out, err, _emu, _fps, makes = prepare(missing="gcc make")
        self.assertEqual((rc, makes), (1, []))
        self.assertIn("needs gcc make", err)
        # built already: it runs without the tools, and the log says it may be old
        rc, out, err, emu, fps, makes = prepare(built=True, missing="gcc make")
        self.assertEqual((rc, fps, makes), (0, "1", []), err)
        self.assertTrue(emu.endswith("d1native-emu.sh"))
        self.assertRegex(out, r"NOTE: d1native could not be checked or rebuilt \(missing: gcc make\): starting the one built \d{4}-")

    @unittest.skipIf(os.name == "nt", "process groups and flock: the start script is for Linux")
    def test_a_stop_during_the_build_ends_the_compilers_and_a_second_build_waits_its_turn(self):
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            (t / "bin").mkdir()
            # a make whose child (the "compiler") would outlive it, as gcc under make does
            script(t / "bin" / "make", f'#!/bin/sh\nsleep 60 &\necho $! > "{t}/compiler.pid"\nwait\n')
            code = (f'set -euo pipefail\nD1_DATA="{t}"\nPATH="{t}/bin:$PATH"\n{SAY}has_cmd() {{ command -v "$1" >/dev/null; }}\n' + HELPERS
                    + f'native_build "{t}" "{t}/log" && echo built\n')
            first = subprocess.Popen([BASH, "-c", code], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, stdin=subprocess.DEVNULL)
            try:
                pidfile = t / "compiler.pid"
                for _ in range(200):
                    if pidfile.exists() and pidfile.read_text().strip():
                        break
                    time.sleep(0.05)
                compiler = int(pidfile.read_text())
                second = subprocess.run([BASH, "-c", code], capture_output=True, text=True, timeout=30, stdin=subprocess.DEVNULL)
                self.assertEqual(second.returncode, 1)
                self.assertIn("an earlier build of d1native is still running", second.stderr)
                first.terminate()              # what the launcher's Stop does
                out, _err = first.communicate(timeout=10)
                self.assertEqual(first.returncode, 143)
                self.assertNotIn("built", out.split())
                for _ in range(100):           # gone, or a zombie nobody has collected (a container without an init)
                    state = Path(f"/proc/{compiler}/stat")
                    try:
                        if state.read_text().rsplit(")", 1)[1].split()[0] == "Z":
                            break
                    except OSError:
                        break
                    time.sleep(0.05)
                else:
                    self.fail("the compiler is still running after the stop")
            finally:
                first.kill()
                first.wait()

    @unittest.skipIf(os.name == "nt", "runs the Linux start script")
    def test_an_update_folder_named_patch_reaches_d1native(self):
        # the real lines of d1-linux.sh (which folder, how the game is started) and the real d1native-emu.sh, with a d1native that prints its folder
        pick = "\n".join(line for line in SH.splitlines() if re.match(r'(if \[\[ -z "\$\{D1_UPDATE:-\}" && ! -d|D1_UPDATE="\$\{D1_UPDATE:-)', line)) + "\n"
        self.assertEqual(pick.count("\n"), 2)
        start = _func(SH, "start_emulator") + "\n}\n"
        for names, want in ((("game-patch",), "game-patch"), (("game-UPDATE",), "game-UPDATE"), (("game-UPDATE", "game-patch"), "game-UPDATE"), ((), "game")):
            with tempfile.TemporaryDirectory() as tmp:
                t = Path(tmp).resolve()
                for d in ("game", *names):
                    (t / d).mkdir()
                    (t / d / "eboot.bin").write_text("")
                (t / "native").mkdir()
                script(t / "native" / "d1native-emu.sh", (ROOT / "native" / "d1native-emu.sh").read_text(encoding="utf-8"))
                script(t / "native" / "d1native", '#!/bin/sh\necho "folder=$1 base=$D1_BASE"\n')
                (t / "knobs").write_text("")
                code = (f'set -euo pipefail\nD1_GAME="{t}/game"\n{pick}D1_EMU="{t}"\nD1_EMU_BIN="{t}/native/d1native-emu.sh"\nEMU_EXE="$D1_EMU_BIN"\n'
                        'NET=lab; OFFSET=0; LAB_IP=10.77.0.2; pids=()\nclient_patch() { echo p.xml; }\nset_npid() { :; }\napply_language() { :; }\nlend_keys() { :; }\napply_emu_env() { :; }\n'
                        + HELPERS + start + f'start_emulator "{t}" "{t}/knobs"\nwait "$EMU_PID"\n')
                r = subprocess.run([BASH, "-c", code], capture_output=True, text=True, timeout=30, env={"PATH": os.environ["PATH"], "HOME": str(t), "D1_PLAYER_NAME": "Tester"})
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertIn(f"folder={t}/{want} base={t}/game\n", (t / "emulator.log").read_text(), names)

    @unittest.skipIf(os.name == "nt", "runs the Linux start script")
    def test_d1native_is_told_the_render_size_and_when_the_key_prompts_are_off(self):
        # the real start_emulator and apply_emu_env, with a d1native that prints what it gets. Only this launcher's own native start says
        # "off": the separate native launcher (no native_start) and the emulator keep what is set, or nothing.
        funcs = "".join(_func(SH, n) + "\n}\n" for n in ("apply_emu_env", "start_emulator"))
        qhd = {"D1_WIDTH": "2560", "D1_HEIGHT": "1440"}
        for native, own, want in (("1", {}, "0 size=1920x1080"), ("1", {"D1_KBM_PROMPTS": "1", **qhd}, "1 size=2560x1440"),
                                  ("1", {"D1_KBM_PROMPTS": "1", "D1_PC_LAYOUT": "0"}, "0 size=1920x1080"), ("1", {"D1_RESOLUTION": "4k", **qhd}, "0 size=4k"),
                                  ("", qhd, "none size=none"), ("", {"D1_KBM_PROMPTS": "1"}, "1 size=none")):
            with tempfile.TemporaryDirectory() as tmp:
                t = Path(tmp).resolve()
                (t / "knobs").write_text("D1_VIDEO=1\n")
                script(t / "d1native-emu.sh", '#!/bin/sh\necho "prompts=${D1_KBM_PROMPTS-none} size=${D1_RESOLUTION-none}"\n')
                code = (f'set -euo pipefail\nD1_GAME="{t}/game"\nD1_UPDATE=""\nD1_SRC="{t}"\nD1_EMU="{t}"\nD1_EMU_BIN="{t}/d1native-emu.sh"\nEMU_EXE="$D1_EMU_BIN"\n'
                        f'NET=lab; OFFSET=0; LAB_IP=10.77.0.2; pids=()\n[[ -z "{native}" ]] || native_start=1\nclient_patch() {{ echo p.xml; }}\nset_npid() {{ :; }}\n'
                        'apply_language() { :; }\nlend_keys() { :; }\nexport_discord_knobs() { :; }\n' + HELPERS + funcs + f'start_emulator "{t}" "{t}/knobs"\nwait "$EMU_PID"\n')
                r = subprocess.run([BASH, "-c", code], capture_output=True, text=True, timeout=30, env={"PATH": os.environ["PATH"], "HOME": str(t), **own})
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertIn(f"prompts={want}\n", (t / "emulator.log").read_text(), (native, own))
        self.assertIn("native_start=1", _func(SH, "native_prepare"))

    @unittest.skipUnless(shutil.which("pwsh"), "pwsh is not installed")
    def test_windows_tells_d1native_the_same(self):
        lines = [x for x in (ROOT / "tools" / "launcher" / "Start-D1Session.ps1").read_text(encoding="utf-8").splitlines() if x.startswith("if ($nativeRun -and -not $knobs['D1_KBM_PROMPTS'])")]
        self.assertEqual(len(lines), 1)
        for native, knob, want in (("$true", None, "0"), ("$true", "", "0"), ("$true", "1", "1"), ("$false", None, ""), ("$false", "1", "1")):
            code = "$ErrorActionPreference='Stop'; $knobs=[ordered]@{}; " + ("" if knob is None else f"$knobs['D1_KBM_PROMPTS']='{knob}'; ") + f"$nativeRun={native}; {lines[0]}; \"[$($knobs['D1_KBM_PROMPTS'])]\""
            r = subprocess.run([shutil.which("pwsh"), "-NoProfile", "-Command", code], capture_output=True, text=True, timeout=60)
            self.assertEqual(r.stdout.strip(), f"[{want}]", (native, knob, r.stderr))
        size = [x for x in (ROOT / "tools" / "launcher" / "Start-D1Session.ps1").read_text(encoding="utf-8").splitlines() if x.startswith("if ($nativeRun -and -not $knobs['D1_RESOLUTION'])")]
        self.assertEqual(len(size), 1)
        language = [x for x in (ROOT / "tools" / "launcher" / "Start-D1Session.ps1").read_text(encoding="utf-8").splitlines() if x.startswith("if ($nativeRun -and $own['D1_LAUNCHER_LANGUAGE'])")]
        self.assertEqual(len(language), 1)
        for native, own, want in (("$true", "$own['D1_LAUNCHER_LANGUAGE']='2'; ", "2"), ("$true", "", ""), ("$false", "$own['D1_LAUNCHER_LANGUAGE']='2'; ", "")):
            code = f"$ErrorActionPreference='Stop'; $knobs=[ordered]@{{}}; $own=[ordered]@{{}}; {own}$nativeRun={native}; {language[0]}; \"[$($knobs['D1_LAUNCHER_LANGUAGE'])]\""
            r = subprocess.run([shutil.which("pwsh"), "-NoProfile", "-Command", code], capture_output=True, text=True, timeout=60)
            self.assertEqual(r.stdout.strip(), f"[{want}]", (native, own, r.stderr))
        qhd = "$own['D1_LAUNCHER_WIDTH']='2560'; $own['D1_LAUNCHER_HEIGHT']='1440'; "
        for native, own, want in (("$true", "", "1920x1080"), ("$true", qhd, "2560x1440"), ("$true", qhd + "$knobs['D1_RESOLUTION']='4k'; ", "4k"), ("$false", qhd, "")):
            code = f"$ErrorActionPreference='Stop'; $knobs=[ordered]@{{}}; $own=[ordered]@{{}}; {own}$nativeRun={native}; {size[0]}; \"[$($knobs['D1_RESOLUTION'])]\""
            r = subprocess.run([shutil.which("pwsh"), "-NoProfile", "-Command", code], capture_output=True, text=True, timeout=60)
            self.assertEqual(r.stdout.strip(), f"[{want}]", (native, own, r.stderr))

    def test_contained_with_d1native_has_its_own_message(self):
        def net(want, emu_bin):
            code = (SAY + f'NET=lab; OFFSET=0; HOST_IP=1; CONTAINED_HOST=2; LOW_PORT_OFFSET=20000\nD1_LINUX_NET="{want}"\nD1_EMU_BIN="{emu_bin}"\n'
                    'emu_has() { [[ "$D1_EMU_BIN" == *fork* ]]; }\n' + HELPERS + _func(SH, "choose_net") + '\n}\nchoose_net hosted || exit 1\necho "$NET"\n')
            return subprocess.run([BASH, "-c", code], capture_output=True, text=True, timeout=30)
        r = net("contained", "/x/native/d1native-emu.sh")
        self.assertEqual(r.returncode, 1)
        self.assertIn("D1_LINUX_NET=contained does not go with d1native", r.stderr)
        self.assertNotIn("build the d1 branch", r.stderr)
        self.assertEqual(net("auto", "/x/native/d1native-emu.sh").stdout, "lab\n")
        self.assertEqual(net("auto", "/x/fork/shadps4").stdout, "contained\n")
        self.assertIn("build the d1 branch", net("contained", "/x/old/shadps4").stderr)


class Wiring(unittest.TestCase):
    def test_this_pc_and_the_projects_servers_use_it_alike(self):
        hosted = SH[SH.index("\ncmd_hosted() {"):]
        hosted = hosted[:hosted.index("\n}\n")]
        self.assertIn("! native_wanted || native_prepare\n    resolve_emu", hosted)
        run = SH[SH.index("\ncmd_run() {"):]
        run = run[:run.index("\n}\n")]
        # before the version check, the emulator's program and the network are looked at, and before any server starts
        order = [run.index(step) for step in ("! native_wanted || native_prepare\n", "    check_version\n", "    resolve_emu\n", "choose_net", "shadnet-server\" --bind")]
        self.assertEqual(order, sorted(order))
        runner = (ROOT / "tools" / "launcher" / "src" / "destiny_main.cpp").read_text(encoding="utf-8")
        runner = runner[runner.index("\nvoid chooseGameRunner("):]
        self.assertNotIn("app.hosted", runner[:runner.index("\n}\n")])         # nor does the Windows launcher ask which servers

    def test_the_launcher_offers_it_only_with_a_native_folder_and_treats_it_as_not_contained(self):
        ns = {}
        start = LAUNCHER.index("def native_folder(env):")
        end = LAUNCHER.index("def emu_contained(env):")
        exec("import os\nfrom pathlib import Path\nMAC = False\n" + LAUNCHER[start:end], ns)
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp)
            env = {"D1_SRC": str(src), "D1_LAUNCHER_NATIVE": "1"}
            self.assertIsNone(ns["native_folder"](env))
            self.assertFalse(ns["native_on"](env))
            (src / "native").mkdir()
            (src / "native" / "Makefile").write_text("")
            script(src / "native" / "d1native-emu.sh")
            self.assertTrue(ns["native_on"](env))
            self.assertFalse(ns["native_on"]({"D1_SRC": str(src)}))
            self.assertFalse(ns["native_on"]({"D1_SRC": str(src), "D1_LAUNCHER_NATIVE": "0"}))
        self.assertIn("    if native_on(env):\n        return (False, False)\n", LAUNCHER)
        self.assertIn('self.f["D1_LAUNCHER_NATIVE"] = Switch()', LAUNCHER)

    def test_macos_has_no_such_switch(self):
        self.assertNotIn("native_prepare", (ROOT / "macos" / "d1-mac.sh").read_text(encoding="utf-8"))
        self.assertIn("if MAC or not src:", LAUNCHER)


if __name__ == "__main__":
    unittest.main()
