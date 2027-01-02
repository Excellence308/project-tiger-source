#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Who plays on this PC: the secret the servers know it by, kept in the tester-key file. Nobody is asked for it: the first Play gets one
from the website. A Project Tiger account (a name and a password, never needed to play) brings its Guardian here instead. The same rules as the Windows launcher
(tools/launcher/src/hosted.cpp, hosted_win.cpp); used by both Python launchers, d1-linux.sh, d1-mac.sh and Play-macOS.command.

  d1_identity.py FILE           make sure FILE holds one (an existing one is left alone)
  d1_identity.py FILE account   the Project Tiger account: sign in, create one, sign out
  d1_identity.py FILE new       start new: the old file is kept beside it

The secret is never printed."""
import getpass
import json
import os
import re
import sys
import threading
import time
import unicodedata
import urllib.error
import urllib.request
from pathlib import Path

API = os.environ.get("D1_TESTER_API") or "https://d1reimagined.com/api/tester"
UNKNOWN = "Our servers do not know the Guardian on this PC."
PRESS_PLAY = UNKNOWN + " Press Play to sign in or to start new."
CHOICE = "Sign in brings back the Guardian of your Project Tiger account. Start new makes a new one and deletes nothing."
# The account window's words, the same as tools/launcher/include/d1l/hosted.h has (tests/test_identity.py compares them).
TITLE = "Project Tiger account"
ABOUT = "You need no account to play. With one you can play your Guardian on another PC and use the players' pages on the website."
OTHER = "Create account is for the Guardian on this PC. Sign in brings your account's Guardian here: another Guardian that this PC has stays stored, and is back when you sign out."
CODE = "Your account is made. This is its recovery code, for when you forget the password. It is shown only now, so write it down:"
LOST = "If you lose both the password and the recovery code, nobody can get into the account any more, not even we."
SIGNED_IN = "You are signed in. The next Play is with your account's Guardian."
MANAGE = "Change the password, sign out on all PCs or delete the account on the website."
OUT_BACK = "You are signed out. The Guardian this PC had before is back."
OUT_NEW = "You are signed out. The next Play here starts a new Guardian. Sign in again to get yours back."
WEBSITE = "https://d1reimagined.com/account"
NO_ROOM = "Destiny could not keep your sign-in on this PC."
OFFLINE = "Destiny could not reach the website. Check your internet connection and try again."
_one = threading.Lock()                  # two requests at the same moment must not make two players


def clean_key(text):
    """The secret in its one spelling, or "": d1t_ and 32 characters 0-9 A-Z without I L O U; blanks, quotes and a byte order mark go."""
    t = "".join(str(text).split()).strip("\"'`\u2018\u2019\u201c\u201d\u200b\ufeff")
    t = t[:4].lower() + t[4:].upper()
    return t if re.fullmatch(r"d1t_[0-9A-HJKMNP-TV-Z]{32}", t) else ""


def read(file):
    try:
        return clean_key(Path(file).read_text())
    except (OSError, ValueError):
        return ""


def store(file, key):
    """Written beside the file, then renamed over it: a failure (OSError) never leaves half of one."""
    file = Path(file)
    tmp = file.with_name(file.name + ".tmp")
    file.parent.mkdir(parents=True, exist_ok=True)
    tmp.unlink(missing_ok=True)
    try:
        with os.fdopen(os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as fh:
            fh.write(key + "\n")
            fh.flush()
            os.fsync(fh.fileno())
        os.replace(tmp, file)
    finally:
        tmp.unlink(missing_ok=True)


def set_aside(file):
    """The file becomes tester-key-before.txt. One that is there already keeps its content under a name of its own: no Guardian gets lost."""
    file, before = Path(file), Path(file).with_name("tester-key-before.txt")
    if file.is_file():
        if before.is_file():
            os.replace(before, before.with_name(f"tester-key-before-{time.time_ns()}.txt"))
        os.replace(file, before)


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None                      # the secret goes to this one address only


def _ask(method, url, key="", send=None):
    """(status, the answer as a dict); status 0 is no answer. `send` goes out as JSON."""
    headers = {"Accept": "application/json", "User-Agent": "ProjectTigerLinuxLauncher"}
    if key:
        headers["Authorization"] = "Bearer " + key
    if send:
        headers["Content-Type"] = "application/json"
    req = urllib.request.Request(url, data=json.dumps(send).encode() if send else b"" if method == "POST" else None, method=method, headers=headers)
    try:
        with urllib.request.build_opener(_NoRedirect).open(req, timeout=15) as r:
            status, raw = r.status, r.read(65537)
    except urllib.error.HTTPError as e:
        status, raw = e.code, e.read(65537)
    except (urllib.error.URLError, OSError, ValueError):
        return 0, {}
    try:
        data = json.loads(raw.decode("utf-8"))
    except ValueError:
        data = {}
    return status, data if isinstance(data, dict) else {}


def _said(data):
    s = data.get("message")
    s = "".join(" " if c.isspace() else c for c in s) if isinstance(s, str) else ""
    return " ".join("".join(c for c in s if unicodedata.category(c)[0] != "C").split())[:300]


def _why(status, data):
    return _said(data) or (OFFLINE if not status else f"The website gave an answer Destiny does not understand (status {status}). Try again in a little while.")


def own(file):
    """(the secret this PC plays with, 200, ""): the saved one, else a new one, saved before it is used; ("", HTTP status, why not) otherwise."""
    with _one:
        key = read(file)
        if key:
            return key, 200, ""
        status, data = _ask("POST", API + "/new")
        key = clean_key(data.get("key", "")) if status == 200 else ""
        if not key:
            return "", status, _why(status, data)
        try:
            store(file, key)
        except OSError:
            return "", -1, NO_ROOM
        return key, 200, ""


def account(file, op="", name="", password=""):
    """One request about the Project Tiger account: "" (who is signed in), "create", "sign-in" or "sign-out". (why not, the answer): the
    answer has `name` (None: nobody), and after "create" the `recovery` code. The file follows before this returns."""
    file = Path(file)
    key, why = read(file), ""
    if op == "create" and not key:
        key, _, why = own(file)          # the account is for the Guardian of this PC, also before its first Play
    if why or not (key or op == "sign-in"):
        return why, {"name": None}
    status, d = _ask("POST" if op else "GET", API.removesuffix("/tester") + "/account" + (op and "/" + op), key,
                     {"name": name, "password": password} if op in ("create", "sign-in") else None)
    if status == 401 and d.get("error") == "key_invalid" and op in ("", "sign-out"):
        return "", {"name": None}        # the servers don't know this PC: not signed in
    new = clean_key(d.get("key", "")) if op == "sign-in" else ""
    if status != 200 or (op == "sign-in" and not new) or (op == "create" and not re.fullmatch(r"[0-9A-Z-]{20,40}", str(d.get("recovery", "")))):
        return _why(status, d), {}
    before = file.with_name("tester-key-before.txt")
    try:
        if new and new != key:
            if d.get("kept") is True:    # this PC's own Guardian: kept for the sign-out
                set_aside(file)
            try:
                store(file, new)
            except OSError:
                if not file.exists() and before.exists():
                    os.replace(before, file)
                raise
        elif op == "sign-out":
            if before.is_file():
                os.replace(before, file)
            else:
                file.unlink(missing_ok=True)
    except OSError:
        return NO_ROOM, {}
    return "", d


class Window:
    """What both launcher windows do about it. The window gives `identity_file` and identity_changed()."""

    def who_is_playing(self, message, again):
        """The servers do not know this PC's Guardian: the player chooses, then again() (the Play that stopped)."""
        from PyQt6.QtWidgets import QMessageBox
        box = QMessageBox(self)
        box.setWindowTitle("Who is playing?")
        box.setText((message or UNKNOWN) + "\n\n" + CHOICE)
        sign = box.addButton("Sign in", QMessageBox.ButtonRole.AcceptRole)
        new = box.addButton("Start new", QMessageBox.ButtonRole.ActionRole)
        box.addButton("Close", QMessageBox.ButtonRole.RejectRole)
        box.exec()
        if box.clickedButton() is sign:
            if not self.sign_in(ask_first=False):
                again()
        elif box.clickedButton() is new:
            try:
                set_aside(self.identity_file)
            except OSError:
                QMessageBox.warning(self, "Start new", NO_ROOM)
                return
            self.identity_changed()
            again()

    def sign_in(self, ask_first=True):
        """The Project Tiger account window: sign in, create an account, or sign out; "" when this PC was signed in, else why not."""
        from PyQt6.QtCore import QEventLoop, QTimer, QUrl
        from PyQt6.QtGui import QDesktopServices
        from PyQt6.QtWidgets import QApplication, QDialog, QDialogButtonBox, QFormLayout, QLabel, QLineEdit, QMessageBox, QVBoxLayout
        Role, website = QDialogButtonBox.ButtonRole, lambda: QDesktopServices.openUrl(QUrl(WEBSITE))
        box = QDialog(self)
        box.setWindowTitle(TITLE)
        box.setMinimumWidth(560)
        page, outcome = QVBoxLayout(box), ["Cancelled."]

        def label(text):
            one = QLabel(text)
            one.setWordWrap(True)
            page.addWidget(one)
            return one

        def ask(*args):
            """account() in a thread, so that the window goes on drawing."""
            answer, loop, timer = [], QEventLoop(), QTimer()

            def run():
                try:
                    answer.append(account(self.identity_file, *args))
                except Exception:        # whatever it was, the window must not wait for ever
                    answer.append(("That did not work. Try again.", {}))
            box.setEnabled(False)
            threading.Thread(target=run, daemon=True).start()
            timer.timeout.connect(lambda: answer and loop.quit())
            timer.start(50)
            loop.exec()
            box.setEnabled(True)
            return answer[0]

        def tell(text, copy=""):
            note = QMessageBox(self)
            note.setWindowTitle(TITLE)
            note.setText(text)
            copied = note.addButton("Copy the code", QMessageBox.ButtonRole.ActionRole) if copy else None
            note.addButton("I wrote it down" if copy else "OK", QMessageBox.ButtonRole.AcceptRole)
            note.exec()
            if copied and note.clickedButton() is copied:
                QApplication.clipboard().setText(copy)
                tell(text, copy)

        why, now = ask() if ask_first else ("", {})
        if why:
            QMessageBox.warning(self, TITLE, why)
            return why
        buttons = QDialogButtonBox()
        if now.get("name"):
            label(f"Signed in as {now['name']}.\n\n{MANAGE}")

            def leave():
                why, _ = ask("sign-out")
                if why:
                    QMessageBox.warning(box, TITLE, why)
                    return
                box.accept()
                self.identity_changed()
                tell(OUT_BACK if read(self.identity_file) else OUT_NEW)
            buttons.addButton("Sign out", Role.ActionRole).clicked.connect(leave)
            buttons.addButton("Open the website", Role.ActionRole).clicked.connect(website)
        else:
            label(ABOUT)
            form, name, password = QFormLayout(), QLineEdit(), QLineEdit()
            name.setMaxLength(16)
            password.setMaxLength(128)
            password.setEchoMode(QLineEdit.EchoMode.Password)
            form.addRow("Account name", name)
            form.addRow("Password, at least 10 characters", password)
            page.addLayout(form)
            problem = label("")
            label(OTHER)

            def go(op):
                if not (name.text().strip() and password.text()):
                    problem.setText("Type the account name and the password.")
                    return
                problem.setText("Asking the website...")
                why, d = ask(op, name.text().strip(), password.text())
                problem.setText(why)
                if why:
                    return
                password.clear()
                outcome[0] = ""
                box.accept()
                self.identity_changed()
                if op == "create":
                    tell(f"{CODE}\n\n{d['recovery']}\n\n{LOST}", d["recovery"])
                elif ask_first:
                    tell(SIGNED_IN)
            first = buttons.addButton("Sign in", Role.AcceptRole)
            first.setDefault(True)
            first.clicked.connect(lambda: go("sign-in"))
            buttons.addButton("Create account", Role.ActionRole).clicked.connect(lambda: go("create"))
            buttons.addButton("Forgot password?", Role.ActionRole).clicked.connect(website)
        close = buttons.addButton("Close", Role.RejectRole)
        close.clicked.connect(box.reject)
        close.setDefault(bool(now.get("name")))      # Enter never signs anybody out
        page.addWidget(buttons)
        box.exec()
        if not outcome[0]:
            self.set_banner("You are signed in.", "ok")
        return outcome[0]


def _account_menu(file):
    """The same in a terminal (Play-macOS.command)."""
    why, now = account(file)
    if why:
        print(why)
        return 1
    if now.get("name"):
        print(f"Signed in as {now['name']}. {MANAGE}\n{WEBSITE}")
        if input("Sign out on this PC? (y/n) ").strip().lower() != "y":
            return 0
        why, _ = account(file, "sign-out")
        print(why or (OUT_BACK if read(file) else OUT_NEW))
        return 1 if why else 0
    print(f"{ABOUT}\n{OTHER}\nForgot your password? {WEBSITE}\n")
    op = {"s": "sign-in", "c": "create"}.get(input("(s)ign in, (c)reate an account, or Enter to go back: ").strip().lower())
    if not op:
        return 0
    why, d = account(file, op, input("Account name: ").strip(), getpass.getpass("Password, at least 10 characters: "))
    print(why or (f"{CODE}\n\n  {d['recovery']}\n\n{LOST}" if op == "create" else SIGNED_IN))
    return 1 if why else 0


def main(args):
    if not args or len(args) > 2 or args[1:] not in ([], ["account"], ["new"]):
        print(__doc__, file=sys.stderr)
        return 2
    file, what = Path(args[0]), args[1:]
    if what == ["new"]:
        set_aside(file)
        print("The next Play starts with a new Guardian.")
        return 0
    if what == ["account"]:
        try:
            return _account_menu(file)
        except (EOFError, KeyboardInterrupt):
            return 1
    if file.is_file() and file.read_text(errors="replace").strip():
        return 0
    key, _, why = own(file)
    if not key:
        print(why, file=sys.stderr)
    return 0 if key else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
