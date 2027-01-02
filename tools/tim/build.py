# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the item manager's /tim/ page, TIM (Tiger Item Manager): Destiny Item Manager (MIT) at a pinned commit with tim.patch.

    python tools/tim/build.py [--source DIM_CHECKOUT] [--out FOLDER] [--work FOLDER]

Needs git, Node 22 or newer with corepack on PATH, about 1.5 GB free and internet for the packages.
Packages are installed exactly as DIM's lockfile pins them, without running their install scripts.
The output holds no game data: the page asks the item manager for the public definitions and icons."""
import argparse
import base64
import glob
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
# Git commit ids name the content, so fetching one of these is checked by git itself.
DIM = ("https://github.com/DestinyItemManager/DIM", "9bf540b05b8e5189c7b0c123dd6aee29b2387b54")
ICONS = ("https://github.com/justrealmilk/destiny-icons", "394ed051455e938f72ddd600d42cf87600ec7172")  # DIM's submodule
VERSION = "8.154.0"  # package.json at that commit
# Not served: the definitions (the item manager has its own copy), maps, precompressed copies, pages for signing in, and the
# pictures (Destiny 2 artwork and the app icons; the page's own drawings are .svg).
SKIP_DIRS = {"data", "screenshots", "splash", ".well-known"}
SKIP_ENDINGS = (".map", ".br", ".gz", ".php", ".htaccess", ".png", ".apng", ".jpg", ".ico")
INLINE_PICTURE = re.compile(r"data:image/(?:png|jpe?g|gif|webp|avif);base64,[A-Za-z0-9+/=]+")  # small ones are inside the scripts and styles
EMPTY_PICTURE = "data:image/gif;base64,R0lGODlhAQABAAAAACw="
OWN_PICTURES = ("close.png", "arrows-in.png", "arrows-out.png")  # DIM's drawings for its buttons, in src/images
INFUSE = "d2infuse.png"  # the game's picture on a button: an arrow stands in
ARROW = ("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'%3E"
         "%3Cpath fill='%23aaa' d='M12 3l8 9h-5v9H9v-9H4z'/%3E%3C/svg%3E")
GAME_FONT = "DestinySymbols"  # a web font with the game's signs; the patch takes away the picker that needs it
FONT_FACE = re.compile(r"@font-face\{[^{}]*" + GAME_FONT + r"[^{}]*\}")
MIT = """Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation
files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy,
modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software
is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR
IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
"""
SKIP_FILES = {"manifest-webapp.json", "safari-pinned-tab.svg", "service-worker.js", "return.html", "backup.html", "404.html", "robots.txt"}


def run(args, cwd=None, env=None):
    exe = shutil.which(args[0], path=(env or os.environ).get("PATH"))
    if not exe:
        sys.exit(f"{args[0]} is not on PATH")
    subprocess.run([exe] + args[1:], cwd=cwd, env=env, check=True, stdin=subprocess.DEVNULL)


def checkout(pin, folder, source=None):
    url, commit = pin
    os.makedirs(folder, exist_ok=True)
    run(["git", "init", "-q"], cwd=folder)
    run(["git", "-c", "core.autocrlf=false", "fetch", "-q", "--depth", "1", os.path.abspath(source) if source else url, commit], cwd=folder)
    run(["git", "-c", "core.autocrlf=false", "checkout", "-q", "-f", commit], cwd=folder)


def rename(folder):
    """The page's own texts say TIM, in every language: the DIM team does not make or support this copy. Nor is it the publisher's site that
    answers: an error is the server's own words, and the rest names the project."""
    for file in glob.glob(os.path.join(folder, "*.json")):
        with open(file, encoding="utf-8", newline="") as f:
            text = f.read()
        text = re.sub(r"\bDIM\b", "TIM", text.replace("Destiny Item Manager", "Tiger Item Manager"), flags=re.ASCII)
        text = re.sub(r'("UnknownError": )"[^"]*\{\{message\}\}"', r'\1"{{message}}"', text)
        text = re.sub(r"Bungie\.net", "Project Tiger", text, flags=re.I)
        with open(file, "w", encoding="utf-8", newline="") as f:
            f.write(text)


def licences(work, env, out):
    """The licence texts of the npm packages the page is built with."""
    exe = shutil.which("corepack", path=env.get("PATH"))
    listed = json.loads(subprocess.run([exe, "pnpm", "licenses", "list", "--prod", "--json"], cwd=work, env=env, check=True,
                                       stdin=subprocess.DEVNULL, capture_output=True).stdout)
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("TIM is built with these npm packages.\n")
        for pack in sorted((p for packs in listed.values() for p in packs), key=lambda p: p["name"]):
            f.write(f"\n{'=' * 80}\n{pack['name']} {', '.join(pack['versions'])} ({pack['license']}) {pack.get('homepage') or ''}\n")
            texts = [t for t in sorted(glob.glob(os.path.join(glob.escape(pack["paths"][0]), "[Ll][Ii][Cc][Ee][Nn][CcSs][Ee]*"))) if os.path.isfile(t)]
            for text in texts:
                with open(text, encoding="utf-8", errors="replace") as t:
                    f.write("\n" + t.read().strip() + "\n")
            if not texts:
                if pack["license"] != "MIT":
                    sys.exit(f"{pack['name']} ({pack['license']}) brings no licence text")
                f.write(f"\nCopyright (c) {pack.get('author') or 'the authors of ' + pack['name']}\n\n{MIT}")


def publish(dist, out, images):
    if os.path.isdir(out):
        if os.listdir(out) and not os.path.isfile(os.path.join(out, "LICENSE.txt")):
            sys.exit(f"{out} holds something else; give an empty folder")
        shutil.rmtree(out)
    shutil.copytree(dist, out, ignore=lambda folder, names: [
        n for n in names if n.endswith(SKIP_ENDINGS) or n in SKIP_FILES or n.startswith(GAME_FONT) or (folder == dist and n in SKIP_DIRS)])
    instead = {}
    for name in (*OWN_PICTURES, INFUSE):
        with open(os.path.join(images, name), "rb") as f:
            url = "data:image/png;base64," + base64.b64encode(f.read()).decode()
        instead[url] = ARROW if name == INFUSE else url
    for file in glob.glob(os.path.join(glob.escape(out), "**", "*.[jc]s*"), recursive=True):
        with open(file, encoding="utf-8", newline="") as f:
            text = f.read()
        clean = FONT_FACE.sub("", INLINE_PICTURE.sub(lambda m: instead.get(m[0], EMPTY_PICTURE), text))
        if clean != text:
            with open(file, "w", encoding="utf-8", newline="") as f:
                f.write(clean)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--source", help="a DIM checkout that already has the commit (otherwise it is fetched from GitHub)")
    ap.add_argument("--out", help="where the page goes (default: the item manager's D1_TIM_DIR)")
    ap.add_argument("--work", help="an empty build folder to keep; default: a temporary one, removed afterwards")
    args = ap.parse_args()
    out = args.out
    if not out:
        sys.path.insert(0, os.path.join(os.path.dirname(HERE), "item_manager"))
        import item_manager
        out = item_manager.TIM_DIR
    out = os.path.abspath(out)
    work = os.path.abspath(args.work) if args.work else tempfile.mkdtemp(prefix="tim-build-")
    env = dict(os.environ, PUBLIC_PATH="/tim/", VERSION=VERSION, COREPACK_ENABLE_DOWNLOAD_PROMPT="0",
               COREPACK_DEFAULT_TO_LATEST="0", RAYON_NUM_THREADS="3",
               NODE_OPTIONS="--experimental-require-module --max-old-space-size=4096")  # the flag: needed before Node 22.12
    try:
        checkout(DIM, work, args.source)
        checkout(ICONS, os.path.join(work, "destiny-icons"))
        run(["git", "-c", "core.autocrlf=false", "apply", os.path.join(HERE, "tim.patch")], cwd=work)
        rename(os.path.join(work, "src", "locale"))
        run(["corepack", "pnpm", "install", "--frozen-lockfile", "--ignore-scripts"], cwd=work, env=env)
        run(["node", os.path.join("node_modules", "@rspack", "cli", "bin", "rspack.js"), "--config", "./config/webpack.ts",
             "--env=pr", "--node-env=production"], cwd=work, env=env)
        shutil.copyfile(os.path.join(work, "LICENSE.md"), os.path.join(work, "dist", "LICENSE.txt"))
        shutil.copyfile(os.path.join(work, "destiny-icons", "LICENSE"), os.path.join(work, "dist", "destiny-icons-LICENSE.txt"))
        licences(work, env, os.path.join(work, "dist", "THIRD-PARTY-LICENSES.txt"))
        publish(os.path.join(work, "dist"), out, os.path.join(work, "src", "images"))
    finally:
        if not args.work:
            shutil.rmtree(work, ignore_errors=True)
    size = sum(os.path.getsize(os.path.join(d, f)) for d, _, files in os.walk(out) for f in files)
    print(f"built {out} ({size / 1e6:.1f} MB)")


if __name__ == "__main__":
    main()
