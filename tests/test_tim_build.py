# SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/tim/build.py leaves the game's pictures and signs out of what it publishes, also inside scripts and styles."""
import base64
import importlib.util
import tempfile
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location("tim_build", Path(__file__).parents[1] / "tools" / "tim" / "build.py")
build = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build)


class TimBuild(unittest.TestCase):
    def test_no_text_names_the_publishers_site(self):
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp, "ja.json")
            file.write_text('{"UnknownError": "Bungie.netからのメッセージ: {{message}}", "Slow": "これはDIMではなくBungie.NET", "BungieService": "x"}', encoding="utf-8")
            build.rename(tmp)
            self.assertEqual(file.read_text(encoding="utf-8"),
                             '{"UnknownError": "{{message}}", "Slow": "これはTIMではなくProject Tiger", "BungieService": "x"}')

    def test_no_picture_is_published(self):
        with tempfile.TemporaryDirectory() as tmp:
            dist, out = Path(tmp, "dist"), Path(tmp, "out")
            (dist / "static").mkdir(parents=True)
            (dist / "LICENSE.txt").write_text("MIT")
            for name in ("a.png", "b.apng", "c.jpg", "d.ico"):
                (dist / "static" / name).write_bytes(b"picture")
            (dist / "static" / "DestinySymbols-07.woff2").write_bytes(b"font")
            images = Path(tmp, "images")
            images.mkdir()
            for name in (*build.OWN_PICTURES, build.INFUSE):
                (images / name).write_bytes(name.encode())
            own, infuse = (f"data:image/png;base64,{base64.b64encode(n.encode()).decode()}" for n in ("close.png", build.INFUSE))
            (dist / "static" / "main.css").write_text(
                "@font-face{font-family:Destiny Symbols;src:url(DestinySymbols-07.woff2)}@font-face{font-family:x}"
                "a{b:url(data:image/png;base64,iVBORw0+/=);c:url(data:image/svg+xml;base64,PHN2Zz4=)}" f"d{{e:url({own});f:url({infuse})}}")
            (dist / "main.js").write_text('x="data:image/jpeg;base64,/9j/4AA="')
            build.publish(str(dist), str(out), str(images))
            self.assertEqual(sorted(p.name for p in out.rglob("*") if p.is_file()), ["LICENSE.txt", "main.css", "main.js"])
            self.assertEqual((out / "static" / "main.css").read_text(), "@font-face{font-family:x}"
                             f"a{{b:url({build.EMPTY_PICTURE});c:url(data:image/svg+xml;base64,PHN2Zz4=)}}d{{e:url({own});f:url({build.ARROW})}}")
            self.assertEqual((out / "main.js").read_text(), f'x="{build.EMPTY_PICTURE}"')


if __name__ == "__main__":
    unittest.main()
