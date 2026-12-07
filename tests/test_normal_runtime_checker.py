"""Check status rejection at the real CLI/HTTP boundary without hardware."""
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import subprocess
import sys
import threading
import tempfile
import unittest
from test_device_targets import inventory

ROOT = Path(__file__).resolve().parents[1]
MAC = "02:00:00:00:00:02"


class NormalRuntimeCheckerTest(unittest.TestCase):
    def first_result(self, payload, content_type="application/json"):
        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):
                body = (json.dumps(payload).encode() if self.path == "/status"
                        else b"<html><a href='./uistatus'>UI Json</a></html>")
                self.send_response(200)
                self.send_header("Content-Type", content_type if self.path == "/status" else "text/html")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *args):
                pass

        with HTTPServer(("127.0.0.1", 0), Handler) as server, tempfile.TemporaryDirectory() as directory:
            data = inventory()
            data["devices"]["UsbTestboard"]["url"] = f"http://127.0.0.1:{server.server_port}"
            config = Path(directory) / "targets.json"
            config.write_text(json.dumps(data)); config.chmod(0o600)
            thread = threading.Thread(target=server.serve_forever)
            thread.start()
            process = subprocess.Popen([
                sys.executable, str(ROOT / "diagnostics/check_normal_runtime.py"),
                "--config", str(config), "--duration", "150",
            ], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            try:
                line = process.stdout.readline().strip()
                code = process.wait(timeout=2) if line.startswith("FAIL:") else None
                return line, code
            finally:
                if process.poll() is None:
                    process.terminate()
                process.communicate(timeout=2)
                server.shutdown()
                thread.join()

    def test_missing_or_noninteger_counter_is_rejected(self):
        for payload in [{"Mac": MAC}, {"Mac": MAC, "Cnt": True}, {"Mac": MAC, "Cnt": -1}]:
            with self.subTest(payload=payload):
                line, code = self.first_result(payload)
                self.assertEqual(code, 1, line)

    def test_non_json_mime_is_rejected(self):
        line, code = self.first_result({"Mac": MAC, "Cnt": 0}, "text/plain")
        self.assertEqual(code, 1, line)

    def test_different_device_is_rejected(self):
        line, code = self.first_result({"Mac": "02:00:00:00:00:01", "Cnt": 0})
        self.assertEqual(code, 1, line)

    def test_valid_status_starts_sampling(self):
        line, _ = self.first_result({"Mac": MAC, "Cnt": 0})
        self.assertIs(json.loads(line)["normal_page"], True)


if __name__ == "__main__":
    unittest.main()
