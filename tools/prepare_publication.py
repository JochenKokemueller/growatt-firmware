#!/usr/bin/env python3
"""Export selected committed sources and audit every outgoing Git object."""
import argparse
import base64
import hashlib
import ipaddress
import json
from pathlib import Path, PurePosixPath
import re
import subprocess
import urllib.parse

MANIFEST_PATH = Path(__file__).with_name("publication-files.json")
if MANIFEST_PATH.is_symlink():
    raise ValueError("Invalid publication manifest")
MANIFEST = json.loads(MANIFEST_PATH.read_text())
if (type(MANIFEST) is not dict or set(MANIFEST) != {"schema", "files"}
        or type(MANIFEST["schema"]) is not int or MANIFEST["schema"] != 1
        or type(MANIFEST["files"]) is not list
        or any(type(p) is not str or not p or "\\" in p or "\0" in p or PurePosixPath(p).is_absolute()
               or any(x in ("..", ".git") for x in PurePosixPath(p).parts) for p in MANIFEST["files"])
        or len(set(MANIFEST["files"])) != len(MANIFEST["files"])):
    raise ValueError("Invalid publication manifest")
PUBLIC_FILES = frozenset(MANIFEST["files"])
NETWORKS = tuple(ipaddress.ip_network(x) for x in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16"))
IPV4 = re.compile(rb"(?<![\d.])(?:\d{1,3}\.){3}\d{1,3}(?![\d.])")
MAC = re.compile(rb"(?i)\b(?:[0-9a-f]{2}:){5}[0-9a-f]{2}\b")
HOME = re.compile(rb"(?:/home/|/Users/)[A-Za-z0-9._-]+(?:/|\b)|[A-Za-z]:\\Users\\[A-Za-z0-9._-]+")


def git(root, *args):
    return subprocess.check_output(["git", "-C", str(root), *args], stderr=subprocess.DEVNULL)


def allowed(name):
    return name in PUBLIC_FILES


def entries(root, ref="HEAD"):
    result = []
    for row in git(root, "ls-tree", "-rz", ref).split(b"\0"):
        if row:
            header, name = row.split(b"\t", 1)
            mode, kind, oid = header.decode().split()
            result.append((mode, kind, oid, name.decode("utf-8")))
    return result


def export_tree(source, destination):
    source, destination = Path(source).resolve(), Path(destination).resolve()
    if (not (destination / ".git").is_dir() or (destination / ".git").is_symlink()
            or git(source, "rev-parse", "--path-format=absolute", "--git-common-dir") == git(destination, "rev-parse", "--path-format=absolute", "--git-common-dir")
            or git(source, "status", "--porcelain") or git(destination, "status", "--porcelain")):
        raise ValueError("Export requires clean, independent repositories")
    selected = {}
    for mode, kind, oid, name in entries(source):
        if not allowed(name):
            continue
        data = git(source, "cat-file", "blob", oid)
        if mode not in ("100644", "100755") or kind != "blob" or b"\0" in data:
            raise ValueError("Unexpected source type")
        data.decode("utf-8")
        selected[name] = (mode, data)
    # Validate every destination parent before the first mutation.
    for name in set(selected) | {x[3] for x in entries(destination)}:
        target = destination / name
        if not target.parent.resolve().is_relative_to(destination):
            raise ValueError("Unsafe destination path")
        if any(p.is_symlink() for p in target.parents if p != destination and p.is_relative_to(destination)):
            raise ValueError("Unsafe destination parent")
        if target.is_dir():
            raise ValueError("Unexpected destination directory")
    for mode, kind, oid, name in entries(destination):
        if name not in selected:
            (destination / name).unlink()
    for name, (mode, data) in selected.items():
        target = destination / name
        if target.is_symlink():
            target.unlink()
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data); target.chmod(0o755 if mode == "100755" else 0o644)
    return len(selected)


def variants(values):
    result = set()
    for value in values:
        if type(value) is not str or len(value) < 4:
            raise ValueError("Invalid private audit value")
        result.update(x.encode() for x in (value, json.dumps(value, ensure_ascii=True)[1:-1],
                      value.encode("unicode_escape").decode(), urllib.parse.quote(value, safe=""),
                      base64.b64encode(value.encode()).decode()))
    return result


def categories(data, needles):
    result = set()
    if any(n in data for n in needles):
        result.add("private_value")
    for match in IPV4.finditer(data):
        try:
            address = ipaddress.ip_address(match.group().decode())
            if any(address == network.network_address and data[match.end():].startswith(
                    ("/" + str(network.prefixlen)).encode()) for network in NETWORKS):
                continue
            # The fixed WiFiManager AP address is a public protocol constant.
            if str(address) != "192.168.4.1" and any(address in network for network in NETWORKS):
                result.add("private_ipv4")
        except ValueError:
            pass
    for match in MAC.finditer(data):
        value = match.group().lower()
        if not value.startswith(b"02:00:00:") and value not in (b"00:00:00:00:00:00", b"ff:ff:ff:ff:ff:ff"):
            result.add("device_mac")
    if HOME.search(data):
        result.add("local_user_path")
    try:
        data.decode("utf-8")
        if b"\0" in data:
            result.add("binary")
    except UnicodeDecodeError:
        result.add("binary")
    return result


def audit_range(root, base, values):
    root = Path(root)
    git(root, "merge-base", "--is-ancestor", base, "HEAD")
    needles = variants(values)
    findings, seen = [], set()
    def inspect(data, kind, identity):
        for category in sorted(categories(data, needles)):
            key = (kind, identity, category)
            if key not in seen:
                seen.add(key)
                findings.append({"kind": kind, "id": identity, "category": category})
    # Object enumeration alone loses alternate names of reused blobs. Inspect
    # the complete path/mode mapping of every outgoing commit, including names
    # deleted before HEAD; blob contents can still be deduplicated by OID.
    commits = git(root, "rev-list", base + "..HEAD").decode().splitlines()
    scanned_blobs = set()
    for ref in ["HEAD"] + commits:
        for mode, kind, oid, name in entries(root, ref):
            identity = hashlib.sha256(name.encode()).hexdigest()
            inspect(name.encode(), "path", identity)
            if not allowed(name) or mode not in ("100644", "100755") or kind != "blob":
                key = ("path", identity, "unexpected_file")
                if key not in seen:
                    seen.add(key)
                    findings.append({"kind": "path", "id": identity, "category": "unexpected_file"})
            if kind == "blob" and oid not in scanned_blobs:
                scanned_blobs.add(oid)
                inspect(git(root, "cat-file", "blob", oid), "blob", oid)
    objects = git(root, "rev-list", "--objects", base + "..HEAD").splitlines()
    for row in objects:
        fields = row.split(b" ", 1); oid = fields[0].decode()
        if len(fields) == 2:
            inspect(fields[1], "path", hashlib.sha256(fields[1]).hexdigest())
        kind = git(root, "cat-file", "-t", oid).decode().strip()
        if kind in ("blob", "commit"):
            inspect(git(root, "cat-file", kind, oid), kind, oid)
    return {"head": git(root, "rev-parse", "HEAD").decode().strip(), "objects_checked": len(objects), "findings": findings}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    export = sub.add_parser("export"); export.add_argument("--source", required=True); export.add_argument("--destination", required=True)
    audit = sub.add_parser("audit"); audit.add_argument("--repo", required=True); audit.add_argument("--base", required=True); audit.add_argument("--values-file", type=Path, required=True)
    args = parser.parse_args()
    try:
        if args.command == "export":
            print(json.dumps({"exported_files": export_tree(args.source, args.destination)})); return 0
        path = args.values_file
        if path.is_symlink() or path.stat().st_mode & 0o077 or path.parent.stat().st_mode & 0o077 or path.stat().st_size > 65536:
            raise ValueError()
        data = json.loads(path.read_text())
        if type(data) is not dict or type(data.get("values")) is not list or not data["values"]:
            raise ValueError()
        result = audit_range(args.repo, args.base, data["values"])
        print(json.dumps(result, sort_keys=True)); return int(bool(result["findings"]))
    except (OSError, ValueError, UnicodeError, subprocess.SubprocessError):
        print("FAIL: publication preparation or audit unavailable; no push performed")
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
