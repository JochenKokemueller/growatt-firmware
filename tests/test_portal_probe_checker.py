"""Exercise the checker CLI against a real local HTTP server, without hardware."""
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import subprocess
import sys
import threading
import unittest

ROOT = Path(__file__).resolve().parents[1]
VALID = dict(bench=True, chip_id=0x0E4EA1, uptime_ms=100, a0=2,
             free_heap=13000, max_block=9000, portal_entries=1,
             loop_count=1000, button_triggers=1, trigger_a0_sample=2)


class CheckerTest(unittest.TestCase):
    def run_checker(self, payload):
        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):
                body = json.dumps(payload).encode()
                self.send_response(200)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *args):
                pass

        with HTTPServer(("127.0.0.1", 0), Handler) as server:
            thread = threading.Thread(target=server.serve_forever)
            thread.start()
            try:
                return subprocess.run([
                    sys.executable, str(ROOT / "diagnostics/check_portal_probe.py"),
                    "--url", f"http://127.0.0.1:{server.server_port}",
                ], text=True, capture_output=True)
            finally:
                server.shutdown()
                thread.join()

    def test_extra_fields_never_reach_stdout(self):
        response = self.run_checker(dict(VALID, password="SYNTHETIC_SECRET_SENTINEL"))
        self.assertNotIn("SYNTHETIC_SECRET_SENTINEL", response.stdout + response.stderr)
        self.assertEqual(response.returncode, 1)

    def test_exact_numeric_schema_passes(self):
        response = self.run_checker(VALID)
        self.assertEqual(response.returncode, 0, response.stdout + response.stderr)
        self.assertEqual(json.loads(response.stdout.splitlines()[0]), VALID)

    def test_bad_shapes_types_and_ranges_fail_cleanly(self):
        for payload in [[], dict(VALID, free_heap=True), dict(VALID, loop_count=-1),
                        dict(VALID, trigger_a0_sample=1024),
                        {k: v for k, v in VALID.items() if k != "a0"}]:
            with self.subTest(payload=payload):
                response = self.run_checker(payload)
                self.assertEqual(response.returncode, 1)
                self.assertNotIn("Traceback", response.stderr)


if __name__ == "__main__":
    unittest.main()
