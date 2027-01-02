#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Who plays on this PC: the secret the servers know it by, kept in the tester-key file. Nobody is asked for it: the first Play gets one
from the website. "Sign in with Discord" brings an account's Guardian here instead. The same rules as the Windows launcher
(tools/launcher/src/hosted.cpp, hosted_win.cpp); used by both Python launchers, d1-linux.sh, d1-mac.sh and Play-macOS.command.

  d1_identity.py FILE           make sure FILE holds one (an existing one is left alone)
  d1_identity.py FILE sign-in   sign in with Discord
  d1_identity.py FILE new       start new: the old file is kept beside it

The secret is never printed."""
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
CHOICE = "Sign in with Discord brings back the Guardian of your account. Start new makes a new one and deletes nothing."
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
    file = Path(file)
    if file.is_file():
        os.replace(file, file.with_name("tester-key-before.txt"))


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None                      # the secret goes to this one address only


def _ask(method, path, key=""):
    """(status, the answer as a dict, Retry-After in seconds); status 0 is no answer."""
    headers = {"Accept": "application/json", "User-Agent": "ProjectTigerLinuxLauncher"}
    if key:
        headers["Authorization"] = "Bearer " + key
    req = urllib.request.Request(API + path, data=b"" if method == "POST" else None, method=method, headers=headers)
    try:
        with urllib.request.build_opener(_NoRedirect).open(req, timeout=15) as r:
            status, raw, wait = r.status, r.read(65537), r.headers.get("Retry-After", "")
    except urllib.error.HTTPError as e:
        status, raw, wait = e.code, e.read(65537), e.headers.get("Retry-After", "")
    except (urllib.error.URLError, OSError, ValueError):
        return 0, {}, 0
    try:
        data = json.loads(raw.decode("utf-8"))
    except ValueError:
        data = {}
    return status, data if isinstance(data, dict) else {}, int(wait) if re.fullmatch(r"[0-9]{1,6}", wait or "") else 0


def _said(data):
    s = data.get("message")
    s = "".join(" " if c.isspace() else c for c in s) if isinstance(s, str) else ""
    return " ".join("".join(c for c in s if unicodedata.category(c)[0] != "C").split())[:300]


def own(file):
    """(the secret this PC plays with, 200, ""): the saved one, else a new one, saved before it is used; ("", HTTP status, why not) otherwise."""
    with _one:
        key = read(file)
        if key:
            return key, 200, ""
        status, data, _ = _ask("POST", "/new")
        key = clean_key(data.get("key", "")) if status == 200 else ""
        if not key:
            return "", status, _said(data) or (OFFLINE if not status else f"The website gave an answer Destiny does not understand (status {status}). Try again in a little while.")
        try:
            store(file, key)
        except OSError:
            return "", -1, NO_ROOM
        return key, 200, ""


class SignIn:
    """One sign-in with Discord, in a thread of its own: `link` and `code` once the website gave them, `finished` with `error` ("" when the
    new secret is saved). `cancelled` ends it."""

    def __init__(self, file):
        self.file, self.link, self.code, self.error, self.finished, self.cancelled = file, "", "", "", False, False
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self):
        try:
            self.error = self._steps()
        except Exception:                # whatever it was, the window must not wait for ever
            self.error = "The sign-in did not work. Try again."
        self.finished = True

    def _steps(self):
        # this PC's own secret goes along, so that its Guardian becomes the account's when the account has none
        status, d, _ = _ask("POST", "/link", read(self.file))
        if status != 200:
            return _said(d) or {0: OFFLINE, 429: "Too many sign-in attempts just now. Wait a minute and try again.",
                                503: "Signing in with Discord is switched off right now. You can play without it."}.get(status, "The website did not give a sign-in link. Try again.")
        code, link, poll, every, expires = (d.get(k) for k in ("code", "link", "poll", "interval", "expires_in"))
        if not (isinstance(code, str) and re.fullmatch(r"[0-9A-Z]{4}-[0-9A-Z]{4}", code) and isinstance(link, str)
                and re.fullmatch(r"https://d1reimagined\.com/api/tester/link/open\?c=[A-Za-z0-9_%.-]{1,250}", link)
                and isinstance(poll, str) and re.fullmatch(r"[A-Za-z0-9_-]{43}", poll) and isinstance(every, int) and isinstance(expires, int)):
            return "The website did not give a sign-in link. Try again."
        self.code, self.link = code, link
        every, end, lost = min(max(every, 2), 30), time.monotonic() + min(expires, 900), 0
        wait = every
        while not self.cancelled:
            until = time.monotonic() + wait
            while time.monotonic() < until and not self.cancelled:
                time.sleep(0.1)
            if self.cancelled:
                break
            if time.monotonic() >= end:
                return "The sign-in ran out of time. Press Sign in with Discord to start again."
            status, d, retry = _ask("GET", "/link/poll", poll)
            wait, key = every, clean_key(d.get("key", "")) if status == 200 else ""
            if key:
                if not self.cancelled:
                    try:
                        store(self.file, key)
                    except OSError:
                        return NO_ROOM
                return ""
            if status == 202:
                lost = 0
            elif status == 429 and d.get("error") == "rate_limited":
                wait = max(every, retry)
            elif status == 0:
                lost += 1
                if lost >= 3:
                    return "Destiny lost the connection to the website. Try again."
            else:
                return _said(d) or {"declined": "You pressed \"Not me\" on the website, so nothing was changed.",
                                    "expired": "The sign-in ran out of time. Press Sign in with Discord to start again.",
                                    "limited": "You have signed in 3 times in the last 24 hours. Try again tomorrow."}.get(d.get("error"), "The sign-in did not work. Try again.")
        return "Cancelled."


class Window:
    """What both launcher windows do about it. The window gives `identity_file` and identity_changed()."""

    def who_is_playing(self, message, again):
        """The servers do not know this PC's Guardian: the player chooses, then again() (the Play that stopped)."""
        from PyQt6.QtWidgets import QMessageBox
        box = QMessageBox(self)
        box.setWindowTitle("Who is playing?")
        box.setText((message or UNKNOWN) + "\n\n" + CHOICE)
        sign = box.addButton("Sign in with Discord", QMessageBox.ButtonRole.AcceptRole)
        new = box.addButton("Start new", QMessageBox.ButtonRole.ActionRole)
        box.addButton("Close", QMessageBox.ButtonRole.RejectRole)
        box.exec()
        if box.clickedButton() is sign:
            if not self.sign_in():
                again()
        elif box.clickedButton() is new:
            try:
                set_aside(self.identity_file)
            except OSError:
                QMessageBox.warning(self, "Start new", NO_ROOM)
                return
            self.identity_changed()
            again()

    def sign_in(self):
        """Sign in with Discord, in the browser, with a small window that shows the code; "" when signed in, else why not."""
        from PyQt6.QtCore import QTimer, QUrl
        from PyQt6.QtGui import QDesktopServices
        from PyQt6.QtWidgets import QMessageBox
        box = QMessageBox(self)
        box.setWindowTitle("Sign in with Discord")
        box.setText("Asking the website for a sign-in link...")
        box.setStandardButtons(QMessageBox.StandardButton.Cancel)
        run, shown = SignIn(self.identity_file), []

        def look():
            if run.finished:
                box.accept()
            elif run.code and not shown:
                shown.append(1)
                box.setText("Your browser is open. Go on there only if it shows the same code:\n\n" + run.code)
                QDesktopServices.openUrl(QUrl(run.link))
        timer = QTimer(box)
        timer.timeout.connect(look)
        timer.start(200)
        box.exec()
        timer.stop()
        if not run.finished:
            run.cancelled = True
            return "Cancelled."
        if run.error:
            QMessageBox.warning(self, "Sign in with Discord", run.error)
        else:
            self.identity_changed()
            self.set_banner("You are signed in.", "ok")
        return run.error


def main(args):
    if not args or len(args) > 2 or args[1:] not in ([], ["sign-in"], ["new"]):
        print(__doc__, file=sys.stderr)
        return 2
    file, what = Path(args[0]), args[1:]
    if what == ["new"]:
        set_aside(file)
        print("The next Play starts with a new Guardian.")
        return 0
    if what == ["sign-in"]:
        import webbrowser
        run = SignIn(file)
        shown = False
        while not run.finished:
            if run.code and not shown:
                shown = True
                print(f"Your browser opens. Go on there only if it shows the same code: {run.code}\nNo browser? Open {run.link}", flush=True)
                webbrowser.open(run.link)
            time.sleep(0.2)
        print(run.error or "You are signed in.")
        return 1 if run.error else 0
    if file.is_file() and file.read_text(errors="replace").strip():
        return 0
    key, _, why = own(file)
    if not key:
        print(why, file=sys.stderr)
    return 0 if key else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
