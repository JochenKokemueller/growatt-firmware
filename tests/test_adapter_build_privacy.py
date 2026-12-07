"""Check build configuration and force a real private compiler failure."""
import configparser
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from private_fixture import write_fixture_credentials
ROOT=Path(__file__).resolve().parents[1]
class ConfigurationTests(unittest.TestCase):
    def test_existing_flags_and_sources_are_preserved(self):
        spec=importlib.util.spec_from_file_location('adapter_builder',ROOT/'diagnostics/build_adapter_probe.py')
        module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
        before=(ROOT/'platformio.ini').read_bytes()
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/'probe.ini'
            module.make_configuration(ROOT,'Esp12FAdapter','diag-test',path)
            original=configparser.ConfigParser(interpolation=None);original.read(ROOT/'platformio.ini')
            generated=configparser.ConfigParser(interpolation=None);generated.read(path)
            flags=generated['env:Esp12FAdapter']['build_flags']
            self.assertTrue(flags.startswith(original['env:Esp12FAdapter']['build_flags']+'\n'))
            self.assertIn('-DADAPTER_DIAGNOSTICS=1',flags)
            self.assertIn('-D ENABLE_AP_BUTTON=0',flags)
            self.assertEqual(generated['env:ShineWifiX']['build_flags'],original['env:ShineWifiX']['build_flags'])
            with self.assertRaises(ValueError):module.make_configuration(ROOT,'Esp12FAdapter','bad"id',path)
        self.assertEqual((ROOT/'platformio.ini').read_bytes(),before)
def compiler_privacy():
    with tempfile.TemporaryDirectory(prefix='adapter-privacy-',dir=ROOT/'.build-logs') as folder:
        fixture=Path(folder)
        shutil.copytree(ROOT/'diagnostics',fixture/'diagnostics')
        shutil.copytree(ROOT/'lib',fixture/'lib')
        shutil.copytree(ROOT/'SRC',fixture/'SRC',ignore=shutil.ignore_patterns('Config.h'))
        config=fixture/'SRC/ShineWiFi-ModBus/Config.h'
        config.write_bytes((ROOT/'SRC/ShineWiFi-ModBus/Config.h.example').read_bytes())
        with config.open('a') as f:f.write('\n#define SYNTHETIC_PASSWORD "prefix\\"SYNTHETIC_SUFFIX"\n#error "prefix\\"SYNTHETIC_SUFFIX"\n#error "xy"\n')
        shutil.copyfile(ROOT/'platformio.ini',fixture/'platformio.ini')
        for name in ['.venv','.platformio']:(fixture/name).symlink_to(ROOT/name,target_is_directory=True)
        (fixture/'.pio').mkdir();(fixture/'.pio/libdeps').symlink_to(ROOT/'.pio/libdeps',target_is_directory=True)
        (fixture/'.gitignore').write_text('.venv/\n.platformio/\n.pio/\nfirmware-private/\n.build-logs/\n__pycache__/\nSRC/ShineWiFi-ModBus/Config.h\n')
        subprocess.run(['git','init','-q',str(fixture)],check=True)
        subprocess.run(['git','-C',str(fixture),'add','.'],check=True)
        subprocess.run(['git','-C',str(fixture),'-c','user.name=Build Test','-c','user.email=build-test@example.invalid','commit','-qm','Synthetische Buildprüfung'],check=True)
        credentials=write_fixture_credentials(fixture)
        r=subprocess.run([sys.executable,str(fixture/'diagnostics/build_adapter_probe.py'),'--profile','UsbTestboard','--build-id','privacy-test','--credentials-file',str(credentials)],capture_output=True,text=True)
        assert r.returncode!=0,'Synthetic compiler errors must fail build'
        summary=fixture/'firmware-private/adapter-probe-UsbTestboard-privacy-test/build.json'
        assert summary.exists(), 'A real compiler invocation must produce a summary'
        meta=json.loads(summary.read_text());assert meta['exit_code']!=0
        raw=summary.parent/'compiler-private.log'
        assert 'SYNTHETIC_SUFFIX' in raw.read_text(),'Compiler evidence missing'
        public=r.stdout+r.stderr+summary.read_text()
        assert 'SYNTHETIC_SUFFIX' not in public and '#error "xy"' not in public,'Private literal leaked'
        assert raw.stat().st_mode & 0o077==0
        assert raw.parent.stat().st_mode & 0o077==0
    print('PASS: real adapter compiler failure keeps escaped and short credentials private')
if __name__=='__main__':
    result=unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(ConfigurationTests))
    if not result.wasSuccessful():raise SystemExit(1)
    compiler_privacy()
