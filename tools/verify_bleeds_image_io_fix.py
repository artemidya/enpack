#!/usr/bin/env python3
"""Verify old Bleeds pixel-copy faults for 1/3-bpp and new fixed passes for all."""
import struct
from pathlib import Path
import pefile
from unicorn import UcError, UC_HOOK_MEM_INVALID
from unicorn.x86_const import UC_X86_REG_RIP
from test_raster_emulated import BleedsHost

class ImageIOHost(BleedsHost):
    def __init__(self, binary, addrs, direction, bpp):
        super().__init__(binary, 'image-io')
        self.direction, self.bpp = direction, bpp
        self.W = self.H = 4
        self.stride = self.W * bpp
        self.bytes = self.stride * self.H
        for name, iface in [('image','IVGImage'),('tiles','IVGImageTiles'),('tile','IVGImageTile')]:
            self.objects[name]=self.object(name, iface)
        self.refcounts['image']=1
        self.uc.mem_map(0x50000000, 0x1000)
        self.pv = 0x50001000 - self.bytes
        self.uc.mem_write(self.pv, b'\xFF'*self.bytes)
        self.arr=self.alloc(32)
        self.uc.mem_write(self.arr, struct.pack('<HHII4xQII',1,0,1,0,self.pv,self.bytes,0))
        self.buf=self.alloc(4096)
        self.uc.mem_write(self.buf, b'\xCC'*4096)
        self.addrs=addrs
        for sym,val in [('ImageWidth',8 if direction=='read' else 4),('ImageHeight',8 if direction=='read' else 4),('BleedsWidth',2 if direction=='read' else 0)]:
            self.out(addrs[sym], val, 4)
        self.invalid=[]
        self.uc.hook_add(UC_HOOK_MEM_INVALID, self._invalid)
    def _invalid(self, uc, access, addr, size, val, _):
        self.invalid.append((hex(addr), size, hex(uc.reg_read(UC_X86_REG_RIP)-self.base)))
        return False
    def com(self, obj, meth, a):
        self.calls.append((obj,meth))
        if meth in ('AddRef','Release'):
            self.refcounts[obj]+=1 if meth=='AddRef' else -1
            return self.refcounts[obj]
        if obj=='image' and meth=='Get_Tiles':
            return self.return_object(a[1],'tiles')
        if obj=='tiles' and meth=='Get_Count':
            self.out(a[1],1,4); return 0
        if obj=='tiles' and meth=='Get_Item':
            return self.return_object(a[2],'tile')
        vals={'Get_Left':0,'Get_Bottom':0,'Get_Width':self.W,'Get_Height':self.H,'Get_BytesPerPixel':self.bpp,'Get_BytesPerLine':self.stride}
        if obj=='tile' and meth in vals:
            self.out(a[1], vals[meth],4); return 0
        if obj=='tile' and meth=='Get_PixelData':
            self.out(a[1],self.arr); return 0
        if obj=='tile' and meth=='Set_PixelData':
            assert struct.unpack('<Q', self.uc.mem_read(a[1],8))[0]==self.arr
            return 0
        raise AssertionError((obj,meth))
    def api(self, name, a):
        if name=='SafeArrayCreate':
            assert a[0]==17
            assert struct.unpack('<I', self.uc.mem_read(a[2],4))[0]==self.bytes
            self.uc.mem_write(self.pv, b'\x00'*self.bytes)
            return self.arr
        if name=='SafeArrayDestroy':
            return 0
        raise AssertionError(name)
    def run_copy(self):
        err=None
        try:
            self.call(self.addrs['GetImageData' if self.direction=='read' else 'SetImageData'], self.objects['image'], self.buf)
        except UcError as e:
            err=str(e)
        return err, self.invalid

def addrs_from_probe(probe_path):
    pe=pefile.PE(str(probe_path))
    img=pe.get_memory_mapped_image()
    idx=img.index(b'B27_IO_SYMBOLS_V1')
    vals=struct.unpack_from('<6Q', img, idx+17)
    keys=['GetImageData','SetImageData','DialogFunc','ImageWidth','ImageHeight','BleedsWidth']
    return dict(zip(keys, vals)), pe.OPTIONAL_HEADER.ImageBase

def test_probe(probe_path, expect_fail_bpps):
    addrs,_=addrs_from_probe(probe_path)
    results=[]
    for direction in ('read','write'):
        for bpp in (1,2,3,4):
            host=ImageIOHost(probe_path, addrs, direction, bpp)
            err,invalid=host.run_copy()
            should_fail=bpp in expect_fail_bpps
            ok = (bool(err or invalid) == should_fail)
            if should_fail:
                assert err or invalid, f"{probe_path} bpp{bpp} {direction} should fault but didn't {err} {invalid}"
                assert any('0x50001000' in a for a,_ ,_ in invalid) or err, f"no guard fault {invalid} {err}"
            else:
                assert not err and not invalid, f"{probe_path} bpp{bpp} {direction} should pass but got {err} {invalid}"
            results.append((direction,bpp, 'FAILEXPECTED' if should_fail else 'PASS', 'OK' if ok else 'MISMATCH'))
    return results

if __name__=='__main__':
    old_results=test_probe(Path('build/bleeds-fix-old/probe.cpg'), {1,2,3})
    print("OLD probe: correctly faults for 1/2/3-bpp, passes for 4")
    for r in old_results: print(r)
    new_results=test_probe(Path('/tmp/probe_new.cpg'), set())
    print("NEW probe: passes for all BPP")
    for r in new_results: print(r)
    print("IMAGE IO FIX VERIFIED")
