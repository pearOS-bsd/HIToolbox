#!/usr/bin/env python3
"""List the symbols Mach-O files import from HIToolbox (or the Carbon umbrella, which re-exports it).
usage: imports.py [--exports FILE] PATH...   prints: symbol <tab> file
"""
import os, struct, sys

WANT = ('/HIToolbox.framework/', '/Carbon.framework/Versions/A/Carbon', '/Carbon.framework/Carbon')
DYLIB_CMDS = {0xC, 0x80000018, 0x8000001F, 0x20, 0x80000023}

def slices(data):
    magic = data[:4]
    if magic == b'\xca\xfe\xba\xbe':
        n = struct.unpack('>I', data[4:8])[0]
        if n > 20:
            return
        for i in range(n):
            cpu, _, off, size, _ = struct.unpack('>5I', data[8 + 20 * i:28 + 20 * i])
            if cpu == 0x01000007:
                yield off
    elif magic == b'\xcf\xfa\xed\xfe':
        yield 0

def imports(data, base):
    ncmds = struct.unpack_from('<I', data, base + 16)[0]
    off = base + 32
    libs, sym = [], None
    for _ in range(ncmds):
        cmd, size = struct.unpack_from('<II', data, off)
        if cmd in DYLIB_CMDS:
            nameoff = struct.unpack_from('<I', data, off + 8)[0]
            libs.append(data[off + nameoff:off + size].split(b'\0')[0].decode())
        elif cmd == 2:
            sym = struct.unpack_from('<4I', data, off + 8)
        off += size
    wanted = {i + 1 for i, l in enumerate(libs) if any(w in l for w in WANT)}
    if not sym:
        return []
    symoff, nsyms, stroff, _ = sym
    out = []
    for i in range(nsyms):
        strx, typ, _, desc, _ = struct.unpack_from('<IBBHQ', data, base + symoff + 16 * i)
        if typ & 0xE0 or typ & 0x0E or not typ & 1:
            continue
        # 0xfe = flat lookup (binaries linked with -undefined dynamic_lookup): match by HIToolbox's export names
        if (desc >> 8) in wanted or ((desc >> 8) == 0xFE and EXPORTS):
            start = base + stroff + strx
            name = data[start:data.find(b'\0', start)].decode()
            if (desc >> 8) in wanted or name in EXPORTS:
                out.append(name)
    return out

def walk(p):
    if os.path.isfile(p) and not os.path.islink(p):
        yield p
    for root, _, files in os.walk(p):
        for f in files:
            q = os.path.join(root, f)
            if os.path.isfile(q) and not os.path.islink(q):
                yield q

args = sys.argv[1:]
EXPORTS = set()
if args[:1] == ['--exports']:
    EXPORTS = set(open(args[1]).read().split())
    args = args[2:]

for top in args:
    for path in walk(top):
        try:
            with open(path, 'rb') as fh:
                if fh.read(4) not in (b'\xca\xfe\xba\xbe', b'\xcf\xfa\xed\xfe'):
                    continue
                fh.seek(0)
                data = fh.read()
            for base in slices(data):
                for s in imports(data, base):
                    print(s + '\t' + path)
        except (OSError, struct.error, UnicodeDecodeError):
            print('cannot read ' + path, file=sys.stderr)
