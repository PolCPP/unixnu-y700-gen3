/* The Wi-Fi worker's own rule, on a pretended clock, with the real nw_awdl_bridge.c: how often does it go round in a minute? */
#include BRIDGE
int printf(const char *, ...);
static uint64_t T = 1000000000000ULL;            /* ns */
static unsigned held;
static struct nw_roc_engine Roc; static struct nw_vdev_table Vd;
static struct nw_sta_coex_state Coex;
static int syncRc, setups, answers, ends, ups, downs, verbose;
static uint64_t offerAt, answerAt;
void *malloc(unsigned long); void *calloc(unsigned long, unsigned long); void free(void *);
int vsnprintf(char *, unsigned long, const char *, __builtin_va_list);
void *lx_alloc(size_t n, int zero) { return zero ? calloc(1, n) : malloc(n); }
void lx_free(const void *p) { free((void *)p); }
void lx_log(int l, const char *f, ...) { char b[600]; __builtin_va_list a; __builtin_va_start(a, f); vsnprintf(b, sizeof b, f, a); __builtin_va_end(a);
  if (strstr(b, "fast up")) ups++; if (strstr(b, "fast down")) downs++; if (strstr(b, "ba end")) ends++;
  if (verbose) printf("    [%llu] %s\n", T / 1000000ULL, b); }
void lx_mutex_lock(struct mutex *m) { (void)m; } void lx_mutex_unlock(struct mutex *m) { (void)m; }
u64 lx_now_ms(void) { return T / 1000000ULL; } u64 lx_now_ns(void) { return T; }
void lx_rtnl_lock(void) {} void lx_rtnl_unlock(void) {}
void lx_spin_enter(void) { held++; } void lx_spin_leave(void) { held--; }
void cfg80211_init_wdev(struct wireless_dev *w) { (void)w; }
void cfg80211_register_wdev(struct cfg80211_registered_device *r, struct wireless_dev *w) { (void)r; (void)w; }
void cfg80211_stop_p2p_device(struct cfg80211_registered_device *r, struct wireless_dev *w) { (void)r; (void)w; }
struct ieee80211_channel *ieee80211_get_channel_khz(struct wiphy *w, u32 f) { (void)w; (void)f; return NULL; }
struct net_device *nw_cfg80211_primary(void) { return NULL; }
void nw_mainline_p2p_coex_get(struct nw_sta_coex_state *o) { *o = Coex; }
struct nw_roc_engine *nw_mainline_p2p_roc(void) { return &Roc; }
struct nw_vdev_table *nw_mainline_p2p_vdevs(void) { return &Vd; }
void nw_wifi_status_get(struct nw_wifi_status *s) { memset(s, 0, sizeof *s); }
void wiphy_work_flush(struct wiphy *w, struct wiphy_work *k) { (void)w; (void)k; }

static int d_sync(void *c, const uint8_t m[6], uint32_t f, uint8_t b) { (void)c; (void)m; (void)f; (void)b; return syncRc; }
static int d_peer(void *c, const uint8_t m[6], int v, uint8_t n) { (void)c; (void)m; (void)v; (void)n; return 0; }
static int d_reset(void *c, const uint8_t m[6]) { (void)c; (void)m; return 0; }
static int d_ba(void *c, const uint8_t m[6], uint8_t t, uint16_t w, uint16_t s) { (void)c; (void)m; (void)t; (void)w; (void)s; setups++; return 0; }
static int d_data(void *c, const uint8_t *f, size_t n, uint8_t t, int r) { (void)c; (void)f; (void)n; (void)t; (void)r; return 0; }
static int d_mgmt(void *c, const uint8_t *f, size_t n, int a) { (void)c; (void)a; if (n == 33 && f[24] == 3 && f[25] == 1) { answers++; if (!answerAt) answerAt = T; } return 0; }
static void d_down(void *c) { (void)c; }
static const struct nw_awdl_hw_dp_ops Ops = { .sync_vdev = d_sync, .ensure_peer = d_peer, .reset_peer = d_reset, .setup_rx_ba = d_ba, .tx_data = d_data, .tx_mgmt = d_mgmt, .teardown = d_down };

static const uint8_t Me[6] = { 0x02, 1, 2, 3, 4, 5 }, You[6] = { 0x02, 9, 9, 9, 9, 9 };
enum { OFFER = 0, ANSWER = 1, END = 2 };
static int frame(int act) {
  uint8_t f[40] = { 0xd0 }; memcpy(f + 4, Me, 6); memcpy(f + 10, You, 6); memcpy(f + 16, nw_awdl_default_bssid, 6);
  f[24] = 3; f[25] = (uint8_t)act; f[26] = act == END ? 0 : 7;
  uint16_t bap = 2u | 64u << 6;
  if (act == OFFER) { f[27] = (uint8_t)bap; f[28] = (uint8_t)(bap >> 8); } else if (act == ANSWER) { f[29] = (uint8_t)bap; f[30] = (uint8_t)(bap >> 8); } else { f[27] = 8; f[28] = 1; }
  return nw_awdl_ba_rx_hook(f, act == END ? 30 : 33, 5180);
}
static void neighbour(int here) {   /* one we know the clock of */
  struct nw_awdl_peer *p = &g_awdl_rt->proto.peers[0];
  if (!here) { memset(p, 0, sizeof *p); g_awdl_rt->proto.peer_count = 0; return; }
  p->in_use = p->has_sync = true; memcpy(p->mac, You, 6); p->last_freq_mhz = 5180; p->last_seen_ms = lx_now_ms(); g_awdl_rt->proto.peer_count = 1;
}
/* nw_wifi_step() and the loop of Tb710fuWifiDriver.cpp: busy, then round again at once, else a wait of 1 ms. A pass costs 20 us. */
static unsigned run(uint64_t ms, int keep) {
  uint64_t end = T + ms * 1000000ULL; unsigned n = 0;
  while (T < end) { if (keep) neighbour(1); nw_awdl_bridge_step(); n++; T += 20000; if (!nw_awdl_bridge_pending()) T += 1000000; }
  return n;
}
static void fresh(void) {
  nw_wifi_awdl_configure(0, 0, NULL); nw_awdl_bridge_step(); memset(&Roc, 0, sizeof Roc); memset(&Vd, 0, sizeof Vd);
  Coex = (struct nw_sta_coex_state){ .radio_enabled = true, .connected = true, .home_freq_mhz = 5180 };
  syncRc = setups = answers = ends = ups = downs = 0; offerAt = answerAt = 0;
  nw_awdl_bridge_register_hw_dp(&Ops, NULL); nw_wifi_awdl_configure(1, 3, Me); run(30000, 0);   /* the lively start is over */
  setups = answers = ends = ups = downs = 0;
}
static int bad, scenes;
static void say(const char *what, int ok, const char *fmt, unsigned a, unsigned b) {
  char t[200]; __builtin_snprintf(t, sizeof t, fmt, a, b); scenes++; bad += !ok; printf("%s  %-62s %s\n", ok ? "ok   " : "WRONG", what, t);
}
#define CALM 60100u   /* a minute of 1 ms waits is 58,800 passes */
static void calm(const char *what, int act, int minutes) {
  fresh(); if (act >= 0) frame(act);
  unsigned most = 0, last = 0; for (int i = 0; i < minutes; i++) { last = run(60000, 0); if (last > most) most = last; }
  say(what, most <= CALM && g_awdl_rt->ba_rx_count == 0, "%u passes in the worst minute, %u left in the queue", most, g_awdl_rt->ba_rx_count);
}
int main(int argc, char **argv) {
  (void)argv; verbose = argc > 1;
  nw_awdl_bridge_init();
  calm("no frame at all", -1, 5);
  calm("path down, the other side ends a session", END, 5);
  calm("path down, a late answer to our offer", ANSWER, 5);
  calm("path down, an offer from somebody unknown", OFFER, 5);
  { fresh(); unsigned most = 0; for (int i = 0; i < 30; i++) { frame(i % 3); unsigned n = run(10000, 0); if (n > most) most = n; }
    say("path down, a frame every 10 s for 5 minutes", most * 6 <= CALM, "%u passes in the worst 10 s", most, 0); }
  { fresh(); for (int i = 0; i < 20; i++) frame(END); unsigned n = run(60000, 0); say("path down, 20 frames at once", n <= CALM, "%u passes in the minute", n, 0); }
  { fresh(); Coex.sleeping = true; Coex.connected = false; run(5000, 0); frame(END); Coex.sleeping = false; Coex.connected = true; unsigned n = run(60000, 0);
    say("a frame around a sleep of the radio", n <= CALM, "%u passes in the minute after", n, 0); }
  { fresh(); syncRc = -5; neighbour(1); frame(OFFER); unsigned n = run(2000, 1); neighbour(0); n = run(60000, 0);
    say("an offer, but the chip refuses the path", n <= CALM, "%u passes in the minute after", n, 0); }
  { fresh(); neighbour(1); offerAt = T; frame(OFFER); run(1000, 1);
    say("an offer from a neighbour opens the path and is taken", ups == 1 && setups == 1 && answers == 1 && answerAt && answerAt - offerAt < 3000000, "path up %u times, answered after %u us", (unsigned)ups, answerAt ? (unsigned)((answerAt - offerAt) / 1000) : 0u);
    frame(END); run(100, 1); say("path up, the end of a session is read at once", ends == 1 && g_awdl_rt->ba_rx_count == 0, "read %u times, %u left", (unsigned)ends, g_awdl_rt->ba_rx_count);
    neighbour(0); run(30000, 0); int d = downs; frame(END); unsigned n = run(60000, 0);
    say("the path went down, 30 s later one more frame (the night's case)", d == 1 && n <= CALM, "down %u times, %u passes in the minute after", (unsigned)d, n); }
  say("locks", held == 0, "%u still held", held, 0);
  printf("%d of %d right\n", scenes - bad, scenes); return bad != 0;
}
