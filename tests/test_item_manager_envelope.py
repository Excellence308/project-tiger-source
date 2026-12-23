# SPDX-License-Identifier: GPL-2.0-or-later
"""The hosted JSON envelope, exercised in memory without a socket, store or subprocess."""
import importlib.util
import io
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

ROOT = Path(__file__).resolve().parents[1]


class HostedPostEnvelope(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, {
            "D1_ITEMS_HOSTED": "1", "D1_ITEM_MANAGER_DATA": tmp,
        }, clear=True), patch.object(sys, "path", sys.path.copy()), patch.object(sys, "dont_write_bytecode", True), patch.dict(sys.modules):
            spec = importlib.util.spec_from_file_location("item_envelope_fixture", ROOT / "tools/item_manager/item_manager.py")
            cls.module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(cls.module)

    def request(self, content_type, length, data):
        handler = Mock(spec=self.module.Handler)
        handler.path = "/fixture"
        handler.headers = {"Content-Type": content_type, "Content-Length": length}
        handler.rfile = io.BytesIO(data)
        handler._local.return_value = handler._origin_ok.return_value = True
        handler._route.return_value = {"ok": True}
        self.module.Handler.do_POST(handler)
        handler._fail.assert_not_called()
        return handler

    def test_only_valid_json_envelope_reaches_route(self):
        body = b'{"quantity":1}'
        for _ in range(2):
            h = self.request("application/json; charset=utf-8", str(len(body)), body)
            h._route.assert_called_once_with({"quantity": 1})
            h._send.assert_called_once_with(200, {"ok": True})
        for mime, length, data, expected in (
            ("text/plain", "2", b"{}", 415),
            ("application/json", "not-a-number", b"{}", 400),
            ("application/json", "1", b"{", 400),
            ("application/json", str(self.module.MAX_BODY + 1), b"", 413),
        ):
            with self.subTest(mime=mime, length=length):
                h = self.request(mime, length, data)
                h._route.assert_not_called()
                response = h._refuse if expected == 415 else h._send
                self.assertEqual(response.call_count, 1)
                self.assertEqual(response.call_args.args[0], expected)


if __name__ == "__main__":
    unittest.main()
