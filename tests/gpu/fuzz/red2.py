#!/usr/bin/env python3
# red2.py F.metal N OUT.metal - many smaller variants of kernel N: one statement or one parenthesised part replaced by something simple. The tablet says which still go wrong.
import re, sys
from probe_help import HELP
K = open(sys.argv[1]).read().split('//----\n'); k = K[int(sys.argv[2])]; out = []; seen = set()
def add(x):
    if x not in seen and len(out) < 330: seen.add(x); out.append(x)
at = k.index('{\n', k.index('kernel void')) + 2; head, body = k[:at], k[at:]
lines = body.split('\n')
# whole lines (only balanced ones)
for i, l in enumerate(lines):
    if l.count('{') == l.count('}') and '=' in l and not l.startswith('  uint i0') and 'O[i]=' not in l:
        add(head + '\n'.join(lines[:i] + lines[i+1:]))
        m = re.match(r'(\s*(?:u?int|u?short|u?char|half|float)[234]? v\d+=)(.+);$', l)
        if m: ty = re.match(r'\s*(\S+)', m[1])[1]; add(head + '\n'.join(lines[:i] + [m[1] + ty + '(3);'] + lines[i+1:]))
        m = re.match(r'(\s*[^=]+=)(.+);$', l)
        if m and re.match(r'\s*v\d+(\.\w+)?=', l): add(head + '\n'.join(lines[:i] + [m[1] + m[1].strip()[:-1].split('.')[0] + (('.' + m[1].strip()[:-1].split('.')[1]) if '.' in m[1] else '') + ';'] + lines[i+1:]))
# blocks
for i, l in enumerate(lines):
    if l.rstrip().endswith('{'):
        d = 0
        for j in range(i, len(lines)):
            d += lines[j].count('{') - lines[j].count('}')
            if d <= 0: break
        add(head + '\n'.join(lines[:i] + lines[j+1:]))
        if lines[j].strip() == '}': add(head + '\n'.join(lines[:i] + lines[i+1:j] + lines[j+1:]))
# typed parts: T(expr) -> T(1) / T(0) / argument of same-type calls
parts = []
for m in re.finditer(r'\b((?:u?int|u?short|u?char|half|float)[234]?|min|max|select|rotate|clamp|clz|ctz|reverse_bits|extract_bits|addsat|subsat|absdiff|hadd|rhadd|mulhi)\(', body):
    d = 0; args = []; s = m.end()
    for j in range(m.end() - 1, len(body)):
        c = body[j]
        if c in '([': d += 1
        if c in ')]': d -= 1
        if c == ',' and d == 1: args.append(body[s:j]); s = j + 1
        if d == 0: args.append(body[s:j]); break
    parts.append((j + 1 - m.start(), m.start(), j + 1, m[1], args))
for n, a, z, f, args in sorted(parts, reverse=True):
    old = body[a:z]
    if n < 9: continue
    if re.match(r'(u?int|u?short|u?char|half|float)', f):
        for r in (f + '(1)', f + '(0)'):
            if r != old: add(head + body[:a] + r + body[z:])
        if len(args) == 1:
            m2 = re.match(re.escape(f) + r'\((.*)\)$', args[0], re.S)
    elif f != 'extract_bits':
        for x in args[:2]: add(head + body[:a] + x + body[z:])
    else: add(head + body[:a] + args[0] + body[z:])
# exact floats: fl(a op b) -> a, b; functions of the kernel -> constant
for m in re.finditer(r'\b(fl|fma|floor|ceil|abs|rint|trunc|as_type<uint>|f\d+|cv)\(', body):
    d = 0; args = []; s = m.end()
    for j in range(m.end() - 1, len(body)):
        c = body[j]
        if c in '([': d += 1
        if c in ')]': d -= 1
        if c == ',' and d == 1: args.append(body[s:j]); s = j + 1
        if d == 0: args.append(body[s:j]); break
    if m[1].startswith('f') and m[1][1:].isdigit():
        add(head + body[:m.start()] + '1' + body[j+1:])
    elif m[1] == 'as_type<uint>': pass
    else:
        for x in args: add(head + body[:m.start()] + x + body[j+1:])
        add(head + body[:m.start()] + '1.0f' + body[j+1:])
for m in re.finditer(r'z=rotate\(z,5u\)\^[^;]+;', body): add(head + body[:m.start()] + body[m.end():])
pre = head[:head.index('kernel void')]; kv = head[len(pre):]
for l in pre.split('\n'):
    m = re.match(r'static (?:constant|__attribute__\(\(noinline\)\))? ?\w+ (t\d+|f\d+)[\[(]', l)
    if m and len(re.findall(r'\b%s\b' % m[1], k)) == 1: out.insert(0, k.replace(l + '\n', ''))
open(sys.argv[3], 'w').write('//----\n'.join(out))
