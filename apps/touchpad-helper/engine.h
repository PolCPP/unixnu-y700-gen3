// Turns the reports of a Windows precision touchpad into pointer, click, scroll and swipe actions.
// No macOS calls in here, so it can be tested with made-up fingers (test.m).
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct { bool tip; int id; double x, y; } Contact;            // centimetres, from the top left
typedef enum { ScrollBegan = 1, ScrollChanged = 2, ScrollEnded = 4 } ScrollPhase;
typedef enum { SwipeLeft, SwipeRight, SwipeUp, SwipeDown } Swipe;

typedef struct {                                                       // what the engine asks for
  void (*move)(double dx, double dy);                                  // points
  void (*button)(int which, bool down);                                // 0 left, 1 right
  void (*scroll)(double dx, double dy, int phase, int momentum);       // points, fingers' direction
  void (*swipe)(Swipe way);
} Actions;

typedef struct { double speed, scroll; bool tap, swipes; } Settings;

enum { kFingers = 8 };
typedef enum { ModeNone, ModeMove, ModeScroll, ModeSwiped } Mode;

typedef struct {
  Actions act; Settings set;
  Contact last[kFingers];
  int count, most;
  double began, seen, travel, speed;                                   // of this touch, from first finger to last
  double sumX, sumY;                                                   // since the number of fingers changed
  bool pressed, wasPressed; int which;
  Mode mode; int lock;                                                 // scroll lock: 0 free, 1 up and down, 2 sideways
  double vx, vy, coastAt; bool coasting;
} Engine;

static const double kDead = 0.04, kTapTime = 0.25, kTapTravel = 0.15, kSwipe = 1.2, kLost = 0.3;

static void coastStop(Engine *e) {
  if (e->coasting) { e->coasting = false; e->act.scroll(0, 0, 0, 3); }
}

static void scrollEnd(Engine *e, double now, bool coast) {
  if (e->mode != ModeScroll) return;
  e->act.scroll(0, 0, ScrollEnded, 0);
  e->mode = ModeSwiped;                                                // a finger left behind does not move the pointer
  if (coast && now - e->coastAt < 0.05 && hypot(e->vx, e->vy) > 120) { e->coasting = true; e->coastAt = now; e->act.scroll(0, 0, 0, 1); }
}

// Call about 100 times a second while coasting, and now and then otherwise.
static void engineTick(Engine *e, double now) {
  if (e->count && now - e->seen > kLost) {                             // the reports stopped: treat as let go, but not as a tap
    scrollEnd(e, now, false);
    e->count = 0; e->mode = ModeNone;
    for (int i = 0; i < kFingers; i++) e->last[i].tip = false;
  }
  if (e->pressed && now - e->seen > 5 && !e->count) { e->pressed = false; e->act.button(e->which, false); }
  if (!e->coasting) return;
  double dt = now - e->coastAt; if (dt <= 0) return;
  if (dt > 0.05) dt = 0.05;
  e->coastAt = now;
  double k = exp(-dt / 0.325);
  e->act.scroll(e->vx * dt, e->vy * dt, 0, 2);
  e->vx *= k; e->vy *= k;
  if (hypot(e->vx, e->vy) < 15) coastStop(e);
}

static void engineReport(Engine *e, const Contact *c, int n, int buttons, double now) {
  Contact next[kFingers] = {0};
  int count = 0, matched = 0, best = -1;
  double dx = 0, dy = 0, bestLength = -1, bx = 0, by = 0;
  if (e->count && now - e->seen > kLost) engineTick(e, now);
  for (int i = 0; i < n; i++) {
    if (!c[i].tip || c[i].id < 0 || c[i].id >= kFingers || next[c[i].id].tip) continue;
    next[c[i].id] = c[i]; count++;
    const Contact *o = &e->last[c[i].id];
    if (!o->tip) continue;
    double x = c[i].x - o->x, y = c[i].y - o->y;
    if (hypot(x, y) > 2) continue;                                     // no finger goes 2 cm between two reports
    matched++; dx += x; dy += y;
    if (hypot(x, y) > bestLength) { bestLength = hypot(x, y); best = i; bx = x; by = y; }
  }
  if (matched) { dx /= matched; dy /= matched; }
  double dt = now - e->seen; if (dt < 0.004) dt = 0.004; if (dt > 0.05) dt = 0.05;
  e->seen = now;
  memcpy(e->last, next, sizeof next);

  if (count && !e->count) {                                            // a new touch
    coastStop(e);
    e->began = now; e->most = 0; e->travel = 0; e->mode = ModeNone; e->wasPressed = e->pressed; e->speed = 0;
  }
  if (count > e->most) e->most = count;

  if (buttons && !e->pressed) {
    scrollEnd(e, now, false);
    e->pressed = e->wasPressed = true; e->which = (buttons & 2) || count >= 2; e->act.button(e->which, true);
  } else if (!buttons && e->pressed) {
    e->pressed = false; e->act.button(e->which, false);
    e->mode = count == 1 ? ModeMove : ModeSwiped;
  }

  if (count != e->count) {
    if (e->mode == ModeScroll) scrollEnd(e, now, count < 2);
    else if (count > e->count && e->mode == ModeMove && !e->pressed) e->mode = ModeNone;
    e->sumX = e->sumY = 0; e->vx = e->coasting ? e->vx : 0; e->vy = e->coasting ? e->vy : 0; e->lock = 0;
    if (!count && e->count && e->set.tap && !e->wasPressed && e->mode == ModeNone && e->most <= 2 && now - e->began < kTapTime &&
        e->travel < kTapTravel) {
      e->act.button(e->most == 2, true); e->act.button(e->most == 2, false);
    }
    e->count = count;
    if (!count) e->mode = ModeNone;
    return;
  }
  if (!count || !matched) return;

  if (e->pressed) { dx = bx; dy = by; }                                // one finger holds the button, the other one drags
  e->travel += hypot(dx, dy); e->sumX += dx; e->sumY += dy;
  double gone = hypot(e->sumX, e->sumY);

  if (e->pressed || count == 1) {
    if (e->mode == ModeSwiped && !e->pressed) return;
    if (e->mode != ModeMove && gone < (e->pressed ? 0.08 : kDead)) return;
    e->mode = ModeMove;
    e->speed += (hypot(dx, dy) / dt - e->speed) * 0.35;                // cm a second, smoothed
    double f = e->speed / 28; if (f > 1) f = 1;
    double gain = (48 + 150 * f * f * (3 - 2 * f)) * e->set.speed;     // points a cm: fine when slow, far when fast
    e->act.move(dx * gain, dy * gain);
  } else if (count == 2) {
    if (e->mode == ModeSwiped) return;
    int phase = ScrollChanged;
    if (e->mode != ModeScroll) {
      if (gone < 0.06) return;
      e->mode = ModeScroll; phase = ScrollBegan; e->vx = e->vy = 0;
      e->lock = fabs(e->sumY) > 1.7 * fabs(e->sumX) ? 1 : fabs(e->sumX) > 1.7 * fabs(e->sumY) ? 2 : 0;
    }
    if (e->lock == 1) dx = 0;
    if (e->lock == 2) dy = 0;
    double v = hypot(dx, dy) / dt, f = v / 30; if (f > 1) f = 1;
    double gain = (55 + 110 * f) * e->set.scroll;
    dx *= gain; dy *= gain;
    e->vx += (dx / dt - e->vx) * 0.4; e->vy += (dy / dt - e->vy) * 0.4;
    if (hypot(dx, dy) > 0.01) e->coastAt = now;
    e->act.scroll(dx, dy, phase, 0);
  } else if (e->mode != ModeSwiped && e->set.swipes && gone > kSwipe) {
    e->mode = ModeSwiped;
    e->act.swipe(fabs(e->sumX) > fabs(e->sumY) ? (e->sumX < 0 ? SwipeLeft : SwipeRight) : (e->sumY < 0 ? SwipeUp : SwipeDown));
  }
  (void)best;
}

// Report 6 of the A1916 (Hailuck 21ce:b907): four fingers of 4 bytes, then the buttons. False if it is something else.
static bool decodeA1916(const uint8_t *r, long size, Contact out[4], int *buttons) {
  if (size < 18 || r[0] != 6) return false;
  for (int i = 0; i < 4; i++) {
    const uint8_t *p = r + 1 + 4 * i;
    out[i].tip = (p[0] & 3) == 3;                                      // touching, and not a palm
    out[i].id = p[0] >> 2 & 7;
    out[i].x = (p[1] | (p[2] & 15) << 8) / 250.0;                      // 2749 steps on 11 cm, 1099 on 4.4 cm
    out[i].y = (p[2] >> 4 | p[3] << 4) / 250.0;
  }
  *buttons = r[17] & 3;
  return true;
}
