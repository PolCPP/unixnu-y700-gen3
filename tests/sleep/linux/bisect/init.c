// init.c: the first and only program of a test start of this tablet's own Android kernel. Works through /list: a path loads that driver,
// @wait MS, @alone (processors 1 to 7 off), @end (restart; the "back to the bootloader" mark was set by arm.ko, the first driver of the list).
typedef long L;
static L sc(L n, L a, L b, L c, L d, L e) { register L x8 __asm__("x8") = n, x0 __asm__("x0") = a, x1 __asm__("x1") = b, x2 __asm__("x2") = c, x3 __asm__("x3") = d, x4 __asm__("x4") = e;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4) : "memory"); return x0; }
static void wait(L ms) { L t[2] = {ms / 1000, ms % 1000 * 1000000}; sc(101, (L)t, 0, 0, 0, 0); }
static char list[65536], path[] = "/sys/devices/system/cpu/cpu0/online";
void _start(void)
{
    L f, n, i, s = 0;
    sc(40, (L)"p", (L)"/proc", (L)"proc", 0, 0); sc(40, (L)"s", (L)"/sys", (L)"sysfs", 0, 0);
    f = sc(56, -100, (L)"/list", 0, 0, 0); n = sc(63, f, (L)list, sizeof list - 1, 0, 0);
    for (i = 0; i < n; ++i) {
        if (list[i] != '\n') continue;
        char *l = list + s; list[i] = 0; s = i + 1;
        if (l[0] == '/') { L m = sc(56, -100, (L)l, 0, 0, 0); if (m >= 0) { sc(273, m, (L)"", 0, 0, 0); sc(57, m, 0, 0, 0, 0); } }
        else if (l[0] == '@' && l[1] == 'w') { L v = 0; for (char *p = l + 6; *p; ++p) v = v * 10 + *p - '0'; wait(v); }
        else if (l[0] == '@' && l[1] == 'a') for (int c = 1; c < 8; ++c) { path[27] = '0' + c; L o = sc(56, -100, (L)path, 1, 0, 0); if (o >= 0) { sc(64, o, (L)"0", 1, 0, 0); sc(57, o, 0, 0, 0, 0); } }
        else if (l[0] == '@' && l[1] == 'e') { sc(81, 0, 0, 0, 0, 0); sc(142, 0xfee1dead, 672274793, 0xA1B2C3D4, (L)"bootloader", 0); }
    }
    for (;;) wait(1000);
}
