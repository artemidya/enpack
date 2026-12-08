#!/usr/bin/env python3
"""Package Bleeds fix for Duplicate ABI + BPP-correct pixel copy (test)."""
import contextlib, hashlib, io, json, zipfile
from pathlib import Path
import pefile
from test_bleeds_duplicate_abi import check
from test_raster_emulated import BleedsHost

ROOT=Path(__file__).resolve().parents[1]
def sha(b): return hashlib.sha256(b).hexdigest()

def main():
    old=ROOT/'deliverables/Bleedsx64.cpg'
    cand=ROOT/'build/bleeds-fix/Bleedsx64.cpg'
    assert sha(old.read_bytes())=='1b9a93b288b0167f086a636dbc8c9dfab149c7d735cfa468912e3176ee4f82d2'
    pe=pefile.PE(str(cand))
    assert pe.FILE_HEADER.Machine==0x8664
    assert pe.OPTIONAL_HEADER.CheckSum==pe.generate_checksum()
    assert [s.name for s in pe.DIRECTORY_ENTRY_EXPORT.symbols]==[b'AttachPlugin']
    dup=check(old, cand)
    log=io.StringIO()
    with contextlib.redirect_stdout(log):
        for sc in ['ok','cpu','register','advise','empty','selection-failure','selection-null']:
            BleedsHost(cand, sc).run()
    asm=(ROOT/'src/bleeds/x64/Bleedsx64.asm').read_text('cp1251')
    assert 'cominvk Shape,Duplicate,float 0.0,float 0.0,tmp' in asm
    assert asm.count('cmp     ebp,4')>=1 and asm.count('cmp     r12d,4')>=1
    assert 'and     eax,ebx' not in asm[asm.index('proc GetImageData'):asm.index("include 'Lifecycle27.inc'")]
    import subprocess, sys
    subprocess.check_call([sys.executable, str(ROOT/'tools/verify_bleeds_image_io_fix.py')])
    files={}
    files['Addons/Bleedsx64.cpg']=cand.read_bytes()
    files['README-RU.md']=(ROOT/'docs/BLEEDS-FIX-RU.md').read_bytes()
    files['LICENSE']=(ROOT/'vendor/Bleeds/LICENSE').read_bytes()
    files['tests/bleeds-duplicate-abi-test.json']=(json.dumps(dup, indent=2)+'\n').encode()
    files['tests/startup-tests.txt']=log.getvalue().encode()
    import struct
    for probe_name in ['/tmp/probe_new.cpg','build/bleeds-fix-old/probe.cpg']:
        probe=Path(probe_name)
        if not probe.exists(): continue
        pe2=pefile.PE(str(probe))
        img=pe2.get_memory_mapped_image()
        if b'B27_IO_SYMBOLS_V1' in img:
            idx=img.index(b'B27_IO_SYMBOLS_V1')
            vals=struct.unpack_from('<6Q', img, idx+17)
            files[f'tests/{Path(probe_name).stem}-addrs.json']=(json.dumps(dict(zip(['GetImageData','SetImageData','DialogFunc','ImageWidth','ImageHeight','BleedsWidth'], vals)), indent=2)+'\n').encode()
    with zipfile.ZipFile(ROOT/'deliverables/Raster-Addons-27.zip') as base:
        for rel in ['Resources.inc','icon.ico','x64/CorelDraw.inc','x64/Lifecycle27.inc']:
            data=(ROOT/'src/bleeds'/rel).read_bytes()
            assert data==base.read('sources/adapted/bleeds/'+rel), rel
            files[f'sources/bleeds/{rel}']=data
        old_asm=(ROOT/'vendor/Bleeds/x64/Bleedsx64.asm').read_text('cp1251')
        new_asm=(ROOT/'src/bleeds/x64/Bleedsx64.asm').read_text('cp1251')
        norm=new_asm.replace('cominvk Shape,Duplicate,float 0.0,float 0.0,tmp','cominvk Shape,Duplicate,0.0,0.0,tmp',1)
        assert old_asm[old_asm.index('proc DialogFunc'):old_asm.index('QueryInterface:')]==norm[norm.index('proc DialogFunc'):norm.index("include 'Lifecycle27.inc'")]
        files['sources/bleeds/x64/Bleedsx64.asm']=(ROOT/'src/bleeds/x64/Bleedsx64.asm').read_bytes()
    manifest={
        'target':'CorelDRAW Technical Suite 27.2 x64',
        'label':'Duplicate ABI + BPP-correct pixel copy (test, not production certification)',
        'runtime_coreldraw_tested':False,'new_native_windows_tested':False,
        'changes':[
            'Pass Duplicate OffsetX/OffsetY doubles in XMM1/XMM2',
            'Byte-accurate GetImageData/SetImageData for BPP 1/2/3/4 (old dword RMW faulted)'
        ],
        'baseline_sha256':sha(old.read_bytes()),'binary_sha256':sha(cand.read_bytes()),
        'toolchain':'FASM 1.73.35, pinned bootstrap-fasm.sh, -m 131072',
        'checks':{'duplicate_abi_seeds':4,'startup_emulated_scenarios':7,'image_io_bpp_tested':[1,2,3,4]},
        'sha256':{n:sha(b) for n,b in files.items()},
    }
    files['manifest.json']=(json.dumps(manifest, ensure_ascii=False, indent=2)+'\n').encode()
    files['SHA256SUMS.txt']=''.join(f'{sha(b)}  {n}\n' for n,b in sorted(files.items())).encode()
    out=ROOT/'deliverables/Bleeds-27-Fix-test.zip'
    with zipfile.ZipFile(out,'w',compression=zipfile.ZIP_DEFLATED) as z:
        for name,data in files.items():
            zi=zipfile.ZipInfo(name,(2026,10,14,0,0,0))
            zi.compress_type=zipfile.ZIP_DEFLATED
            z.writestr(zi,data)
    with zipfile.ZipFile(out) as z:
        assert z.testzip() is None
        assert [n for n in z.namelist() if n.endswith(('.cpg','.cdws','.8bf'))]==['Addons/Bleedsx64.cpg']
        for line in z.read('SHA256SUMS.txt').decode().splitlines():
            d,name=line.split('  ',1)
            assert sha(z.read(name))==d
    (ROOT/'deliverables/BLEEDS-FIX-SHA256SUMS.txt').write_text(f'{sha(out.read_bytes())}  {out.name}\n')
    (ROOT/'docs/bleeds-fix-manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2)+'\n')
    print(log.getvalue(),end='')
    print(out.name, out.stat().st_size, sha(out.read_bytes()))

if __name__=='__main__':
    main()
