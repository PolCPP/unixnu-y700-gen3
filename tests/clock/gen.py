# SPDX-License-Identifier: BSD-2-Clause-Patent
# gen.py <tree with the patched files> <out dir>: cuts the tested functions out of the kernel sources, unchanged
import sys,re
w,o=sys.argv[1:3]
m=open(f'{w}/osfmk/arm64/machine_routines.c').read(); u=open(f'{w}/bsd/kern/ubc_subr.c').read()
r=m[m.index('/* tb321fu timebase routine begin'):m.index('/* tb321fu timebase routine end */')]
a=m.index('static inline uint64_t\ntimebase_from_counter('); b=m.index('/*\n * Assumes fiq, irq disabled.\n */\nvoid\nml_set_decrementer')
open(f'{o}/routine.inc','w').write(r); open(f'{o}/convert.inc','w').write(m[a:b])
a=u.index('static bool\ncs_text_fixup_next('); b=u.index('/*\n * Applies the fixups that fall in this validated page of vp.'); 
c=u.index('uint32_t\ncs_text_fixup_page('); d=u.index('boolean_t\ncs_validate_range(')
open(f'{o}/fixup.inc','w').write(u[a:b]+u[c:d])
