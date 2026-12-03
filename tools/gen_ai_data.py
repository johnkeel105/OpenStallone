import re, os
# Generates game/ai_data.h: the master-AI move tables from
# CAIDATA.S (AI_CONT* vectors of entry tables; each entry is
# 10 words: rnd, last, hit, gabe_m, gabe_a, gabe_f, xfrom,
# xto, action, speed; a lone $FFFF word ends a table) and the
# action joy-byte lists from AI.S (dc.b button codes, -1 end).
base = os.path.expanduser(
    '~/workspace/daybreak-work/cliffhanger/srcpkg/'
    'Cliffhanger_Sega_Genesis_Project_Package')
eq = {}

def ev(expr):
    expr = expr.strip().split(';')[0].strip()
    # binary literals may be written in spaced groups: %00000010 01110000
    while re.search(r'%[01]+\s+[01]+', expr):
        expr = re.sub(r'%([01]+)\s+([01]+)', r'%\1\2', expr)
    expr = re.sub(r'\$([0-9a-fA-F]+)', lambda m: str(int(m.group(1), 16)), expr)
    expr = re.sub(r'%([01]+)', lambda m: str(int(m.group(1), 2)), expr)
    expr = re.sub(r'[A-Za-z_]\w*',
                  lambda m: str(eq[m.group(0).lower()])
                  if m.group(0).lower() in eq else m.group(0), expr)
    if re.search(r'[A-Za-z_]', expr):
        raise ValueError(expr)
    return eval(expr.replace('/', '//'), {}, {})

for _pass in range(5):
    for fname in ('CLIFHANG.S', 'NMES.S', 'GAME.S', 'MAIN.S', 'DETECT.S',
                  'TRIGEQUS.S', 'AI.S', 'CAIDATA.S'):
        for line in open(base + '/' + fname, errors='ignore'):
            m = re.match(r'^(\w+)\s+equ\s+(.+?)\s*$', line.rstrip('\n'))
            if m and m.group(1).lower() not in eq:
                try:
                    eq[m.group(1).lower()] = ev(m.group(2))
                except Exception:
                    pass

def blocks(fname):
    """label -> list of (kind, values) data lines, in file order."""
    out = {}
    cur = None
    for line in open(base + '/' + fname, errors='ignore'):
        m = re.match(r'^(\w+)\s+(dc\.l|dc\.w|dc\.b)\s+(.+)$', line.rstrip('\n'),
                     re.IGNORECASE)
        if m:
            cur = m.group(1)
            out.setdefault(cur, []).append((m.group(2).lower(), m.group(3)))
            continue
        m = re.match(r'^\s+(dc\.l|dc\.w|dc\.b)\s+(.+)$', line.rstrip('\n'),
                     re.IGNORECASE)
        if m and cur:
            out[cur].append((m.group(1).lower(), m.group(2)))
            continue
        m = re.match(r'^(\w+)\s*$', line.rstrip('\n'))
        if m:
            cur = m.group(1)
            out.setdefault(cur, [])
    return out

cai = blocks('CAIDATA.S')
ais = blocks('AI.S')

def wrap16(v):
    return v - 0x10000 if v >= 0x8000 else v

def wrap8(v):
    return v - 0x100 if v >= 0x80 else v

# byte lists live in both AI.S (actions) and CAIDATA.S
bytelists = {}
for src in (ais, cai):
    for label, lines in src.items():
        vals = []
        ok = True
        for kind, rest in lines:
            if kind != 'dc.b':
                ok = False
                break
            for tok in rest.split(';')[0].split(','):
                tok = tok.strip()
                if tok:
                    vals.append(wrap8(ev(tok)))
        if ok and vals:
            bytelists[label] = vals

# avalanch_ai: the avalanche boss speed script (CAIDATA.S;
# the ROM bytes at $A43A confirm this version over AI.S's).
_av = []
_in = False
for ln in open(base + '/CAIDATA.S', errors='ignore'):
    if ln.startswith('avalanch_ai'):
        _in = True
        ln = ln.split('dc.b', 1)[1] if 'dc.b' in ln else ''
        _av += [int(t) for t in ln.split(';')[0].split(',') if t.strip()]
        continue
    if _in:
        s = ln.strip()
        if s.startswith('dc.b'):
            _av += [int(t) for t in s[4:].split(';')[0].split(',') if t.strip()]
        elif s.startswith(';'):
            continue  # blank/comment lines inside the run
        elif s:
            break
avalanch_vals = _av

# action lists: AI.S dc.b byte lists (button codes, -1 end)
actions = {}
for label, lines in ais.items():
    vals = []
    ok = True
    for kind, rest in lines:
        if kind != 'dc.b':
            ok = False
            break
        for tok in rest.split(';')[0].split(','):
            tok = tok.strip()
            if tok:
                vals.append(ev(tok))
    if ok and vals:
        actions[label] = vals
# every byte list except the gunman fire patterns can serve as
# an action list (values are button codes, -1 end)
actions = {k: v for k, v in bytelists.items()
           if not k.startswith('AIGUNMAN')}

# entry tables: CAIDATA labels whose dc.w stream holds whole
# 10-word entries and ends with a lone $FFFF word
entries = {}
conts = {}
for label, lines in cai.items():
    if any(kind == 'dc.l' for kind, _ in lines):
        ptrs = []
        for kind, rest in lines:
            if kind == 'dc.l':
                ptrs += [t.strip() for t in rest.split(';')[0].split(',')
                         if t.strip()]
        if ptrs and all(p in bytelists for p in ptrs):
            conts[('BYTES', label)] = ptrs
        else:
            conts[label] = ptrs
        continue
    vals = []
    term = False
    for kind, rest in lines:
        if kind != 'dc.w':
            vals = []
            break
        toks = [t.strip() for t in rest.split(';')[0].split(',') if t.strip()]
        if len(toks) == 1:
            try:
                if wrap16(ev(toks[0])) == -1:
                    term = True
                    break
            except Exception:
                pass
        for t in toks:
            # action words are labels; keep them symbolic
            if re.fullmatch(r'[A-Za-z_]\w*', t) and t.lower() not in eq:
                vals.append(('LABEL', t))
            else:
                vals.append(wrap16(ev(t)))
    if term and vals and len(vals) % 10 == 0:
        entries[label] = [vals[i:i + 10] for i in range(0, len(vals), 10)]

out = []
out.append('// GENERATED by tools/gen_ai_data.py from the original')
out.append('// source package (CAIDATA.S move tables, AI.S action')
out.append('// lists). Do not hand-edit.')
out.append('inline constexpr uint8_t kAvalanchAi[] = {' +
           ', '.join(str(v) for v in avalanch_vals) + '};')
out.append('#pragma once')
out.append('#include <cstdint>')
out.append('namespace openstallone {')
out.append('struct AiEntry {')
out.append('  int16_t rnd, last, hit, gabeM, gabeA, gabeF;')
out.append('  int16_t xfrom, xto;')
out.append('  const uint8_t* action;')
out.append('  int16_t speed;')
out.append('};')
for label in sorted(actions):
    vals = ', '.join(str(v & 0xff) for v in actions[label])
    out.append(f'inline constexpr uint8_t kAction_{label}[] = {{{vals}}};')
for label in sorted(entries):
    canon = {k.lower(): k for k in actions}
    rows = []
    for e in entries[label]:
        cells = []
        for k, v in enumerate(e):
            if isinstance(v, tuple):
                cells.append(f'kAction_{canon.get(v[1].lower(), v[1])}')
            else:
                cells.append(str(v))
        rows.append('    {' + ', '.join(cells) + '}')
    out.append(f'inline constexpr AiEntry kAi_{label}[] = {{')
    out.append(',\n'.join(rows) + ',')
    out.append('    {-1, 0, 0, 0, 0, 0, 0, 0, nullptr, 0}};')
for label, vals in sorted(bytelists.items()):
    body = ', '.join(str(v) for v in vals)
    out.append(f'inline constexpr int8_t kBytes_{label}[] = {{{body}}};')
for key in sorted(conts, key=str):
    if isinstance(key, tuple):
        label = key[1]
        ptrs = ', '.join(f'kBytes_{p}' for p in conts[key])
        if label == 'AI_TABLEGUNMAN':
            out.append('inline constexpr const int8_t* kAiTableGunman[8] = '
                       f'{{{ptrs}, nullptr, nullptr, nullptr, nullptr, '
                       'nullptr, nullptr};')
        else:
            ptrs += ', nullptr' * max(0, 8 - len(conts[key]))  # varia 0-7
            out.append(f'inline constexpr const int8_t* kAiTable_{label}[] = {{{ptrs}}};')
    else:
        ptrs = ', '.join(f'kAi_{p}' for p in conts[key])
        out.append(f'inline constexpr const AiEntry* kAiCont_{key}[] = {{{ptrs}}};')
out.append('}  // namespace openstallone')
dest = os.path.expanduser('~/workspace/daybreak-work/openstallone/game/ai_data.h')
open(dest, 'w').write('\n'.join(out) + '\n')
print('actions:', len(actions), 'entry tables:', len(entries),
      'cont tables:', len(conts))
print('conts:', {k: len(v) for k, v in conts.items()})
print('wrote', dest, os.path.getsize(dest), 'bytes')
