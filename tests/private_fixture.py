"""Synthetic, non-secret credential fixtures for real compiler privacy tests."""
import json
from pathlib import Path
def write_fixture_credentials(root):
    parent=Path(root)/'firmware-private';parent.mkdir(mode=0o700,exist_ok=True);parent.chmod(0o700)
    path=parent/'devices.json';path.write_text(json.dumps({'schema':1,'devices':{'UsbTestboard':{'username':'admin','password':'A'*32,'ap_password':'B'*32},'Esp12FAdapter':{'username':'admin','password':'C'*32,'ap_password':'D'*32}}}));path.chmod(0o600);return path
