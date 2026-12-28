#!/usr/bin/env python3
"""Build an explicitly enabled private probe, preserving profile and source inputs."""
import argparse
import configparser
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
if __package__ in (None,''):
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]))

ROOT=Path(__file__).resolve().parents[1]
PROFILES=('UsbTestboard','Esp12FAdapter')
def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def public_library_hashes(root):
    source=root/'lib'
    paths=list(source.rglob('*'))
    if not source.is_dir() or any(p.is_symlink() for p in paths):raise ValueError('Invalid project libraries')
    return {str(p.relative_to(source)):digest(p) for p in paths if p.is_file()}
def copy_public_libraries(root,destination):
    before=public_library_hashes(root)
    shutil.copytree(root/'lib',destination);destination.chmod(0o700)
    for path in destination.rglob('*'):path.chmod(0o700 if path.is_dir() else 0o600)
    actual={str(p.relative_to(destination)):digest(p) for p in destination.rglob('*') if p.is_file()}
    if actual!=before:raise RuntimeError('Project libraries changed during copy')
    return actual
def make_configuration(root,profile,build_id,destination):
    if profile not in PROFILES or not re.fullmatch(r'[A-Za-z0-9._-]{1,64}',build_id):
        raise ValueError('Invalid diagnostic profile or build identifier')
    config=configparser.ConfigParser(interpolation=None);config.read(root/'platformio.ini')
    section=config['env:'+profile]
    section['build_flags']+='\n-DADAPTER_DIAGNOSTICS=1\n'+r'-DADAPTER_BUILD_ID=\"'+build_id+r'\"'
    with destination.open('w') as stream:config.write(stream)
    destination.chmod(0o600)
def main(argv=None):
    parser=argparse.ArgumentParser();parser.add_argument('--profile',required=True,choices=PROFILES);parser.add_argument('--build-id',required=True)
    parser.add_argument('--credentials-file',type=Path,required=True)
    args=parser.parse_args(argv)
    if not re.fullmatch(r'[A-Za-z0-9._-]{1,64}',args.build_id):
        print('FAIL: invalid build identifier');return 1
    os.umask(0o077)
    try:
        top=Path(subprocess.check_output(['git','rev-parse','--show-toplevel'],cwd=ROOT,text=True,stderr=subprocess.DEVNULL).strip())
        dirty=subprocess.check_output(['git','status','--porcelain','--untracked-files=normal'],cwd=ROOT,text=True)
        if top.resolve()!=ROOT.resolve() or dirty:
            print('FAIL: diagnostic release requires a clean committed source tree');return 1
        commit=subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT,text=True).strip()
        credentials=None
        if args.credentials_file:
            from diagnostics.admin_client import load_credentials
            credentials=load_credentials(args.credentials_file,args.profile)
        source=ROOT/'SRC/ShineWiFi-ModBus'
        before={str(p.relative_to(source)):digest(p) for p in source.rglob('*') if p.is_file()}
        parent=ROOT/'firmware-private';parent.mkdir(mode=0o700,exist_ok=True);parent.chmod(0o700)
        private=parent/('adapter-probe-'+args.profile+'-'+args.build_id);private.mkdir(mode=0o700)
        copied=private/'src';shutil.copytree(source,copied);copied.chmod(0o700)
        library_hashes=copy_public_libraries(ROOT,private/'lib')
        if credentials:
            from diagnostics.build_secure_adapter import derive_configuration
            (copied/'Config.h').write_bytes(derive_configuration((copied/'Config.h').read_bytes(),credentials))
        for path in copied.rglob('*'):path.chmod(0o700 if path.is_dir() else 0o600)
        config=private/'platformio.ini';make_configuration(ROOT,args.profile,args.build_id,config)
        build=ROOT/'.pio'/('build-adapter-'+args.profile+'-'+args.build_id);build.mkdir(mode=0o700)
        env=dict(os.environ,PLATFORMIO_CORE_DIR=str(ROOT/'.platformio'),PLATFORMIO_SRC_DIR=str(copied),PLATFORMIO_LIB_DIR=str(private/'lib'),PLATFORMIO_BUILD_DIR=str(build))
        # An inherited override must not replace the per-profile diagnostic flags.
        env.pop('PLATFORMIO_BUILD_FLAGS',None)
        raw=private/'compiler-private.log'
        with raw.open('w') as stream:
            raw.chmod(0o600)
            result=subprocess.run([str(ROOT/'.venv/bin/pio'),'run','--project-dir',str(ROOT),'--project-conf',str(config),'-e',args.profile],cwd=ROOT,env=env,stdout=stream,stderr=subprocess.STDOUT)
        after={str(p.relative_to(source)):digest(p) for p in source.rglob('*') if p.is_file()}
        if before!=after:raise RuntimeError('Source inputs changed during build')
        if library_hashes!=public_library_hashes(ROOT):raise RuntimeError('Project libraries changed during build')
        meta={'exit_code':result.returncode,'profile':args.profile,'build_id':args.build_id,'source_commit':commit,'production_sources_unchanged':True,'compiled_source_sha256':{str(p.relative_to(copied)):digest(p) for p in copied.rglob('*') if p.is_file()},'config_sha256':digest(config)}
        meta['compiled_library_sha256']=library_hashes
        if credentials:
            meta['compiled_source_sha256'].pop('Config.h',None)
            meta['private_credentials_applied']=True
            meta['debug_listeners_disabled']=True
        if result.returncode==0:
            image=build/args.profile/'firmware.bin';image.chmod(0o600)
            delivered=private/'firmware.bin';shutil.copyfile(image,delivered);delivered.chmod(0o600)
            meta.update(image=str(delivered.relative_to(ROOT)),bytes=delivered.stat().st_size,sha256=digest(delivered))
        for path in build.rglob('*'):path.chmod(0o700 if path.is_dir() else 0o600)
        summary=private/'build.json';summary.write_text(json.dumps(meta,indent=2)+'\n');summary.chmod(0o600)
        print(json.dumps(meta,indent=2))
        return result.returncode
    except (OSError,ValueError,RuntimeError,subprocess.SubprocessError) as error:
        print('FAIL: diagnostic build preparation failed:',type(error).__name__);return 1
if __name__=='__main__':raise SystemExit(main())
