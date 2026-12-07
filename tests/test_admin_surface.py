"""Check credential-bearing fallback markup and forbidden UART diagnostics.

These are source/HTML checks, not a radio, UART or browser device acceptance.
"""
import re
import unittest
from html.parser import HTMLParser
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]/'SRC/ShineWiFi-ModBus'

class Forms(HTMLParser):
 def __init__(self):super().__init__();self.forms=[]
 def handle_starttag(self,tag,attrs):
  if tag=='form':self.forms.append(dict(attrs))

class AdminSurfaceTests(unittest.TestCase):
 def test_portal_native_submission_cannot_put_secrets_in_query(self):
  source=(ROOT/'SecurePortal.cpp').read_text()
  # Read the actual constant C++ markup, including escaped quotes.
  markup=source.replace('\\"','"');forms=Forms()
  for form in re.findall(r'<form\b[^>]*>',markup):forms.feed(form)
  self.assertEqual({f['action'] for f in forms.forms},{'/paramsave','/wifisave'})
  for form in forms.forms:self.assertEqual(form.get('method','get').lower(),'post',form['action'])

 def test_runtime_cannot_dump_wifi_credentials_to_shared_uart(self):
  # SDK printDiag emits the station passphrase, independent of debug flags.
  for path in ROOT.iterdir():
   if path.suffix in ('.h','.cpp','.ino') and path.name not in ('Config.h',):
    self.assertIsNone(re.search(r'\bWiFi\s*\.\s*printDiag\s*\(',path.read_text()),path.name)

if __name__=='__main__':unittest.main()
