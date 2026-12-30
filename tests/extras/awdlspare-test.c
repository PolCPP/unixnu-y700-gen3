// SPDX-License-Identifier: BSD-2-Clause-Patent
// AirDrop's action frames with one or two zero bytes behind the last piece, as a Mac sends them on 5 GHz: taken, and cut off for everybody behind.
// Anything else that does not add up is still thrown away. All frames are made up. From the root of the repository:
//   clang -std=gnu11 -Wall -Wextra -Idrivers/Ath12kWifi/include -o /tmp/t drivers/Ath12kWifi/src/nw_p2p_awdl.c tests/extras/awdlspare-test.c && /tmp/t
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nw_p2p_awdl.h"
static struct nw_awdl_rx_ring ring;
static int bad, checks;
#define CHECK(x) do { ++checks; if (!(x)) { ++bad; printf("line %d: %s\n", __LINE__, #x); } } while (0)

static const uint8_t kPieces[] = {0x04, 3, 0, 1, 2, 3, 0x05, 2, 0, 9, 8};       // two whole pieces: type, length (two bytes), content
static size_t make(uint8_t *frame, size_t room, const uint8_t *pieces, size_t n)
{
    static uint16_t number;
    size_t len = 0;
    ++number;
    const struct nw_awdl_action_tx_params p = {.da = {255, 255, 255, 255, 255, 255}, .sa = {2, 0, 0, 0, 0, 7}, .seq_num = number, .subtype = NW_AWDL_SUBTYPE_MIF,
                                               .phy_tx_time_us = 1000u + number, .target_tx_time_us = 900u + number, .tlv_payload = pieces, .tlv_len = n};
    if (nw_awdl_build_action_frame(&p, frame, room, &len)) abort();
    return len;
}
// The frame with these bytes behind it: what becomes of it, and how long is it for the one who takes it?
static enum nw_mgmt_rx_class feed(const uint8_t *pieces, size_t n, const uint8_t *behind, size_t more, size_t *was, size_t *is)
{
    uint8_t frame[NW_AWDL_MAX_FRAME_LEN], out[NW_AWDL_MAX_FRAME_LEN];
    struct nw_awdl_rx_meta meta;
    *was = make(frame, sizeof frame, pieces, n);
    memcpy(frame + *was, behind, more);
    const enum nw_mgmt_rx_class c = nw_awdl_rx_ring_ingest(&ring, frame, *was + more, 5220, -60, 1);
    *is = 0;
    if (nw_awdl_rx_ring_pop(&ring, &meta, out, sizeof out, is)) *is = 0;
    else CHECK(!memcmp(out, frame, *is) && meta.spare == *was + more - *is && meta.tlv_len == n);
    return c;
}

int main(void)
{
    static const uint8_t zeros[2] = {0}, other[2] = {0, 1};
    size_t was, is;
    nw_awdl_rx_ring_init(&ring, NULL, NULL);
    nw_awdl_rx_ring_set_enabled(&ring, true);
    CHECK(feed(kPieces, sizeof kPieces, zeros, 0, &was, &is) == NW_MGMT_RX_AWDL_MIF && is == was && ring.stats.rx_spare == 0);
    for (size_t more = 1; more <= 2; ++more) CHECK(feed(kPieces, sizeof kPieces, zeros, more, &was, &is) == NW_MGMT_RX_AWDL_MIF && is == was && ring.stats.rx_spare == more);
    CHECK(ring.stats.rx_malformed == 0);
    CHECK(feed(kPieces, sizeof kPieces, other, 2, &was, &is) == NW_MGMT_RX_MALFORMED && !is);                  // not zero
    CHECK(feed(kPieces, 0, zeros, 2, &was, &is) == NW_MGMT_RX_MALFORMED && !is);                               // no whole piece before them
    uint8_t broken[sizeof kPieces];
    memcpy(broken, kPieces, sizeof broken);
    broken[7] = 40;                                                                                            // a piece that says more than there is
    {
        uint8_t frame[NW_AWDL_MAX_FRAME_LEN];
        const size_t len = make(frame, sizeof frame, kPieces, sizeof kPieces);
        memcpy(frame + len - sizeof broken, broken, sizeof broken);
        CHECK(nw_awdl_rx_ring_ingest(&ring, frame, len, 5220, -60, 1) == NW_MGMT_RX_MALFORMED);
        const struct nw_awdl_rx_bad *b = &ring.bad[(ring.stats.rx_malformed - 1) % NW_AWDL_RX_BAD_SLOTS];
        CHECK(b->why == 4 && b->type == 0x05 && b->says == 40 && b->left == 5 && b->freq_mhz == 5220);         // and the note says where
    }
    CHECK(ring.stats.rx_malformed == 3);
    nw_awdl_spare_ok = 0;                                                                                      // `set airdrop 67`: as before
    CHECK(feed(kPieces, sizeof kPieces, zeros, 2, &was, &is) == NW_MGMT_RX_MALFORMED && !is);
    CHECK(feed(kPieces, sizeof kPieces, zeros, 0, &was, &is) == NW_MGMT_RX_AWDL_MIF && is == was);
    printf("awdl spare bytes: %s, %d checks\n", bad ? "FAILED" : "all good", checks);
    return bad != 0;
}
