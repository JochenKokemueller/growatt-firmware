"""Publication checks run against real Git histories, never a remote service."""
import base64
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

from tools.prepare_publication import audit_range, export_tree, allowed, categories


def git(root, *args):
    return subprocess.check_output(["git", "-C", str(root), *args], stderr=subprocess.DEVNULL)


def init(path):
    path.mkdir(); git(path, "init", "-q")
    git(path, "config", "user.name", "Publication test")
    git(path, "config", "user.email", "test@example.invalid")
    (path / "README.md").write_text("Public base\n")
    commit(path)
    return path


def commit(root, message="Public change"):
    git(root, "add", "--all"); git(root, "commit", "-qm", message)
    return git(root, "rev-parse", "HEAD").decode().strip()


class PublicationTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(); self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.repo = init(self.root / "repo")
        self.base = git(self.repo, "rev-parse", "HEAD").decode().strip()

    def test_export_excludes_internal_documents_and_archives(self):
        for name in ["MEMORY.md", "AGENTS.md", "docs/handover/reference/source.bundle", "firmware-private/secret.json"]:
            path = self.repo / name; path.parent.mkdir(parents=True, exist_ok=True); path.write_text("private")
        (self.repo / "diagnostics").mkdir(); (self.repo / "diagnostics/battery_mode.py").write_text("print('public')\n")
        commit(self.repo)
        destination = init(self.root / "destination")
        export_tree(self.repo, destination)
        self.assertTrue((destination / "diagnostics/battery_mode.py").exists())
        self.assertFalse((destination / "MEMORY.md").exists())
        self.assertFalse((destination / "docs/handover").exists())
        self.assertFalse((destination / "firmware-private").exists())
        self.assertNotEqual(git(self.repo, "rev-parse", "--git-common-dir"), b"" )
        self.assertEqual(git(destination, "rev-list", "--count", "HEAD").strip(), b"1")

    def test_export_refuses_symlink_and_binary_under_selected_path(self):
        (self.repo / "diagnostics").mkdir()
        link = self.repo / "diagnostics/admin_client.py"; link.symlink_to(self.root / "outside")
        commit(self.repo); destination = init(self.root / "destination")
        with self.assertRaises(ValueError): export_tree(self.repo, destination)
        link.unlink(); link.write_bytes(b"\0binary"); commit(self.repo)
        with self.assertRaises(ValueError): export_tree(self.repo, destination)
        self.assertEqual((destination / "README.md").read_text(), "Public base\n")

    def test_private_values_are_found_in_deleted_parent_blob_and_commit_message(self):
        needle = "synthetic-private-marker"
        (self.repo / "README.md").write_text(needle)
        commit(self.repo, "Public update")
        (self.repo / "README.md").write_text("clean\n"); commit(self.repo, needle)
        result = audit_range(self.repo, self.base, [needle])
        self.assertTrue(result["findings"])
        self.assertTrue(any(x["kind"] == "commit" for x in result["findings"]))
        self.assertTrue(any(x["kind"] == "blob" for x in result["findings"]))
        self.assertNotIn(needle, json.dumps(result))

    def test_encoded_secret_private_ip_mac_serial_and_path_are_found(self):
        needle = 'synthetic-"secret\\value'
        cases = [base64.b64encode(needle.encode()).decode(), json.dumps(needle)[1:-1],
                 "".join(["192", ".168", ".99", ".12"]),
                 ":".join(["aa", "bb", "cc", "dd", "ee", "ff"]),
                 "/".join(["", "home", "private-user", "settings"])]
        for value in cases:
            (self.repo / "README.md").write_text(value); commit(self.repo)
            result = audit_range(self.repo, self.base, [needle])
            self.assertTrue(result["findings"], value)
            self.assertNotIn(value, json.dumps(result))

    def test_private_filename_is_rejected_without_echoing_name(self):
        needle = "synthetic-name-marker"
        (self.repo / (needle + ".txt")).write_text("clean"); commit(self.repo)
        result = audit_range(self.repo, self.base, [needle])
        self.assertTrue(result["findings"])
        self.assertNotIn(needle, json.dumps(result))

    def test_synthetic_examples_and_public_ap_constant_are_allowed(self):
        (self.repo / "README.md").write_text("http://192.0.2.10 02:00:00:00:00:01 127.0.0.1 192.168.4.1")
        commit(self.repo)
        self.assertEqual(audit_range(self.repo, self.base, ["absent-private-marker"])["findings"], [])

    def test_selected_repository_inputs_have_no_literal_private_network_data(self):
        root = Path(__file__).resolve().parents[1]
        for name in git(root, "ls-files", "-z").split(b"\0"):
            if name and allowed(name.decode()):
                self.assertEqual(categories((root / name.decode()).read_bytes(), set()), set(), name.decode())

    def test_standard_cidr_definitions_are_public_but_host_addresses_are_private(self):
        self.assertEqual(categories(b"10.0.0.0/8 172.16.0.0/12 192.168.0.0/16", set()), set())
        self.assertIn("private_ipv4", categories("".join(["10", ".0.0.0"]).encode(), set()))

    def test_deleted_forbidden_parent_file_is_rejected(self):
        p = self.repo / "AGENTS.md"; p.write_text("public-looking text"); commit(self.repo)
        p.unlink(); commit(self.repo)
        self.assertTrue(audit_range(self.repo, self.base, ["absent-private-marker"])["findings"])

    def test_deleted_private_filename_on_reused_base_blob_is_rejected(self):
        (self.repo / "tests").mkdir()
        p = self.repo / "tests/PRIVATE_FILENAME_SENTINEL.py"
        p.write_bytes((self.repo / "README.md").read_bytes()); commit(self.repo)
        p.unlink(); commit(self.repo)
        findings = audit_range(self.repo, self.base, ["PRIVATE_FILENAME_SENTINEL"])["findings"]
        self.assertTrue(findings)
        self.assertTrue(any(f["kind"] == "path" for f in findings))

    def test_unlisted_logs_and_nested_internal_files_are_excluded(self):
        for name in ["diagnostics/session.log", "tests/device-capture.json", "tests/nested/MEMORY.md"]:
            self.assertFalse(allowed(name), name)
