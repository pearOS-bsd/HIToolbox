#!/usr/bin/env python3
"""uchr.py: compile a .keylayout into the binary 'uchr' UCKeyTranslate reads (SPDX-License-Identifier: BSD-2-Clause)

  uchr.py IN.keylayout OUT.uchr

Structures: UCKeyboardLayout and friends of UnicodeUtilities.h (CarbonCore, documented in the SDK header).  Proof: Apple's
UCKeyTranslate answers the same for the output as for Apple's own layout (test/run.sh, kbprobe uchr)."""
import re, struct, sys, xml.etree.ElementTree as ET

PUA = 0xE000
BIT = {'command': 1, 'shift': 2, 'caps': 4, 'option': 8, 'control': 16}
NOTHING = 0xFFFF

def parse(path):
    raw = open(path, encoding='utf-8').read()
    raw = raw.replace('<?xml version="1.1"', '<?xml version="1.0"')
    raw = re.sub(r'<!DOCTYPE[^>]*>', '', raw)
    # control characters cannot be written in XML 1.0: carried through the private use area
    def ref(m):
        c = int(m[1], 16)
        return '&#x%X;' % (PUA + c) if (c < 0x20 or c == 0x7F) and c not in (9, 10, 13) else m[0]
    return ET.fromstring(re.sub(r'&#x([0-9A-Fa-f]{1,6});', ref, raw))

def un(s):
    return ''.join(chr(ord(c) - PUA) if PUA <= ord(c) < PUA + 0x80 else c for c in (s or ''))

def compile_layout(path):
    root = parse(path)
    lay = root.find('layouts/layout')
    mmap = {e.get('id'): e for e in root.findall('modifierMap')}[lay.get('modifiers')]
    kset = {e.get('id'): e for e in root.findall('keyMapSet')}[lay.get('mapSet')]
    kmaps = {}
    for e in kset.findall('keyMap'):
        if e.get('baseIndex') is not None:
            raise SystemExit('baseIndex is not supported')
        kmaps[int(e.get('index'))] = {int(k.get('code')): k for k in e.findall('key')}
    actions = {a.get('id'): {w.get('state'): w for w in a.findall('when')} for a in root.findall('actions/action')}

    selects = []
    for ks in mmap.findall('keyMapSelect'):
        for m in ks.findall('modifier'):
            req = opt = 0
            for tok in m.get('keys').split():
                base = tok.rstrip('?')
                for p in ('any', 'left', 'right'):
                    if base.lower().startswith(p) and base[len(p):].lower() in BIT:
                        base = base[len(p):]
                if tok.endswith('?'):
                    opt |= BIT[base.lower()]
                else:
                    req |= BIT[base.lower()]
            selects.append((req, opt, int(ks.get('mapIndex'))))
    default = int(mmap.get('defaultIndex', 0))
    order = sorted(kmaps)

    def table_of(mods):
        # EventRecord modifiers >> 8: cmd 1, shift 2, caps 4, option 8, control 16, right shift/option/control 32/64/128
        m = mods & 0x1F
        for right, left in ((32, 2), (64, 8), (128, 16)):
            if mods & right:
                m |= left
        for req, opt, idx in selects:
            if (m & ~opt) == req:
                return order.index(idx)
        return order.index(default)

    # state names in order of first use; 0 is "none"
    states = {'none': 0}
    for a in actions.values():
        for name, w in a.items():
            for n in (name, w.get('next')):
                if n is not None and n not in states:
                    states[n] = len(states)

    sequences = []

    def chars(text):
        """a UCKeyOutput / charData value for a string"""
        units = struct.unpack('<%dH' % (len(text.encode('utf-16-le')) // 2), text.encode('utf-16-le'))
        if not units:
            return NOTHING
        # bits 15-14 01 and 10 are indexes (state record, sequence): such a single unit goes through a sequence
        if len(units) == 1 and (units[0] & 0xC000) in (0, 0xC000) and units[0] < 0xFFFE:
            return units[0]
        if units not in sequences:
            sequences.append(units)
        return 0x8000 | sequences.index(units)

    records, record_of = [], {}

    def record(whens):
        key = tuple(sorted((n, w.get('next'), w.get('output')) for n, w in whens.items()))
        if key not in record_of:
            zero = whens.get('none')
            zchar, znext = NOTHING, 0
            if zero is not None:
                if zero.get('next') is not None:
                    znext = states[zero.get('next')]
                else:
                    zchar = chars(un(zero.get('output')))
            rest = sorted((states[n], w) for n, w in whens.items() if n != 'none')
            body = b''
            if any(w.get('next') is not None for _, w in rest):
                fmt = 2     # UCKeyStateEntryRange {curStateStart, curStateRange, deltaMultiplier, charData, nextState}
                for st, w in rest:
                    nxt = states[w.get('next')] if w.get('next') is not None else 0
                    out = NOTHING if nxt else chars(un(w.get('output')))
                    body += struct.pack('<HBBHH', st, 0, 0, out, nxt)
            else:
                fmt = 1     # UCKeyStateEntryTerminal {curState, charData}
                for st, w in rest:
                    body += struct.pack('<HH', st, chars(un(w.get('output'))))
            record_of[key] = len(records)
            records.append(struct.pack('<HHHH', zchar, znext, len(rest), fmt) + body)
        return 0x4000 | record_of[key]

    tables = []
    for idx in order:
        row = []
        for code in range(128):
            k = kmaps[idx].get(code)
            if k is None:
                row.append(NOTHING)
            elif k.get('action') is not None:
                row.append(record(actions[k.get('action')]))
            else:
                row.append(chars(un(k.get('output'))))
        tables.append(row)

    term = {states[w.get('state')]: un(w.get('output')) for w in root.findall('terminators/when') if w.get('state') in states}
    terminators = [chars(term.get(i, '')) for i in range(1, len(states))]

    # layout of the file: header, keyboard type header, then the tables, each 4-byte aligned
    blob = bytearray(12 + 28)

    def put(data):
        while len(blob) % 4:
            blob.append(0)
        at = len(blob)
        blob.extend(data)
        return at

    mods_at = put(struct.pack('<HHI', 0x3001, order.index(default), 256) + bytes(table_of(m) for m in range(256)))
    table_at = [put(struct.pack('<128H', *t)) for t in tables]
    index_at = put(struct.pack('<HHI', 0x4001, 128, len(tables)) + struct.pack('<%dI' % len(tables), *table_at))
    records_at = terms_at = seq_at = 0
    if records:
        at = [put(r) for r in records]
        records_at = put(struct.pack('<HH', 0x5001, len(records)) + struct.pack('<%dI' % len(at), *at))
    if terminators:
        terms_at = put(struct.pack('<HH', 0x6001, len(terminators)) + struct.pack('<%dH' % len(terminators), *terminators))
    if sequences:
        head = 4 + 2 * (len(sequences) + 1)
        offsets, data = [], b''
        for s in sequences:
            offsets.append(head + len(data))
            data += struct.pack('<%dH' % len(s), *s)
        offsets.append(head + len(data))
        seq_at = put(struct.pack('<HH', 0x7001, len(sequences)) + struct.pack('<%dH' % len(offsets), *offsets) + data)
    struct.pack_into('<HHII', blob, 0, 0x1002, 0x0100, 0, 1)
    struct.pack_into('<7I', blob, 12, 0, 0, mods_at, index_at, records_at, terms_at, seq_at)
    return bytes(blob)

if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    with open(sys.argv[2], 'wb') as f:
        f.write(compile_layout(sys.argv[1]))
