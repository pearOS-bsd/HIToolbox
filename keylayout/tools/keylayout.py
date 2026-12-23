#!/usr/bin/env python3
"""keylayout.py: Apple's .keylayout format against Apple's own answers (SPDX-License-Identifier: BSD-2-Clause)

  keylayout.py gen   TRANSCRIPT NAME ID [--pear] > NAME.keylayout   write a .keylayout that answers like the transcript
  keylayout.py eval  FILE.keylayout                        print the transcript of a .keylayout (same format as kbprobe dump)
  keylayout.py diff  A B [--pear]                          compare two transcripts (either may be a .keylayout); exit 1 when they differ

--pear: the one intentional difference of pearOS's own layouts.  Where the Mac's layout (the transcript of gen, A of diff) types U+F8FF, Apple's private code point
for its logo (Option-Shift-K on US), ours types U+E9EA, the pear of the Bucharest fonts.  U+F8FF stays a normal character that our fonts draw (as a plain apple).

A transcript is the output of `kbprobe dump` (probe/kbprobe.c) run on a Mac: UCKeyTranslate for every Carbon modifier state (shift 2,
caps 4, option 8, control 16, command 1) and key code 0..127, from the state "none" (S0) and from every dead key state (S1.., plain and
shift only).  Dead key states are numbered by Apple's uchr; the comparison renames them by order of first appearance, so only the
behaviour counts.  The leftover state number Apple reports after a completed combination (` ds=65536`) is compared only with --strict.

The semantics of .keylayout (TN2056 / KeyboardLayout.dtd): a modifier combination selects a keyMap; a key gives `output` or runs an
`action`; `<when state= output= next=>` answers by state; a key in a dead key state that has no `when` for it gives the state's
terminator followed by the key's own answer in state none."""
import re, sys, xml.etree.ElementTree as ET
from collections import OrderedDict

CAPS = {1: 'command', 2: 'anyShift', 4: 'caps', 8: 'anyOption', 16: 'anyControl'}
APPLE, PEAR = '\uf8ff', '\ue9ea'

def pear(t):
    """Apple's answers with the pear in the place of U+F8FF -> (table, number of answers changed)"""
    out = {k: ('text', v[1].replace(APPLE, PEAR), v[2]) if v[0] == 'text' and APPLE in v[1] else v for k, v in t.items()}
    return out, sum(1 for k in t if out[k] != t[k])

PUA = 0xE000   # control characters cannot be parsed in XML 1.0 (expat): mapped into the private use area and back

def esc(s):
    return ''.join('&#x%04X;' % ord(c) if ord(c) < 0x20 or ord(c) in (0x7F, 0x22, 0x26, 0x27, 0x3C, 0x3E) or ord(c) > 0xFFFF else c for c in s)

def u2s(txt):
    """UTF-16 code units (as UCKeyTranslate gives them) to a string"""
    return b''.join(int(x[2:], 16).to_bytes(2, 'little') for x in txt.split()).decode('utf-16-le')

def s2u(s):
    b = s.encode('utf-16-le')
    return ' '.join('U+%04X' % int.from_bytes(b[i:i + 2], 'little') for i in range(0, len(b), 2))

# ---------------- transcript <-> table ----------------
def parse_transcript(path):
    """-> dict[(state, mod, key)] = ('text', str, ds) | ('dead', state) ; states as Apple numbered them"""
    t = {}
    for ln in open(path, encoding='utf-8'):
        if ln.startswith('#') or not ln.strip():
            continue
        m = re.match(r'S(\d+) M(\d+) K(\d+) (text|dead|error) ?(.*)$', ln.strip())
        if not m:
            raise SystemExit('bad transcript line: ' + ln)
        st, mod, key, kind, rest = int(m[1]), int(m[2]), int(m[3]), m[4], m[5]
        if kind == 'text':
            ds = 0
            mm = re.search(r' ds=(\d+)$', rest)
            if mm:
                ds = int(mm[1]); rest = rest[:mm.start()]
            t[(st, mod, key)] = ('text', u2s(rest), ds)
        elif kind == 'dead':
            t[(st, mod, key)] = ('dead', int(rest))
        else:
            t[(st, mod, key)] = ('error', rest)
    return t

def merge_equal_states(t):
    """states that answer alike to every key (and lead to states that do) are one state: Apple's TIS compiles a .keylayout into
    a uchr that may hold several copies of a state (chained dead keys), which is no difference in behaviour"""
    states = {k[0] for k in t} | {v[1] for v in t.values() if v[0] == 'dead'}
    cls = {s: 0 if s == 0 else 1 for s in states}
    rows = {}
    for (st, mod, key), v in t.items(): rows.setdefault(st, []).append(((mod, key), v))
    while True:
        sig = {}
        for s in states:
            sig[s] = (cls[s], tuple(sorted((mk, ('dead', cls[v[1]]) if v[0] == 'dead' else v[:2]) for mk, v in rows.get(s, []))))
        ids = {}
        new = {s: ids.setdefault(sig[s], len(ids)) for s in sorted(states)}
        if len(set(new.values())) == len(set(cls.values())): break
        cls = new
    rep = {}
    for s in sorted(states): rep.setdefault(cls[s], s)
    out = {}
    for (st, mod, key), v in t.items():
        out[(rep[cls[st]], mod, key)] = ('dead', rep[cls[v[1]]]) if v[0] == 'dead' else v
    return out

def canon(t):
    """rename the dead states in the order a walk from state 0 meets them (entries by modifier, key; first come first served),
    so that two numberings of the same machine give the same names. Error answers (Apple: -50 for a key without a mapping) are no answer."""
    t = {k: v for k, v in t.items() if v[0] != 'error'}
    t = merge_equal_states(t)
    ren = {0: 0}
    todo = [0]
    while todo:
        st = todo.pop(0)
        for k in sorted((k for k in t if k[0] == st), key=lambda k: (k[1], k[2])):
            v = t[k]
            if v[0] == 'dead' and v[1] not in ren:
                ren[v[1]] = len(ren); todo.append(v[1])
    for k in sorted(t):                       # states no walk from 0 reaches: by Apple's own number
        for n in (k[0], t[k][1] if t[k][0] == 'dead' else None):
            if n is not None and n not in ren: ren[n] = len(ren)
    out = {}
    for (st, mod, key), v in t.items():
        v2 = ('dead', ren.get(v[1], v[1])) if v[0] == 'dead' else v
        out[(ren.get(st, st), mod, key)] = v2
    return out

def dump(t):
    lines = []
    for (st, mod, key) in sorted(t):
        v = t[(st, mod, key)]
        if v[0] == 'text':
            lines.append('S%d M%02d K%03d text %s%s' % (st, mod, key, s2u(v[1]), (' ds=%d' % v[2]) if v[2] else ''))
        elif v[0] == 'dead':
            lines.append('S%d M%02d K%03d dead %d' % (st, mod, key, v[1]))
        else:
            lines.append('S%d M%02d K%03d error %s' % (st, mod, key, v[1]))
    return '\n'.join(lines) + '\n'

# ---------------- transcript -> .keylayout ----------------
def gen(tpath, name, ident, with_pear=False):
    t = canon(parse_transcript(tpath))
    if with_pear: t = pear(t)[0]
    mods = sorted({m for (s, m, k) in t if s == 0} | set(range(32)))
    states = sorted({s for (s, m, k) in t})
    # terminator of a state = what the state answers to a key that has no answer in state none (the key then gives the terminator alone);
    # UnicodeHexInput answers nothing there although its space bar answers a space, so the space bar is no witness
    term = {}
    unmapped = [k for k in range(128) if (0, 0, k) not in t]
    for s in states:
        if not s: continue
        v = None
        for k in unmapped:
            v = t.get((s, 0, k)); break
        if unmapped: term[s] = v[1] if v and v[0] == 'text' else ''
        else:
            v = t.get((s, 0, 49))
            if v and v[0] == 'text': term[s] = v[1]
    def s0(mod, key):
        v = t.get((0, mod, key))
        return v
    def follow(mod, key):
        """the dead key answers of this key under the modifier (plain follows mod 0, shift follows mod 2; other modifiers: none recorded)"""
        base = mod & 2 if mod & ~2 == 0 else None
        r = {}
        if base is None: return r
        for s in states:
            if not s: continue
            v = t.get((s, mod, key))
            if v is None: continue
            s0v = s0(mod, key)
            plain = term.get(s, '') + (s0v[1] if s0v and s0v[0] == 'text' else '')
            if s0v and s0v[0] == 'dead': plain = None
            if v[0] == 'text' and v[1] == plain: continue
            r[s] = v
        return r
    # a key map per distinct behaviour
    def sig(mod):
        row = []
        for key in range(128):
            row.append((s0(mod, key), tuple(sorted(follow(mod, key).items()))))
        return tuple(row)
    groups = OrderedDict()
    for mod in mods:
        groups.setdefault(sig(mod), []).append(mod)
    actions = OrderedDict()   # action body -> id
    def action_id(body):
        if body not in actions: actions[body] = 'a%d' % len(actions)
        return actions[body]
    maps = []
    for sg, ms in groups.items():
        keys = []
        for key, (v, fol) in enumerate(sg):
            if v is None and not fol: continue
            if not fol and v[0] == 'text':
                keys.append('\t\t\t<key code="%d" output="%s"/>' % (key, esc(v[1]))); continue
            whens = []
            if v is not None:
                whens.append(('none', ('next', canon_state(v[1])) if v[0] == 'dead' else ('output', v[1])))
            else:
                whens.append(('none', ('output', '')))
            for s, fv in fol:
                whens.append((str(s), ('next', fv[1]) if fv[0] == 'dead' else ('output', fv[1])))
            keys.append('\t\t\t<key code="%d" action="%s"/>' % (key, action_id(tuple(whens))))
        maps.append((ms, keys))
    maxout = max([len(v[1].encode('utf-16-le')) // 2 for v in t.values() if v[0] == 'text'] + [1])
    o = ['<?xml version="1.1" encoding="UTF-8"?>',
         '<!DOCTYPE keyboard SYSTEM "file://localhost/System/Library/DTDs/KeyboardLayout.dtd">',
         '<!-- %s: written by tools/keylayout.py from the answers of the Mac\'s layout of that name (UCKeyTranslate, probe/kbprobe.c) -->' % name,
         '<keyboard group="126" id="%d" name="%s" maxout="%d">' % (ident, name, maxout),
         '\t<layouts>', '\t\t<layout first="0" last="255" modifiers="mods" mapSet="maps"/>', '\t</layouts>',
         '\t<modifierMap id="mods" defaultIndex="0">']
    for i, (ms, keys) in enumerate(maps):
        o.append('\t\t<keyMapSelect mapIndex="%d">' % i)
        for m in ms:
            o.append('\t\t\t<modifier keys="%s"/>' % ' '.join(CAPS[b] for b in (1, 2, 4, 8, 16) if m & b))
        o.append('\t\t</keyMapSelect>')
    o.append('\t</modifierMap>'); o.append('\t<keyMapSet id="maps">')
    for i, (ms, keys) in enumerate(maps):
        o.append('\t\t<keyMap index="%d">' % i); o += keys; o.append('\t\t</keyMap>')
    o.append('\t</keyMapSet>')
    if actions:
        o.append('\t<actions>')
        for body, aid in actions.items():
            o.append('\t\t<action id="%s">' % aid)
            for st, (kind, val) in body:
                o.append('\t\t\t<when state="%s" %s="%s"/>' % (st, kind, esc(val) if kind == 'output' else val))
            o.append('\t\t</action>')
        o.append('\t</actions>')
        if any(term.values()):
            o.append('\t<terminators>')
            for s, tx in sorted((s, tx) for s, tx in term.items() if tx):
                o.append('\t\t<when state="%d" output="%s"/>' % (s, esc(tx)))
            o.append('\t</terminators>')
    o.append('</keyboard>')
    return '\n'.join(o) + '\n'

def canon_state(s): return s

# ---------------- .keylayout -> transcript ----------------
def eval_keylayout(path):
    raw = open(path, encoding='utf-8').read()
    raw = re.sub(r'<\?xml version="1\.1"', '<?xml version="1.0"', raw)
    raw = re.sub(r'<!DOCTYPE[^>]*>', '', raw)
    raw = re.sub(r'&#x([0-9A-Fa-f]{1,6});', lambda m: ('&#x%X;' % (PUA + int(m[1], 16))) if (int(m[1], 16) < 0x20 or int(m[1], 16) == 0x7F) and int(m[1], 16) not in (9, 10, 13) else m[0], raw)
    root = ET.fromstring(raw)
    def un(s):
        return ''.join(chr(ord(c) - PUA) if PUA <= ord(c) < PUA + 0x80 else c for c in (s or ''))
    lay = root.find('layouts/layout')
    mmap = {e.get('id'): e for e in root.findall('modifierMap')}[lay.get('modifiers')]
    kset = {e.get('id'): e for e in root.findall('keyMapSet')}[lay.get('mapSet')]
    kmaps = {int(e.get('index')): {int(k.get('code')): k for k in e.findall('key')} for e in kset.findall('keyMap')}
    # a keyMap may be derived from another (baseMapSet / baseIndex): not used by the layouts here
    for e in kset.findall('keyMap'):
        if e.get('baseIndex') is not None: raise SystemExit('baseIndex is not supported by this evaluator')
    acts = {}
    for a in root.findall('actions/action'):
        acts[a.get('id')] = {w.get('state'): w for w in a.findall('when')}
    term = {w.get('state'): un(w.get('output')) for w in root.findall('terminators/when')}
    # modifier combination -> map index: a <modifier keys="..."> lists the keys that must be down ("X?" may be); left and right are not told apart
    BIT = {'command': 1, 'shift': 2, 'caps': 4, 'option': 8, 'control': 16}
    sel = []
    for ks in mmap.findall('keyMapSelect'):
        for m in ks.findall('modifier'):
            req = opt = 0
            for tok in m.get('keys').split():
                base = tok.rstrip('?')
                for p in ('any', 'left', 'right'):
                    if base.lower().startswith(p) and base[len(p):].lower() in BIT: base = base[len(p):]
                bit = BIT[base.lower()]
                if tok.endswith('?'): opt |= bit
                else: req |= bit
            sel.append((req, opt, int(ks.get('mapIndex'))))
    def map_of(mod):
        for req, opt, idx in sel:
            if (mod & ~opt) == req: return idx
        return int(mmap.get('defaultIndex', 0))
    names = {}   # state name -> number, in order of first use
    t = {}
    def num(name):
        if name == 'none': return 0
        if name not in names: names[name] = len(names) + 1
        return names[name]
    def press(state, mod, key):
        km = kmaps.get(map_of(mod), {}).get(key)
        if km is None:                    # no key here: in a dead key state Apple still gives the terminator (measured)
            return ('text', term[state]) if state != 'none' and term.get(state) else None
        if km.get('output') is not None and km.get('action') is None:
            if state == 'none': return ('text', un(km.get('output')))
            a = {'none': km}              # a plain output is an action that only knows the state none
        else:
            a = acts[km.get('action')]
        if state == 'none':
            w = a.get('none')
            if w is None: return None
            if w.get('next') is not None: return ('dead', w.get('next'))
            return ('text', un(w.get('output'))) if w.get('output') else None
        w = a.get(state)
        if w is not None:
            if w.get('next') is not None: return ('dead', w.get('next'))
            return ('text', un(w.get('output')))
        base = press('none', mod, key)
        return ('text', term.get(state, '') + (base[1] if base and base[0] == 'text' else ''))
    todo = ['none']; done = set()
    while todo:
        st = todo.pop(0)
        if st in done: continue
        done.add(st)
        for mod in range(32):
            if st != 'none' and mod & ~2: continue
            for key in range(128):
                v = press(st, mod, key)
                if v is None or (v[0] == 'text' and v[1] == ''): continue
                if v[0] == 'dead':
                    t[(num(st), mod, key)] = ('dead', num(v[1])); todo.append(v[1])
                else:
                    t[(num(st), mod, key)] = ('text', v[1], 0)
    return t

def load(p):
    return eval_keylayout(p) if p.endswith('.keylayout') else parse_transcript(p)

def diff(a, b, strict=False, with_pear=False):
    A, B = canon(load(a)), canon(load(b))
    if with_pear:
        A, changed = pear(A)
        print('intentional difference: %d answers are U+E9EA (pear) where the Mac gives U+F8FF' % changed)
    if not strict:
        A = {k: (v[:2] if v[0] == 'text' else v) for k, v in A.items()}
        B = {k: (v[:2] if v[0] == 'text' else v) for k, v in B.items()}
    n = 0
    for k in sorted(set(A) | set(B)):
        if A.get(k) != B.get(k):
            n += 1
            if n <= 20: print('S%d M%02d K%03d: %r != %r' % (k + (A.get(k), B.get(k))))
    print('%d entries compared, %d differ' % (len(set(A) | set(B)), n))
    return 1 if n else 0

if __name__ == '__main__':
    a = sys.argv[1:]
    with_pear = '--pear' in a
    a = [x for x in a if x != '--pear']
    if len(a) == 4 and a[0] == 'gen': sys.stdout.write(gen(a[1], a[2], int(a[3]), with_pear))
    elif len(a) == 2 and a[0] == 'eval': sys.stdout.write(dump(canon(eval_keylayout(a[1]))))
    elif len(a) >= 3 and a[0] == 'diff': sys.exit(diff(a[1], a[2], '--strict' in a, with_pear))
    else: sys.exit(__doc__)
