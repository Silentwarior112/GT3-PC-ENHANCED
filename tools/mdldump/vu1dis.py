#!/usr/bin/env python3
"""vu1dis.py - disassembler for GT3's VU1 microcode (g_gsVu1Microcode).

The original game stores its VU1 program in CORE.GT3 on the disc. The native
renderer implements the operations in C++ and shaders. This tool reads a local
copy when a developer wants the original disassembly.

  python vu1dis.py --disc game.iso -o build/vu1-listing.txt
  python vu1dis.py --disc E:/ -o build/vu1-listing.txt         (the disc in a drive)
  python vu1dis.py --core /path/to/CORE.GT3 [--bin vu1.bin] [-o listing.txt]

The microcode comes from the user's own disc: no copy of it is kept with the
sources (2026-12-13; before, the tool read a vu1_microcode.inc initialiser).
Any CORE.GT3 works - every region of GT3, the GT Concept discs, a rebuilt or
modded core - because the program is found by its form and not by a table of
known files (find_program below):

  CORE.GT3 is u16 loadFlags, u32 size of the inflated body, then a raw
  DEFLATE stream.  The program is somewhere in the body, XOR-scrambled with
  the low byte of successive values of the LCG of gs_driver.c (lcg_rand:
  state = state * 0x5D588B65 + 1, initial state 0x32277070); gfx_init
  unscrambles it in place and uploads it to VU1 micro memory 0.

A VU instruction is 64 bits: the lower instruction in bits 0..31, the upper
in bits 32..63.  Addresses below are instruction indices (VIF MSCAL / ITOP
units: byte address / 8).  The opcode tables follow the field layout of the
VU instruction set (upper: OP 0..5, FD 6..10, FS 11..15, FT 16..20, dest
21..24 = w z y x, flags I E M D T in 31..27; lower: OP 25..31).

The entry names (ENTRIES) are those of the GT3 program: 0x7B5 instructions,
the same bytes on the Japanese, American and European GT3 discs and on two of
the three GT Concept discs.  Another program (GT Concept 2002 Tokyo-Geneva has
a longer one, 0x7F8 instructions) is listed with its branch labels alone.
"""
import argparse
import hashlib
from pathlib import Path
import re
import struct
import sys
import zlib

SECTOR = 2048                   # of a disc image
MAX_BODY = 32 << 20             # a PlayStation 2 has 32 MB: no core inflates to more
PROGRAM_MAX = 2048              # instructions VU1 micro memory holds
# The GT3 program, as stored (scrambled): the one ENTRIES names.
RETAIL_SIZE = 0x3DA8
RETAIL_SHA256 = 'f3be431ef5e6b8db9dc58bfc35c81e439fa185da1f98709156590c4fbd520e34'


# ----------------------------------------------------------------------------
# The sources: a disc image, a CORE.GT3, a C initialiser
# ----------------------------------------------------------------------------
def directory(image, extent, size):
    """(name, extent, size, is a folder) of every record of an ISO 9660 directory; names without the version."""
    image.seek(extent * SECTOR)
    data = image.read(size)
    pos = 0
    while pos + 34 <= len(data):
        length = data[pos]
        if length == 0:                             # a record never crosses a sector: on to the next one
            pos = (pos // SECTOR + 1) * SECTOR
            continue
        record = data[pos:pos + length]
        pos += length
        if len(record) < 34 or 33 + record[32] > len(record):
            raise ValueError('damaged folder in the disc image')
        name = record[33:33 + record[32]].decode('latin-1').split(';')[0].rstrip('.')
        yield name, struct.unpack_from('<I', record, 2)[0], struct.unpack_from('<I', record, 10)[0], bool(record[25] & 2)


def read_disc(path):
    """The bytes of CORE.GT3 in the root folder of a disc image (ISO 9660 with 2048-byte sectors).  The image is
    only read, and nothing but its volume descriptor, its root folder and the one file.  A folder is taken as the
    disc itself: the drive it is in, or its files copied out."""
    if path.is_dir():
        for entry in path.iterdir():
            if entry.name.upper() == 'CORE.GT3' and entry.is_file():
                return entry.read_bytes()
        raise ValueError('no CORE.GT3 in the folder %s' % path)
    with path.open('rb') as image:
        root = None
        for sector in range(16, 48):                # the volume descriptors start at sector 16
            image.seek(sector * SECTOR)
            descriptor = image.read(SECTOR)
            if len(descriptor) != SECTOR or descriptor[1:6] != b'CD001' or descriptor[0] == 255:
                break
            if descriptor[0] == 1:                  # the primary one: its root directory record
                root = struct.unpack_from('<I', descriptor, 158)[0], struct.unpack_from('<I', descriptor, 166)[0]
                break
        if root is None or root[1] > 1 << 20:
            raise ValueError('%s is not a disc image this tool reads (ISO 9660, 2048-byte sectors)' % path.name)
        for name, extent, size, folder in directory(image, *root):
            if name.upper() == 'CORE.GT3' and not folder:
                image.seek(extent * SECTOR)
                core = image.read(size) if size <= MAX_BODY else b''
                if len(core) != size:
                    raise ValueError('the disc image ends before the end of its CORE.GT3')
                return core
    raise ValueError('no CORE.GT3 in the root folder of %s' % path.name)


def inflate_core(core):
    """The body of a CORE.GT3: u16 loadFlags (0x0101 on a disc; not checked), u32 size of the body, raw DEFLATE."""
    if len(core) < 6:
        raise ValueError('missing CORE.GT3 header')
    size = struct.unpack_from('<I', core, 2)[0]
    if size > MAX_BODY:
        raise ValueError('not a CORE.GT3 (its header gives a body of %u bytes)' % size)
    inflater = zlib.decompressobj(-zlib.MAX_WBITS)
    try:
        body = inflater.decompress(core[6:], size + 1)
    except zlib.error:
        raise ValueError('not a CORE.GT3, or a damaged one (its packed data does not inflate)') from None
    if len(body) != size or not inflater.eof:
        raise ValueError('damaged or truncated CORE.GT3')
    return body


def read_initializer(path):
    # Keep the explicit --inc input for developers with an external initializer.
    text = re.sub(r'/\*.*?\*/', '', path.read_text(encoding='utf-8'), flags=re.S)
    return bytes(int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{2})\b', text))


def unscramble(program):
    data = bytearray(program)
    state = 0x32277070
    for i in range(len(data)):
        state = (state * 0x5D588B65 + 1) & 0xFFFFFFFF
        data[i] ^= state & 0xFF
    return bytes(data)


def dest(code):
    return ('x' if code & (1 << 24) else '') + ('y' if code & (1 << 23) else '') + \
           ('z' if code & (1 << 22) else '') + ('w' if code & (1 << 21) else '')


FT = lambda c: (c >> 16) & 31
FS = lambda c: (c >> 11) & 31
FD = lambda c: (c >> 6) & 31
BC = 'xyzw'


def vf(n):
    return 'vf%02d' % n


def vi(n):
    return 'vi%02d' % (n & 15)


# ----------------------------------------------------------------------------
# Upper
# ----------------------------------------------------------------------------
def dis_upper(c):
    op = c & 0x3F
    d = dest(c)
    fd, fs, ft = FD(c), FS(c), FT(c)
    if op < 0x1C:
        names = ['ADD', 'SUB', 'MADD', 'MSUB', 'MAX', 'MINI', 'MUL']
        n = names[op >> 2] + BC[op & 3]
        return '%s.%s %s, %s, %s%s' % (n, d, vf(fd), vf(fs), vf(ft), BC[op & 3])
    qi = {0x1C: ('MULq', 'Q'), 0x1D: ('MAXi', 'I'), 0x1E: ('MULi', 'I'), 0x1F: ('MINIi', 'I'),
          0x20: ('ADDq', 'Q'), 0x21: ('MADDq', 'Q'), 0x22: ('ADDi', 'I'), 0x23: ('MADDi', 'I'),
          0x24: ('SUBq', 'Q'), 0x25: ('MSUBq', 'Q'), 0x26: ('SUBi', 'I'), 0x27: ('MSUBi', 'I')}
    if op in qi:
        n, r = qi[op]
        return '%s.%s %s, %s, %s' % (n, d, vf(fd), vf(fs), r)
    full = {0x28: 'ADD', 0x29: 'MADD', 0x2A: 'MUL', 0x2B: 'MAX', 0x2C: 'SUB', 0x2D: 'MSUB',
            0x2E: 'OPMSUB', 0x2F: 'MINI'}
    if op in full:
        return '%s.%s %s, %s, %s' % (full[op], d, vf(fd), vf(fs), vf(ft))
    if op >= 0x3C:
        bc = op & 3
        sub = fd
        tab = [
            ['ADDAx', 'SUBAx', 'MADDAx', 'MSUBAx', 'ITOF0', 'FTOI0', 'MULAx', 'MULAq', 'ADDAq', 'SUBAq', 'ADDA', 'SUBA'],
            ['ADDAy', 'SUBAy', 'MADDAy', 'MSUBAy', 'ITOF4', 'FTOI4', 'MULAy', 'ABS', 'MADDAq', 'MSUBAq', 'MADDA', 'MSUBA'],
            ['ADDAz', 'SUBAz', 'MADDAz', 'MSUBAz', 'ITOF12', 'FTOI12', 'MULAz', 'MULAi', 'ADDAi', 'SUBAi', 'MULA', 'OPMULA'],
            ['ADDAw', 'SUBAw', 'MADDAw', 'MSUBAw', 'ITOF15', 'FTOI15', 'MULAw', 'CLIP', 'MADDAi', 'MSUBAi', None, 'NOP'],
        ][bc]
        if sub >= len(tab) or tab[sub] is None:
            return '??upper %08X' % c
        n = tab[sub]
        if n == 'NOP':
            return 'NOP'
        if n == 'CLIP':
            return 'CLIPw.xyz %s, %sw' % (vf(fs), vf(ft))
        if n.startswith('ITOF') or n.startswith('FTOI') or n == 'ABS':
            return '%s.%s %s, %s' % (n, d, vf(ft), vf(fs))
        if n.endswith('q'):
            return '%s.%s ACC, %s, Q' % (n, d, vf(fs))
        if n.endswith('i'):
            return '%s.%s ACC, %s, I' % (n, d, vf(fs))
        if n in ('ADDA', 'SUBA', 'MADDA', 'MSUBA', 'MULA', 'OPMULA'):
            return '%s.%s ACC, %s, %s' % (n, d, vf(fs), vf(ft))
        return '%s.%s ACC, %s, %s%s' % (n, d, vf(fs), vf(ft), BC[bc])
    return '??upper %08X' % c


# ----------------------------------------------------------------------------
# Lower
# ----------------------------------------------------------------------------
def imm11(c):
    v = c & 0x7FF
    return v - 0x800 if v & 0x400 else v


def imm5(c):
    v = (c >> 6) & 0x1F
    return v - 0x20 if v & 0x10 else v


def imm15(c):
    return ((c >> 10) & 0x7800) | (c & 0x7FF)


def imm12(c):
    return (((c >> 21) & 1) << 11) | (c & 0x7FF)


def fsf(c):
    return BC[(c >> 21) & 3]


def ftf(c):
    return BC[(c >> 23) & 3]


def dis_lower(c, pc, labels):
    """Returns (text, branch target or None, is_jump)."""
    op = c >> 25
    d = dest(c)
    it, is_, ft, fs = FT(c), FS(c), FT(c), FS(c)
    tgt = None

    def target():
        return pc + 1 + imm11(c)

    if op == 0x00:
        return 'LQ.%s %s, %d(%s)' % (d, vf(ft), imm11(c), vi(is_)), None, False
    if op == 0x01:
        return 'SQ.%s %s, %d(%s)' % (d, vf(fs), imm11(c), vi(it)), None, False
    if op == 0x04:
        return 'ILW.%s %s, %d(%s)' % (d, vi(it), imm11(c), vi(is_)), None, False
    if op == 0x05:
        return 'ISW.%s %s, %d(%s)' % (d, vi(it), imm11(c), vi(is_)), None, False
    if op == 0x08:
        return 'IADDIU %s, %s, 0x%X' % (vi(it), vi(is_), imm15(c)), None, False
    if op == 0x09:
        return 'ISUBIU %s, %s, 0x%X' % (vi(it), vi(is_), imm15(c)), None, False
    fc = {0x10: 'FCEQ', 0x12: 'FCAND', 0x13: 'FCOR'}
    if op in fc:
        return '%s vi01, 0x%06X' % (fc[op], c & 0xFFFFFF), None, False
    if op == 0x11:
        return 'FCSET 0x%06X' % (c & 0xFFFFFF), None, False
    fsx = {0x14: 'FSEQ', 0x16: 'FSAND', 0x17: 'FSOR'}
    if op in fsx:
        return '%s %s, 0x%03X' % (fsx[op], vi(it), imm12(c)), None, False
    if op == 0x15:
        return 'FSSET 0x%03X' % imm12(c), None, False
    fm = {0x18: 'FMEQ', 0x1A: 'FMAND', 0x1B: 'FMOR'}
    if op in fm:
        return '%s %s, %s' % (fm[op], vi(it), vi(is_)), None, False
    if op == 0x1C:
        return 'FCGET %s' % vi(it), None, False
    if op == 0x20:
        t = target()
        return 'B %s' % labels.get(t, '0x%03X' % t), t, True
    if op == 0x21:
        t = target()
        return 'BAL %s, %s' % (vi(it), labels.get(t, '0x%03X' % t)), t, False
    if op == 0x24:
        return 'JR %s' % vi(is_), None, True
    if op == 0x25:
        return 'JALR %s, %s' % (vi(it), vi(is_)), None, False
    br2 = {0x28: 'IBEQ', 0x29: 'IBNE'}
    if op in br2:
        t = target()
        return '%s %s, %s, %s' % (br2[op], vi(it), vi(is_), labels.get(t, '0x%03X' % t)), t, False
    br1 = {0x2C: 'IBLTZ', 0x2D: 'IBGTZ', 0x2E: 'IBLEZ', 0x2F: 'IBGEZ'}
    if op in br1:
        t = target()
        return '%s %s, %s' % (br1[op], vi(is_), labels.get(t, '0x%03X' % t)), t, False
    if op == 0x40:
        sub = c & 0x3F
        idd = FD(c)
        if sub == 0x30:
            return 'IADD %s, %s, %s' % (vi(idd), vi(is_), vi(it)), None, False
        if sub == 0x31:
            return 'ISUB %s, %s, %s' % (vi(idd), vi(is_), vi(it)), None, False
        if sub == 0x32:
            return 'IADDI %s, %s, %d' % (vi(it), vi(is_), imm5(c)), None, False
        if sub == 0x34:
            return 'IAND %s, %s, %s' % (vi(idd), vi(is_), vi(it)), None, False
        if sub == 0x35:
            return 'IOR %s, %s, %s' % (vi(idd), vi(is_), vi(it)), None, False
        if sub >= 0x3C:
            k = ((FD(c)) << 2) | (sub & 3)
            # the T3 tables, by (FD, the low 2 bits of the opcode)
            T = {
                (0x0C, 0): 'MOVE', (0x0D, 0): 'LQI', (0x0E, 0): 'DIV', (0x0F, 0): 'MTIR',
                (0x10, 0): 'RNEXT', (0x19, 0): 'MFP', (0x1A, 0): 'XTOP', (0x1B, 0): 'XGKICK',
                (0x1C, 0): 'ESADD', (0x1D, 0): 'EATANxy', (0x1E, 0): 'ESQRT', (0x1F, 0): 'ESIN',
                (0x0C, 1): 'MR32', (0x0D, 1): 'SQI', (0x0E, 1): 'SQRT', (0x0F, 1): 'MFIR',
                (0x10, 1): 'RGET', (0x1A, 1): 'XITOP', (0x1C, 1): 'ERSADD', (0x1D, 1): 'EATANxz',
                (0x1E, 1): 'ERSQRT', (0x1F, 1): 'EATAN',
                (0x0D, 2): 'LQD', (0x0E, 2): 'RSQRT', (0x0F, 2): 'ILWR', (0x10, 2): 'RINIT',
                (0x1C, 2): 'ELENG', (0x1D, 2): 'ESUM', (0x1E, 2): 'ERCPR', (0x1F, 2): 'EEXP',
                (0x0D, 3): 'SQD', (0x0E, 3): 'WAITQ', (0x0F, 3): 'ISWR', (0x10, 3): 'RXOR',
                (0x1C, 3): 'ERLENG', (0x1E, 3): 'WAITP',
            }
            n = T.get((FD(c), sub & 3))
            if n is None:
                return '??lower %08X' % c, None, False
            if n == 'MOVE':
                if fs == 0 and ft == 0 and d == '':
                    return 'NOP', None, False
                return 'MOVE.%s %s, %s' % (d, vf(ft), vf(fs)), None, False
            if n == 'MR32':
                return 'MR32.%s %s, %s' % (d, vf(ft), vf(fs)), None, False
            if n == 'LQI':
                return 'LQI.%s %s, (%s++)' % (d, vf(ft), vi(is_)), None, False
            if n == 'LQD':
                return 'LQD.%s %s, (--%s)' % (d, vf(ft), vi(is_)), None, False
            if n == 'SQI':
                return 'SQI.%s %s, (%s++)' % (d, vf(fs), vi(it)), None, False
            if n == 'SQD':
                return 'SQD.%s %s, (--%s)' % (d, vf(fs), vi(it)), None, False
            if n == 'DIV':
                return 'DIV Q, %s%s, %s%s' % (vf(fs), fsf(c), vf(ft), ftf(c)), None, False
            if n == 'RSQRT':
                return 'RSQRT Q, %s%s, %s%s' % (vf(fs), fsf(c), vf(ft), ftf(c)), None, False
            if n == 'SQRT':
                return 'SQRT Q, %s%s' % (vf(ft), ftf(c)), None, False
            if n == 'WAITQ' or n == 'WAITP':
                return n, None, False
            if n == 'MTIR':
                return 'MTIR %s, %s%s' % (vi(it), vf(fs), fsf(c)), None, False
            if n == 'MFIR':
                return 'MFIR.%s %s, %s' % (d, vf(ft), vi(is_)), None, False
            if n == 'ILWR':
                return 'ILWR.%s %s, (%s)' % (d, vi(it), vi(is_)), None, False
            if n == 'ISWR':
                return 'ISWR.%s %s, (%s)' % (d, vi(it), vi(is_)), None, False
            if n in ('RNEXT', 'RGET'):
                return '%s.%s %s, R' % (n, d, vf(ft)), None, False
            if n in ('RINIT', 'RXOR'):
                return '%s R, %s%s' % (n, vf(fs), fsf(c)), None, False
            if n == 'MFP':
                return 'MFP.%s %s, P' % (d, vf(ft)), None, False
            if n in ('XTOP', 'XITOP'):
                return '%s %s' % (n, vi(it)), None, False
            if n == 'XGKICK':
                return 'XGKICK %s' % vi(is_), None, False
            if n in ('ESADD', 'ERSADD', 'ELENG', 'ERLENG', 'EATANxy', 'EATANxz', 'ESUM'):
                return '%s P, %s' % (n, vf(fs)), None, False
            return '%s P, %s%s' % (n, vf(fs), fsf(c)), None, False
    return '??lower %08X' % c, None, False


# What the model programs keep in a VU1 data buffer (TOPS relative, the
# vi02 base); docs/models.md has the details.
VUMEM = {
    0x00: 'xyz[0]', 0x20: 'xyz2[0] (morph)', 0x3F: 'st-1', 0x40: 'st[0] / strip count (w)', 0x60: 'st2[0] (morph)',
    0x7F: 'rgba-1', 0x80: 'rgba|normal[0]', 0xA0: 'rgba2|normal2[0] (morph)', 0xC0: 'GIF tag',
    0xC1: 'matrix row 0', 0xC2: 'matrix row 1', 0xC3: 'matrix row 2', 0xC4: 'matrix row 3',
    0xC5: 'viewScale', 0xC6: 'viewCenter', 0xC7: 'limits', 0xC8: 'vBB0 (guard band)',
    0xD9: 'GS register packet', 0xF1: 'output GIF tag - 1', 0xF2: 'morph weight (w) / output',
}
for k in range(0xC9, 0xD9):
    VUMEM.setdefault(k, 'light block +%d' % (k - 0xC9))


def annotate(text):
    import re
    m = re.search(r'(-?\d+)\(vi02\)', text)
    if m:
        a = int(m.group(1))
        if a in VUMEM:
            return '; TOPS+0x%02X %s' % (a, VUMEM[a])
    m = re.search(r'IADDIU vi\d\d, vi02, 0x([0-9A-F]+)', text)
    if m:
        a = int(m.group(1), 16)
        if a in VUMEM:
            return '; TOPS+0x%02X %s' % (a, VUMEM[a])
    m = re.search(r'([0-9]+)\(vi00\)', text)
    if m:
        return '; VU1 0x%03X (clipper state, outside the buffers)' % int(m.group(1))
    return ''


def disassemble(code, entries):
    n = len(code) // 8
    words = [struct.unpack_from('<II', code, i * 8) for i in range(n)]
    # first pass: branch targets
    labels = dict(entries)
    for pc, (lo, up) in enumerate(words):
        if up & 0x80000000:
            continue
        op = lo >> 25
        if op in (0x20, 0x21, 0x28, 0x29, 0x2C, 0x2D, 0x2E, 0x2F):
            t = pc + 1 + imm11(lo)
            labels.setdefault(t, 'L%03X' % t)
    lines = []
    for pc, (lo, up) in enumerate(words):
        if pc in labels:
            lines.append('')
            lines.append('%s:' % labels[pc])
        flags = ''
        if up & 0x80000000: flags += 'I'
        if up & 0x40000000: flags += 'E'
        if up & 0x20000000: flags += 'M'
        if up & 0x10000000: flags += 'D'
        if up & 0x08000000: flags += 'T'
        u = dis_upper(up & 0x07FFFFFF)
        if up & 0x80000000:
            fl = struct.unpack('<f', struct.pack('<I', lo))[0]
            l = 'LOI %.8g  (0x%08X)' % (fl, lo)
        else:
            l, _, _ = dis_lower(lo, pc, labels)
        note = annotate(l)
        lines.append(('  %03X  %-36s %-40s %-6s %s' % (pc, u, l, ('[' + flags + ']') if flags else '', note)).rstrip())
    return '\n'.join(lines) + '\n'


# The program entries the EE uses (vu1_lighting.c, vu1_prim.c, render.c,
# gs_driver.c): MSCAL addresses and ITOP values.
ENTRIES = {
    0x320: 'PRIM_320', 0x32A: 'PRIM_320_CULLA', 0x334: 'PRIM_320_CULLB',
    0x33E: 'PRIM_33E', 0x348: 'PRIM_33E_CULLA', 0x352: 'PRIM_33E_CULLB',
    0x35C: 'LIT_320', 0x366: 'LIT_320_CULLA', 0x370: 'LIT_320_CULLB',
    0x37A: 'LIT_33E', 0x384: 'LIT_33E_CULLA', 0x38E: 'LIT_33E_CULLB',
    0x04E: 'VU1L_DEFAULT', 0x057: 'VU1L_SPEC2_S6', 0x082: 'VU1L_SPEC2_S12', 0x0AF: 'VU1L_SPEC2',
    0x0DE: 'VU1L_SPEC4_S6', 0x115: 'VU1L_SPEC4_S12', 0x14C: 'VU1L_SPEC4', 0x185: 'VU1L_DIFFUSE',
    0x1AD: 'VU1L_LOCAL_S6', 0x1E1: 'VU1L_LOCAL_S12', 0x21A: 'VU1L_LOCAL', 0x257: 'VU1L_ENVMTX',
    0x297: 'VU1L_ENVMAP', 0x2DB: 'VU1L_CONST',
}


# ----------------------------------------------------------------------------
# Finding the program in a CORE.GT3
# ----------------------------------------------------------------------------
# The key.  The low byte of the game's LCG is itself an LCG of 8 bits (x * 0x65 + 1, full period), so the key is
# these 256 bytes over and over; its low 6 bits repeat every 64 bytes.
KEY = unscramble(bytes(256))
# The top byte of an upper instruction is I E M D T, two unused bits and dest x.  M is VU0's, D and T stop the
# processor for a debugger: all five bits are clear in every instruction of a program a game runs on VU1.
FLAG_MASK = 0x3E
UPPER_NOP = 0x000002FF
PROBE = 32                      # instructions in a row that must keep the rule before a place is looked at


def decodes(lower, upper):
    """Does the pair read as instructions (the lower one is a float where the I bit is set)?"""
    if '??' in dis_upper(upper & 0x07FFFFFF):
        return False
    return bool(upper & 0x80000000) or '??' not in dis_lower(lower, 0, {})[0]


def candidates(body):
    """Every place of the body that could be the scrambled program, best first: (upper NOPs, instructions that
    decode, instructions, offset).

    A place is a candidate when PROBE instructions in a row keep the top byte rule under the key (one pass of a
    regular expression: a set of 32 allowed bytes at every 8th position).  That finds the program, and with it:
      - the same run entered 256 bytes (a key period) later: skipped, the run is measured from its first place;
      - the run entered 64, 128 or 192 bytes late.  The key's low 6 bits are the same there, so the rule holds, but
        bits 6 and 7 of every byte come out wrong: 128 bytes late every I bit is inverted, which still "decodes"
        (a lower word under an I bit is a float).  What such a reading never has is the upper NOP (0x2FF), the
        most common word of any VU program, so the candidates are ranked by their upper NOPs first;
      - a few places inside the program where a table of like instructions passes at another alignment: short
        runs, without NOPs.
    The run ends where the rule breaks or VU1 micro memory would be full; the zero padding behind the array (zero
    as stored) and anything that does not decode are taken off its end.  (Other data right behind the array, with
    no padding, keeps the rule once in 32 times a word: such a core could list a stray last instruction.)"""
    allowed = [b'[' + b''.join(re.escape(bytes([value ^ KEY[8 * k + 7]])) for value in range(256)
                               if not value & FLAG_MASK) + b']' for k in range(PROBE)]
    pattern = re.compile(b'(?s)(?=' + b'.{7}'.join(allowed) + b')')
    hits = {m.start() - 7 for m in pattern.finditer(body, 7)}
    found = []
    for start in sorted(hits):
        if start - 256 in hits:
            continue
        count = 0
        while (count < PROGRAM_MAX and start + 8 * count + 8 <= len(body) and
               not (body[start + 8 * count + 7] ^ KEY[(8 * count + 7) & 255]) & FLAG_MASK):
            count += 1
        words = list(struct.iter_unpack('<II', unscramble(body[start:start + 8 * count])))
        while count and (not any(body[start + 8 * count - 8:start + 8 * count]) or not decodes(*words[count - 1])):
            count -= 1
        words = words[:count]
        found.append((sum(1 for lower, upper in words if upper & 0x07FFFFFF == UPPER_NOP),
                      sum(1 for lower, upper in words if decodes(lower, upper)), count, start))
    found.sort(key=lambda c: (-c[0], -c[1], -c[2], c[3]))
    return found


def find_program(body):
    """(offset, size in bytes, other places that look like a program too) of the scrambled VU1 program in the
    inflated body of a CORE.GT3."""
    found = candidates(body)
    # A program: at least the PROBE instructions, all but a few of them known to the tables above (every one is,
    # in the programs seen so far), an upper NOP in every 16th at the least (two in five, in those).
    real = [c for c in found if c[2] >= PROBE and c[1] * 20 >= c[2] * 19 and c[0] * 16 >= c[2]]
    if not real:
        raise ValueError('no VU1 program found in this CORE.GT3 (%d bytes inflated, %d places looked at)'
                         % (len(body), len(found)))
    nops, decoded, count, start = real[0]
    return start, 8 * count, [c[3] for c in real[1:]]


def address_of(body, offset):
    """The memory address of a place of the body, by its section table (u16 length + modulus, u16 length +
    signature, u32 sections, u32 entry, then per section u32 target, u32 size, data); None if that does not read."""
    try:
        pos = 2 + struct.unpack_from('<H', body, 0)[0]
        pos += 2 + struct.unpack_from('<H', body, pos)[0]
        sections = struct.unpack_from('<I', body, pos)[0]
        pos += 8
        for _ in range(sections if sections <= 256 else 0):
            target, size = struct.unpack_from('<II', body, pos)
            pos += 8
            if target + size > MAX_BODY or pos + size > len(body):
                break
            if pos <= offset < pos + size:
                return target + offset - pos
            pos += size
    except struct.error:
        pass
    return None


def main():
    ap = argparse.ArgumentParser(description="Disassemble the VU1 microcode of GT3 from the user's own disc.")
    source = ap.add_mutually_exclusive_group(required=True)
    source.add_argument('--disc', type=Path, metavar='ISO', help='disc image of the game (only read), or the drive of the disc')
    source.add_argument('--core', type=Path, metavar='CORE.GT3', help='CORE.GT3 copied from a disc, or a rebuilt one')
    source.add_argument('--inc', type=Path, help='external C initializer')
    ap.add_argument('--bin', help='write the unscrambled microcode here')
    ap.add_argument('-o', '--out', help='listing file (default stdout)')
    a = ap.parse_args()
    try:
        if a.inc:
            program = read_initializer(a.inc)
            if not program or len(program) % 8:
                raise ValueError('%s: %d bytes, not a row of VU instructions' % (a.inc.name, len(program)))
            where = 'in %s' % a.inc.name
        else:
            body = inflate_core(read_disc(a.disc) if a.disc else a.core.read_bytes())
            offset, size, others = find_program(body)
            if hashlib.sha256(body[offset:offset + RETAIL_SIZE]).hexdigest() == RETAIL_SHA256:
                size = RETAIL_SIZE                  # the known program: its length is known too
            program = body[offset:offset + size]
            address = address_of(body, offset)
            where = 'at 0x%X of the inflated CORE.GT3' % offset + (' (address 0x%08X)' % address if address is not None else '')
            if others:
                print('note: %d more place(s) look like a VU1 program: %s' % (
                    len(others), ', '.join('0x%X' % o for o in others)), file=sys.stderr)
    except (OSError, ValueError) as exc:
        ap.error(str(exc))
    retail = len(program) == RETAIL_SIZE and hashlib.sha256(program).hexdigest() == RETAIL_SHA256
    print('VU1 program: 0x%X instructions (0x%X bytes) %s; %s' % (
        len(program) // 8, len(program), where,
        'the GT3 program.' if retail else 'not the GT3 program the entry names are for: listed without them.'), file=sys.stderr)
    code = unscramble(program)
    if a.bin:
        open(a.bin, 'wb').write(code)
    entries = dict(ENTRIES) if retail else {}
    # the prologue entries (matrix -1, registers -5) and the format offsets
    for e, n in list(entries.items()):
        if n.startswith('PRIM') or n.startswith('LIT'):
            entries.setdefault(e - 1, n + '_M')
            entries.setdefault(e - 5, n + '_R')
            entries.setdefault(e - 6, n + '_RM')
        if n.startswith('VU1L'):
            for k in (2, 4, 6):
                entries.setdefault(e - k, '%s_F%d' % (n, k // 2))
    text = disassemble(code, entries)
    if a.out:
        open(a.out, 'w').write(text)
    else:
        sys.stdout.write(text)


if __name__ == '__main__':
    main()
