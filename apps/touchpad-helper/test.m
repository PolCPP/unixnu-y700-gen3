#include "engine.h"
static double X, Y, SX, SY; static int L, R, LU, RU, B, C, E_, MB, MC, ME, SW[4];
static void mv(double x, double y) { X += x; Y += y; }
static void bt(int w, bool d) { d ? (w ? R++ : L++) : (w ? RU++ : LU++); }
static void sc(double x, double y, int p, int m) { SX += x; SY += y; B += p == 1; C += p == 2; E_ += p == 4; MB += m == 1; MC += m == 2; ME += m == 3; }
static void sw(Swipe w) { SW[w]++; }
static Engine e; static double t; static int bad;
static void zero(void) { X = Y = SX = SY = 0; L = R = LU = RU = B = C = E_ = MB = MC = ME = 0; memset(SW, 0, sizeof SW); }
static void put(int n, double x, double y, int buttons) {               // n fingers side by side, through the real report format
  uint8_t r[20] = { 6 }; Contact c[4]; int b;
  for (int i = 0; i < n; i++) { int a = (int)lround((x + 1.5 * i) * 250), d = (int)lround(y * 250); uint8_t *p = r + 1 + 4 * i;
    p[0] = 3 | i << 2; p[1] = a; p[2] = a >> 8 | (d & 15) << 4; p[3] = d >> 4; }
  r[17] = buttons;
  if (!decodeA1916(r, 20, c, &b)) bad++;
  t += 0.008; engineReport(&e, c, 4, b, t);
}
static void slide(int n, double x, double y, double dx, double dy, int steps, int b) { for (int i = 0; i <= steps; i++) put(n, x + dx * i / steps, y + dy * i / steps, b); }
static void rest(double s) { for (double z = 0; z < s; z += 0.008) { t += 0.008; engineTick(&e, t); } }
#define OK(name, what) do { bool k = (what); printf("%s %s\n", k ? "ok  " : "FAIL", name); bad += !k; } while (0)
int main(void) {
  e.act = (Actions){ mv, bt, sc, sw }; e.set = (Settings){ 1, 1, true, true }; t = 100;
  zero(); slide(1, 2, 2, 3, 0, 40, 0); put(0, 0, 0, 0); OK("one finger right moves right, no click", X > 150 && fabs(Y) < 1 && !L && !B);
  double fast = X; zero(); slide(1, 2, 2, 3, 0, 200, 0); put(0, 0, 0, 0); OK("slow is finer than fast", X > 80 && X < fast * 0.8); rest(1);
  zero(); slide(1, 5, 1, 0, 2, 40, 0); put(0, 0, 0, 0); OK("down moves down", Y > 90 && fabs(X) < 1); rest(1);
  zero(); slide(1, 5, 2, 0.02, 0, 8, 0); put(0, 0, 0, 0); OK("tap clicks once, pointer still", L == 1 && LU == 1 && !R && !X); rest(1);
  zero(); slide(2, 5, 2, 0.02, 0, 8, 0); put(0, 0, 0, 0); OK("two-finger tap is a right click", R == 1 && RU == 1 && !L); rest(1);
  zero(); put(1, 5, 2, 0); put(2, 5, 2, 0); slide(2, 5, 2, 0, 0, 6, 0); put(1, 5, 2, 0); put(0, 0, 0, 0); OK("uneven two-finger tap is still right", R == 1 && !L); rest(1);
  zero(); slide(1, 5, 2, 0, 0, 80, 0); put(0, 0, 0, 0); OK("long rest is no tap", !L && !R); rest(1);
  zero(); slide(2, 4, 1, 0, 2, 30, 0); double at = SY; put(0, 0, 0, 0); rest(3);
  OK("two fingers down scroll, begin and end once", at > 100 && fabs(SX) < 0.01 && B == 1 && E_ == 1 && !X && !L);
  OK("it coasts on and stops", SY > at * 1.1 && MB == 1 && ME == 1 && !e.coasting);
  zero(); slide(2, 4, 1, 0, 2, 30, 0); slide(2, 4, 3, 0, 0, 30, 0); put(0, 0, 0, 0); rest(1); OK("held before letting go: no coast", !MB); 
  zero(); slide(2, 4, 1, 0, 2, 30, 0); slide(1, 4, 3, 1, 0, 20, 0); put(0, 0, 0, 0); OK("finger left after a scroll does not move", !X && !L); rest(3);
  zero(); slide(2, 4, 1, 0, 2, 30, 0); put(0, 0, 0, 0); rest(0.05); put(1, 5, 2, 0); OK("a touch stops the coast", MB == 1 && ME == 1 && !e.coasting); slide(1, 5, 2, 0, 0, 60, 0); put(0, 0, 0, 0); rest(1);
  zero(); slide(3, 5, 2, -2.5, 0, 25, 0); put(0, 0, 0, 0); OK("three fingers left: one swipe", SW[SwipeLeft] == 1 && !SW[SwipeRight] && !X && !B && !L); rest(1);
  zero(); slide(3, 2, 3, 0, -2, 25, 0); put(0, 0, 0, 0); OK("three fingers up: one swipe", SW[SwipeUp] == 1 && !X && !B); rest(1);
  zero(); slide(1, 5, 2, 0, 0, 5, 0); slide(1, 5, 2, 0, 0, 5, 1); slide(1, 5, 2, 0, 0, 3, 0); put(0, 0, 0, 0); OK("a real click clicks once, no extra tap", L == 1 && LU == 1); rest(1);
  zero(); slide(2, 5, 2, 0, 0, 5, 0); slide(2, 5, 2, 0, 0, 5, 1); slide(2, 5, 2, 0, 0, 3, 0); put(0, 0, 0, 0); OK("a click with two fingers is right", R == 1 && RU == 1 && !L); rest(1);
  zero(); slide(1, 3, 2, 0, 0, 5, 1); slide(1, 3, 2, 2, 0, 30, 1); OK("dragging moves while held", L == 1 && !LU && X > 80); put(1, 5, 2, 0); put(0, 0, 0, 0); OK("and lets go", LU == 1 && !R); rest(1);
  zero(); slide(1, 5, 2, 0, 0, 4, 0); t += 1; engineTick(&e, t); OK("reports stop: let go, no tap", e.count == 0 && !L);
  uint8_t key[8] = { 1, 0, 0, 4 }; Contact c[4]; int b; OK("key presses are refused", !decodeA1916(key, 8, c, &b));
  printf("%d problems\n", bad); return bad != 0;
}
