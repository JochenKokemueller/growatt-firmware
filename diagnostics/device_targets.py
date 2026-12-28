"""Load private, explicit production and disconnected-spare device bindings."""
import json
from pathlib import Path
import re
import stat
import urllib.parse

from diagnostics.check_adapter_probe import unique_object, MAC, ID

PROFILES = ("UsbTestboard", "Esp12FAdapter")


def load_targets(path):
    """Return validated inventory; errors never include configuration values."""
    try:
        path = Path(path).absolute()
        mode = path.stat()
        if (path.is_symlink() or not stat.S_ISREG(mode.st_mode)
                or mode.st_mode & 0o077 or path.parent.stat().st_mode & 0o077
                or mode.st_size > 16384):
            raise ValueError()
        data = json.loads(path.read_text(), object_pairs_hook=unique_object)
        if (type(data) is not dict or set(data) != {"schema", "credentials_file", "devices"}
                or type(data["schema"]) is not int or data["schema"] != 1
                or type(data["credentials_file"]) is not str or not data["credentials_file"]
                or type(data["devices"]) is not dict or set(data["devices"]) != set(PROFILES)):
            raise ValueError()
        urls, macs = set(), set()
        for profile in PROFILES:
            entry = data["devices"][profile]
            if (type(entry) is not dict or set(entry) != {"url", "mac", "build_id"}
                    or any(type(v) is not str for v in entry.values())
                    or not MAC.fullmatch(entry["mac"]) or not ID.fullmatch(entry["build_id"])
                    or not entry["build_id"].startswith("secure-")
                    or not entry["build_id"].endswith("-usb" if profile == "UsbTestboard" else "-produktiv")):
                raise ValueError()
            url = urllib.parse.urlsplit(entry["url"])
            if (url.scheme not in ("http", "https") or not url.hostname or url.username or url.password
                    or url.path not in ("", "/") or url.query or url.fragment
                    or re.search(r"[\s\x00-\x1f\x7f]", entry["url"])):
                raise ValueError()
            port = url.port or (443 if url.scheme == "https" else 80)
            key = (url.hostname.lower(), port)
            if not 1 <= port <= 65535 or key in urls or entry["mac"].lower() in macs:
                raise ValueError()
            urls.add(key); macs.add(entry["mac"].lower())
        credentials = Path(data["credentials_file"])
        data["credentials_file"] = credentials if credentials.is_absolute() else path.parent / credentials
        # This role anchor lives with the credentials, independently of editable
        # connection targets. Never bootstrap it from the supplied URL/MAC pairs.
        anchor = data["credentials_file"].with_name("device-identities.json")
        anchor_mode = anchor.stat()
        if (anchor.is_symlink() or not stat.S_ISREG(anchor_mode.st_mode)
                or anchor_mode.st_mode & 0o077 or anchor.parent.stat().st_mode & 0o077
                or anchor_mode.st_size > 16384):
            raise ValueError()
        identities = json.loads(anchor.read_text(), object_pairs_hook=unique_object)
        if (type(identities) is not dict or set(identities) != {"schema", "devices"}
                or type(identities["schema"]) is not int or identities["schema"] != 1
                or type(identities["devices"]) is not dict or set(identities["devices"]) != set(PROFILES)):
            raise ValueError()
        for profile in PROFILES:
            mac = identities["devices"][profile]
            if type(mac) is not str or not MAC.fullmatch(mac) or mac.lower() != data["devices"][profile]["mac"].lower():
                raise ValueError()
        return data
    except (OSError, ValueError, TypeError, KeyError):
        raise ValueError("Invalid private device inventory") from None
