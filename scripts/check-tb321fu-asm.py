#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Apple's arm64 assembler takes ';' for the start of a comment: in "isb; mrs %0, cntvct_el0" only the isb is assembled. Statements in
one asm string are therefore separated with \\n\\t. Prints every string that has a ';' and fails; --fix rewrites them."""
import re, sys
from pathlib import Path
fix = '--fix' in sys.argv
ASM = re.compile(r'\b(?:__asm__|__asm|asm)\b\s*(?:volatile|__volatile__|goto|\s)*\(')
STRING = re.compile(r'"(?:[^"\\]|\\.)*"')
bad = files = 0
for root in [a for a in sys.argv[1:] if a != '--fix']:
    root = Path(root)
    for path in ([root] if root.is_file() else sorted(p for p in root.rglob('*') if p.suffix in ('.c', '.cpp', '.h', '.hpp', '.mm', '.m'))):
        text = path.read_text(errors='surrogateescape'); out, last = [], 0; files += 1
        for m in ASM.finditer(text):
            i, depth = m.end(), 1
            while i < len(text) and depth:
                if text[i] == '"':
                    s = STRING.match(text, i)
                    if ';' in s.group():
                        bad += 1
                        print(f'{path}:{text.count(chr(10), 0, i) + 1}: {s.group()}')
                        out += [text[last:i], re.sub(r'\s*;\s*(?=")', r'\\n\\t', re.sub(r'\s*;\s*(?!")', r'\\n\\t', s.group()))]; last = s.end()
                    i = s.end(); continue
                depth += (text[i] == '(') - (text[i] == ')'); i += 1
        if fix and out: path.write_text(''.join(out) + text[last:], errors='surrogateescape')
if bad and not fix: raise SystemExit(f'FAIL: {bad} asm strings cut short by ";"')
print(f'PASS: asm strings, {files} files' + (f', {bad} rewritten' if fix else ''))
