#!/usr/bin/env python3
"""Execute Bleeds' actual Duplicate call with poisoned volatile XMM registers.

Requires pefile + unicorn (existing test dependencies). Does not run Corel,
trace an image, or assert that this fixes every reported crash.
Usage: python tools/test_bleeds_duplicate_abi.py --legacy OLD.cpg --candidate NEW.cpg
"""
import argparse
import json
import struct
from pathlib import Path

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_64, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_R9, UC_X86_REG_RSP, UC_X86_REG_XMM1, UC_X86_REG_XMM2
from check_typelib import interfaces

ROOT = Path(__file__).resolve().parents[1]


def call_offsets(path, seed):
    pe = pefile.PE(str(path))
    assert pe.FILE_HEADER.Machine == 0x8664
    image = pe.get_memory_mapped_image()
    base = pe.OPTIONAL_HEADER.ImageBase
    methods = interfaces((ROOT/'src/bleeds/x64/CorelDraw.inc').read_text('cp1251'))
    slot = methods['IVGShape'].index('Duplicate')
    assert slot == 32
    needle = b'\xff\x90' + struct.pack('<I', slot * 8)
    sites = [i for i in range(len(image)) if image.startswith(needle, i)]
    assert len(sites) == 1, 'Audit changed binary rather than guessing a call site'
    site = sites[0]
    start = image.rfind(b'\x48\x8b\x0d', max(0, site-120), site)
    assert start >= 0
    receiver_address = base + start + 7 + struct.unpack_from('<i', image, start+3)[0]
    assert base <= receiver_address < base + pe.OPTIONAL_HEADER.SizeOfImage - 8

    uc = Uc(UC_ARCH_X86, UC_MODE_64)
    uc.mem_map(base, pe.OPTIONAL_HEADER.SizeOfImage)
    uc.mem_write(base, image)
    uc.mem_map(0x10000000, 0x10000)
    uc.mem_map(0x20000000, 0x10000)
    shape, vtable, target = 0x10001000, 0x10002000, 0x10003000
    uc.mem_write(receiver_address, struct.pack('<Q', shape))
    uc.mem_write(shape, struct.pack('<Q', vtable))
    uc.mem_write(vtable + slot*8, struct.pack('<Q', target))
    uc.mem_write(target, b'\xc3')
    uc.reg_write(UC_X86_REG_RSP, 0x2000F000)
    for reg, value in zip((UC_X86_REG_XMM1, UC_X86_REG_XMM2), seed):
        uc.reg_write(reg, int.from_bytes(struct.pack('<d', value), 'little') | (0xBADF00D << 64))
    observed = []

    def entry(machine, address, size, _):
        if address != target:
            return
        assert machine.reg_read(UC_X86_REG_RCX) == shape
        assert machine.reg_read(UC_X86_REG_RSP) % 16 == 8
        output = machine.reg_read(UC_X86_REG_R9)
        assert base <= output < base + pe.OPTIONAL_HEADER.SizeOfImage - 8
        for reg in (UC_X86_REG_XMM1, UC_X86_REG_XMM2):
            bits = machine.reg_read(reg) & ((1 << 64)-1)
            observed.append(struct.unpack('<d', struct.pack('<Q', bits))[0])
        machine.emu_stop()

    uc.hook_add(UC_HOOK_CODE, entry)
    uc.emu_start(base+start, target+1, count=100)
    assert len(observed) == 2, 'Did not reach mocked Duplicate method'
    return {'call_rva': hex(site), 'seed': list(seed), 'actual_double_offsets': observed}


def check(legacy, candidate):
    result = {'scope': 'Only the real x64 Duplicate call ABI; no Corel/image-processing execution.',
              'legacy': [], 'candidate': []}
    for seed in [(123.25, -456.5), (-900.0, 800.0), (0.125, -0.25), (1e6, -1e6)]:
        old = call_offsets(legacy, seed)
        new = call_offsets(candidate, seed)
        assert old['actual_double_offsets'] == list(seed), old
        assert new['actual_double_offsets'] == [0.0, 0.0], new
        result['legacy'].append(old)
        result['candidate'].append(new)
    result['status'] = 'PASS: legacy defect reproduced; candidate passes zero doubles for all four seeds.'
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--legacy', type=Path, required=True)
    parser.add_argument('--candidate', type=Path, required=True)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    text = json.dumps(check(args.legacy, args.candidate), indent=2) + '\n'
    if args.output:
        args.output.write_text(text, encoding='utf-8')
    print(text)
