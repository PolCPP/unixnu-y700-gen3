/* Worker-only native control adapter. cfg80211 owns connection state. */
#ifndef NW_CFG80211_CONTROL_H
#define NW_CFG80211_CONTROL_H
#include "nw_control.h"
struct net_device;
struct wiphy;
struct nw_cfg80211_observer {
  void (*ready)(struct net_device *dev);
  void (*event)(unsigned operation, int status, const struct nw_control_view *view);
  void (*channels)(struct wiphy *wiphy);
  void (*attempt)(unsigned gen, unsigned mhz, unsigned stage, int result, unsigned match, unsigned skip);
  void (*before_radio_stop)(void);
  void (*before_begin_attempt)(void);
  void (*before_sta_scan)(void);
};
void nw_cfg80211_observe(const struct nw_cfg80211_observer *observer);
void nw_cfg80211_set_reg_hooks(int (*sync_fn)(struct wiphy *wiphy), void (*reset_fn)(void));
struct net_device *nw_cfg80211_primary(void);
/* Starting an attempt closes the old interface before changing its generation. */
int nw_cfg80211_begin_attempt(void);
int nw_cfg80211_set_power(int enabled);
/* TB321FU. True while the chip has crashed and does not run again yet (the hook says 1; for 15 s at the most, then an attempt is made all the same) or mac80211 has not set it up
 * again yet (2; without a limit: that happens on this worker as soon as it comes to it, and an interface opened before is started twice, which ath12k never gets over). Nothing waits for it with a lock held:
 * the restart runs on this worker too and needs the same locks. Whoever wants to open the radio comes back later, see nw_mainline_run(). */
void nw_cfg80211_set_chip_hook(int (*chip_down)(struct wiphy *wiphy));
bool nw_cfg80211_chip_busy(void);
/* A disconnect meanwhile: closes only. */
int nw_cfg80211_close_attempt(void);
/* A supplicant is there and the switch says on, but the interface is closed. */
bool nw_cfg80211_left_closed(void);
/* TB321FU: false while no supplicant holds the interface open. The firmware interface is stopped then, whatever the power switch says. */
bool nw_cfg80211_radio_open(void);
int nw_cfg80211_event_begin(struct nw_control_builder *builder, void *bytes, size_t size, unsigned operation, int status);
int nw_cfg80211_event_send(struct nw_control_builder *builder);
#endif
