// SPDX-License-Identifier: GPL-2.0-only
// qdss.ko: tells the always-on processor about the trace clock, as Linux's trace drivers do when they load. SAY bits: 1 = "on", 2 = "off"; 0 only opens the channel.
typedef unsigned int u32; typedef unsigned long u64;
extern int _printk(const char *format, ...); extern void *ioremap_prot(u64 at, u64 bytes, u64 prot);
static volatile u32 *r, *bell; static u32 box; static int went = 1;
static inline u64 now(void) { u64 v; __asm__ volatile("isb\n mrs %0, cntvct_el0" : "=r"(v)); return v; }
static void delay(u64 us) { u64 hz, t = now(); __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz)); while (now() - t < us * (hz / 1000) / 1000) ; }
static void ring(void) { __asm__ volatile("dsb sy"); bell[3] = 0; __asm__ volatile("dsb sy"); }
static void until(u32 word, u32 value) { u32 k; for (k = 0; k < 20000; ++k) { if (r[word] == value) return; delay(10); } went = 0; }
static void say(const char *s) { volatile u32 *b = r + box / 4; u32 i, n = 0; for (i = 0; i < 16; ++i) { u32 w = 0, k; for (k = 0; k < 4; ++k) if (s[n]) w |= (u32)(unsigned char)s[n++] << (8 * k); b[1 + i] = w; } __asm__ volatile("dsb sy"); b[0] = 64; ring(); until(box / 4, 0); }
int init_module(void)
{
    r = ioremap_prot(0xc300000, 0x1000, 0x68000000000f13ul); bell = ioremap_prot(0x406000, 0x1000, 0x68000000000f13ul); box = r[14];
    if (r[0] != 0x4d41494c || box > 0x3a0 || (box & 3)) { _printk("qdss: no mailbox %x %x\n", r[0], box); return -11; }
    if (!(r[9] == 0xffff && r[10] == 0xffff && r[11] == 0xffff && r[5] == 0xffff && r[12] == 0xffff)) {
        r[4] = r[3]; r[9] = 0xffff; ring(); until(10, 0xffff); r[11] = 0xffff; ring(); until(5, 0xffff); r[6] = 0xffff; ring(); until(12, 0xffff); }
    if (SAY & 1) say("{class: clock, res: qdss, val: 1}");
    if (SAY & 2) say("{class: clock, res: qdss, val: 0}");
    _printk("qdss: said %d, %s\n", SAY, went ? "all taken" : "NOT taken");
    // Told by the time until the restart: 6 s more when the mailbox did not answer
    if (!went) { u32 s; for (s = 0; s < 6; ++s) delay(1000000); }
    return -11;
}
void cleanup_module(void) {}
