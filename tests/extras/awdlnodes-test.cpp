// The neighbours on awdl0: who is announced to the IP stack, and when they are withdrawn.
#include <cstdio>
#include <cstring>
#include "WifiAwdlCore.h"
static int bad;
#define OK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); bad++; } } while (0)
static sheng_awdl_nodes n; static sheng_awdl_node_event ev[32];
static int kinds() { int r = 0; const uint32_t k = sheng_awdl_nodes_take_events(&n, ev, 32); for (uint32_t i = 0; i < k; i++) r = r * 10 + ev[i].kind; return r; }
// What goes to the radio.
static size_t pushed; static int on = -1;
static int cfg(void *, int enable, uint32_t, const uint8_t *) { on = enable; if (!enable) pushed = 0; return 0; }
static int tlvs(void *, const uint8_t *, size_t len) { pushed = len; return 0; }
static void quiesce(void *) { on = 0; pushed = 0; }
static sheng_awdl_ioctl_state st;
static void searching(const sheng_awdl_ops &ops);
static int services(const sheng_awdl_ops &ops, bool drop, const uint8_t *rec, size_t len) {
  uint8_t b[256] = {}; b[10] = drop; b[16] = (uint8_t)len; memcpy(b + 20, rec, len); int32_t v = 0; uint32_t n = 20 + (uint32_t)len; const sheng_awdl_errnos e = {22, 102};
  return sheng_awdl_handle_ioctl(&st, &ops, &e, 1, SHENG_A80211_AWDL_PEER_SVC_REQ, &v, &n, b, n);
}
static int sync(const sheng_awdl_ops &ops, uint32_t want) {
  uint32_t b[3] = {1, 0, want}; int32_t v = 0; uint32_t n = 12; const sheng_awdl_errnos e = {22, 102};
  return sheng_awdl_handle_ioctl(&st, &ops, &e, 1, SHENG_A80211_AWDL_SYNC_ENABLED, &v, &n, (uint8_t *)b, 12);
}
static void kept() {
  // <name>._ab._tcp.local PTR, as wifip2pd sends it: keyLen, key (name 00 rrtype 01), valLen, fragOff, value
  const uint8_t drop[] = {2, 27, 0, 14, 0, 8, '_', 'a', 'i', 'r', 'd', 'r', 'o', 'p', 0xc0, 0x0c, 0, 0x0c, 1, 5, 0, 0, 0, 2, 'm', 'e', 0xc0, 0x27, 0, 0};
  uint8_t rec[30]; memcpy(rec, drop, sizeof rec); rec[1] = 27; rec[3] = 14;
  sheng_awdl_ops ops; memset(&ops, 0, sizeof ops); ops.configure = cfg; ops.set_service_tlvs = tlvs; ops.sleep_quiesce = quiesce;
  const uint8_t self[6] = {2, 1, 1, 1, 1, 1}; sheng_awdl_state_init(&st, self);
  sheng_awdl_handle_radio_power(&st, &ops, 1);
  OK(sync(ops, 1) == 0 && on == 1);
  OK(services(ops, false, rec, sizeof rec) == 0 && st.active_service_count == 1);
  const uint16_t len = st.service_tlvs_len;
  OK(sync(ops, 0) == 0 && on == 0 && st.service_tlvs_len == len);     // off by request: kept, and they do not switch it on again
  sheng_awdl_handle_radio_power(&st, &ops, 0); OK(on == 0 && st.service_tlvs_len == len);
  sheng_awdl_handle_radio_power(&st, &ops, 1); OK(on == 0 && st.service_tlvs_len == len);
  OK(sync(ops, 1) == 0 && on == 1 && st.active_service_count == 1);   // back on: still there
  sheng_awdl_handle_sleep(&st, &ops); OK(on == 0);
  sheng_awdl_handle_wake(&st, &ops); OK(on == 1 && st.service_tlvs_len == len);  // a sleep without a word from wifip2pd
  OK(services(ops, true, rec, sizeof rec) == 0 && st.active_service_count == 0);
  OK(services(ops, false, rec, sizeof rec) == 0 && st.active_service_count == 1);
  OK(services(ops, true, rec, 0) == 0 && st.service_tlvs_len == 0);   // wifip2pd starts anew: all gone
  searching(ops);
}
static void searching(const sheng_awdl_ops &ops) {   // a window with the list of people is open here
  const uint8_t ask[] = {1, 16, 0, 11, 0, 8, '_', 'a', 'i', 'r', 'd', 'r', 'o', 'p', 0xc0, 0x0c, 12, 0, 0}, own[] = {2, 16, 0, 11, 0, 8, '_', 'a', 'i', 'r', 'd', 'r', 'o', 'p', 0xc0, 0x0c, 12, 0, 0};
  OK(!sheng_awdl_searching(&st));
  OK(services(ops, false, own, sizeof own) == 0 && !sheng_awdl_searching(&st));   // being offered is not looking
  OK(services(ops, false, ask, sizeof ask) == 0 && sheng_awdl_searching(&st));
  OK(services(ops, true, ask, sizeof ask) == 0 && !sheng_awdl_searching(&st));
  OK(services(ops, true, own, 0) == 0 && st.service_tlvs_len == 0);
  sheng_awdl_contact c; memset(&c, 0, sizeof c); c.open = 1; c.last_ms = 1000;
  nw_wifi_awdl_status s; memset(&s, 0, sizeof s); s.enabled = 1; s.searching = 1;
  OK(sheng_awdl_contact_over(&c, &s, 50000) == 0); s.searching = 0;
  OK(sheng_awdl_contact_over(&c, &s, 79999) == 0 && sheng_awdl_contact_over(&c, &s, 80000) == 1);
}
static void contact() {   // nobody sends us anything any more: AirDrop starts afresh, once
  sheng_awdl_contact c; memset(&c, 0, sizeof c);
  nw_wifi_awdl_status s; memset(&s, 0, sizeof s); s.enabled = 1;
  uint8_t f[80] = {}; const uint8_t me[6] = {2, 1, 1, 1, 1, 1}, mac[6] = {0x6a, 1, 2, 3, 4, 5};
  memcpy(f, me, 6); memcpy(f + 6, mac, 6); f[12] = 0x86; f[13] = 0xdd; f[20] = 58;
  const auto called = [&](uint8_t kind, uint64_t t) { f[20] = kind; return sheng_awdl_contact_called(&c, f, sizeof f, t); };   // 6: TCP, 17: UDP
  const auto over = [&](uint64_t t) { return sheng_awdl_contact_over(&c, &s, t); };
  OK(over(100000) == 0);
  OK(called(58, 1000) == 0 && !c.open);                                        // neighbour discovery is no call
  f[0] |= 1; OK(called(6, 1000) == 0 && !c.open); f[0] = me[0];                // nor is what goes to everybody
  OK(called(6, 1000) == 1 && called(17, 1500) == 0);
  // its beacons are still heard, for minutes: they say nothing about its window (2026-12-29 23:32, no renewal for 4 minutes)
  s.peer_count = 1; memcpy(s.peers[0].mac, mac, 6); s.peers[0].age_ms = 1;
  OK(over(31499) == 0 && over(31500) == 1);
  OK(over(31500) == 0 && over(500000) == 0);                                   // once
  // a window that stays open: something every 20 s, one of them 9 s late
  uint64_t t = 1000000; OK(called(6, t) == 1); (void)called(17, t + 1500);
  for (int i = 0; i < 40; i++) { for (int k = 1; k < 10; k++) OK(over(t + 1500 + (uint64_t)k * 2000) == 0); t += 20000; (void)called(17, t); }
  OK(over(t + 28999) == 0); (void)called(17, t + 29000); t += 29000;
  // a question on the screen here, answered after three minutes, and a transfer behind it
  for (int i = 0; i < 90; i++) { t += 2000; (void)called(17, t); OK(over(t + 1) == 0); }
  s.fast_link = 1; t += 300000; OK(over(t) == 0);                              // the fast link is up
  s.fast_link = 0; OK(over(t + 29999) == 0 && over(t + 30000) == 1);           // and the silence counts from its end
  // it comes back shortly before the time is up
  t = 3000000; (void)called(6, t); (void)called(17, t); OK(over(t + 29999) == 0); (void)called(6, t + 29999); OK(over(t + 30001) == 0 && over(t + 59999) == 1);
  // somebody chooses a recipient here
  t = 4000000; (void)called(17, t); s.searching = 1; OK(over(t + 200000) == 0); s.searching = 0; OK(over(t + 229999) == 0 && over(t + 230000) == 1);
  // stuck: the next window opens 24 s after the last, its only sign is silence. It is over 30 s after the last frame, the Mac calls the new services and is
  // a contact like any other: the next renewal comes as soon as that is over, too
  t = 5000000; (void)called(6, t); (void)called(17, t); OK(over(t + 30000) == 1);
  OK(called(6, t + 38000) == 1); (void)called(17, t + 39000); OK(over(t + 68999) == 0 && over(t + 69000) == 1);
  // echoes: the renewal itself makes it call, it greets and is silent. Rarer and rarer, instead of every 30 s for ever
  t = 6000000; (void)called(6, t); t += 30000; OK(over(t) == 1);
  for (uint64_t want = 60000, i = 0; i < 10; i++) {
    (void)called(6, t += 8000); OK(over(t + want - 1) == 0 && over(t + want) == 1); t += want; if (i < 6) want *= 2;
  }
  // and a real contact ends that
  (void)called(6, t += 8000); (void)called(17, t); OK(over(t += 30000) == 1); (void)called(6, t += 8000); OK(over(t + 59999) == 0 && over(t + 60000) == 1);
  // a call long after the renewal is no echo, greeting only or not
  t += 60000 + 900000; (void)called(6, t); OK(over(t + 30000) == 1);
  // no status, AirDrop switched off here: the time counts all the same
  t += 900000; (void)called(6, t); OK(sheng_awdl_contact_over(&c, nullptr, t + 29999) == 0 && sheng_awdl_contact_over(&c, nullptr, t + 30000) == 1);
  t += 900000; (void)called(6, t); s.enabled = 0; s.fast_link = 1; OK(over(t + 30000) == 1);
}
// what may be announced on air: AirDrop's own services, the QUIC one of macOS 27 too, and nothing else
static void allowed() {
  static const uint8_t quic[] = "\7_asquic\4_udp\5local", tcp[] = "\10_airdrop\4_tcp\5local", ssh[] = "\4_ssh\4_tcp\5local";
  OK(sheng_awdl_svc_allowed(quic, sizeof(quic)));
  OK(sheng_awdl_svc_allowed(tcp, sizeof(tcp)));
  OK(!sheng_awdl_svc_allowed(ssh, sizeof(ssh)));
}
int main() { allowed();
  kept();
  contact();
  const uint8_t mac[6] = {0x6a, 1, 2, 3, 4, 5}, other[6] = {0x6a, 9, 9, 9, 9, 9}, group[6] = {0x33, 0x33, 0, 0, 0, 1};
  nw_wifi_awdl_status s; memset(&s, 0, sizeof s); s.enabled = 1; sheng_awdl_nodes_init(&n);
  OK(sheng_awdl_nodes_called(&n, mac) == 1 && kinds() == 1);          // calls before its action frames were heard: announced at once
  OK(sheng_awdl_nodes_called(&n, mac) == 0 && kinds() == 0);          // once
  sheng_awdl_nodes_update(&n, &s); OK(kinds() == 0);                  // not listed yet: stays
  s.peer_count = 1; memcpy(s.peers[0].mac, mac, 6); sheng_awdl_nodes_update(&n, &s); OK(kinds() == 0);
  sheng_awdl_nodes_ppp_done(&n, mac); OK(kinds() == 0);               // wifip2pd posts it later: nothing twice
  s.peer_count = 0; sheng_awdl_nodes_update(&n, &s); OK(kinds() == 2); // lost
  OK(sheng_awdl_nodes_called(&n, mac) == 1 && kinds() == 1);          // calls again: back, and not withdrawn by the next look at an empty list
  sheng_awdl_nodes_update(&n, &s); OK(kinds() == 0);
  OK(sheng_awdl_nodes_called(&n, group) == 0 && kinds() == 0);
  for (int i = 0; i < 40; i++) { uint8_t m[6]; memcpy(m, other, 6); m[5] = (uint8_t)i; OK(sheng_awdl_nodes_called(&n, m) == 1); (void)kinds(); }
  int used = 0; for (auto &e : n.node) used += e.in_use; OK(used == 16);
  s.enabled = 0; sheng_awdl_nodes_update(&n, &s); used = 0; for (auto &e : n.node) used += e.in_use; OK(used == 0);
  printf(bad ? "awdl nodes: %d bad\n" : "awdl nodes: all good\n", bad); return bad != 0;
}
