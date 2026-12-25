// SPDX-License-Identifier: BSD-2-Clause-Patent
// The light sensor as macOS sees it (a HID sensor for Apple's AppleHIDALSService, whose values corebrightnessd takes), and what is told of
// the light. The descriptor and the ten bytes of settings are package/Tb321fuAlsHid.inc of github.com/Nothing1024/y700-gen3-macos (the
// same tablet); LightFilter follows Calm and Teller in BaldurLightLogic.h of y700-gen5-macos. Both BSD-2-Clause-Patent.
#ifndef TB321FU_LIGHT_H
#define TB321FU_LIGHT_H
#include <stdint.h>

static const uint8_t kLightDescriptor[] = {
    0x05, 0x20, 0x09, 0x41, 0xa1, 0x01, 0x85, 0x01,                                       // Sensor page, Ambient Light, report 1
    0x0a, 0x01, 0x02, 0x15, 0x00, 0x25, 0x06, 0x75, 0x08, 0x95, 0x01, 0xb1, 0x02,         // state
    0x0a, 0x0e, 0x03, 0x15, 0x00, 0x27, 0x80, 0x96, 0x98, 0x00, 0x75, 0x20, 0x95, 0x01, 0xb1, 0x02,   // report interval
    0x0a, 0x19, 0x03, 0x15, 0x00, 0x25, 0x06, 0x75, 0x08, 0x95, 0x01, 0xb1, 0x02,         // power state
    0x0a, 0x16, 0x03, 0x15, 0x00, 0x25, 0x06, 0x75, 0x08, 0x95, 0x01, 0xb1, 0x02,         // reporting state
    0x0a, 0x30, 0x08, 0x15, 0x00, 0x25, 0x01, 0x75, 0x08, 0x95, 0x01, 0xb1, 0x02,         // connection: built in
    0x06, 0x15, 0xff, 0x0a, 0x01, 0x01, 0x15, 0x00, 0x25, 0x01, 0x75, 0x08, 0x95, 0x01, 0xb1, 0x02,   // Apple's page: at the display
    0x05, 0x20, 0x0a, 0xd1, 0x04, 0x15, 0x00, 0x27, 0x00, 0xe1, 0xf5, 0x05,               // illuminance, 0..100000000 millilux
    0x35, 0x00, 0x47, 0xa0, 0x86, 0x01, 0x00, 0x55, 0x00, 0x75, 0x20, 0x95, 0x01, 0x81, 0x02,         // is 0..100000 lux
    0xc0,
};
#define TB_LIGHT_MOST_MLUX 100000000u
#define TB_LIGHT_LEAST_MLUX 3000u      // macOS is never told of less: its curve then stays above the darkest picture

// Every change macOS hears of makes it fade the brightness in many small steps, so a hand's shadow or a flickering lamp is not told: the
// light must have moved by a good part, and stayed there. The value in force is repeated, because macOS's own filter runs on samples.
struct LightFilter {
    static constexpr uint32_t kBrighterMs = 1500, kDarkerMs = 3000, kRepeatMs = 2000, kRoomMlux = 3000;
    uint32_t mlux = 0;
    uint64_t since = 0, told = 0;
    bool any = false, brighter = false, fresh = false;

    void forget() {any = false;}
    // True when `mlux` is to be told now. percent: how far the light may move unnoticed.
    bool step(int32_t measured, uint64_t ms, uint32_t percent)
    {
        uint32_t now = measured < int32_t(TB_LIGHT_LEAST_MLUX) ? TB_LIGHT_LEAST_MLUX : uint32_t(measured);
        now = now > TB_LIGHT_MOST_MLUX ? TB_LIGHT_MOST_MLUX : now;
        if (!any) {
            any = fresh = true;
            since = 0;
            mlux = now;
        } else {
            const uint64_t room = uint64_t(mlux) * percent / 100 + (percent ? kRoomMlux : 0);
            const bool up = now > mlux;
            if ((up ? now - mlux : mlux - now) <= room) {
                since = 0;
            } else if (!since || up != brighter) {
                since = ms ? ms : 1;
                brighter = up;
            }
            if (since && ms - since >= (!percent ? 0 : up ? kBrighterMs : kDarkerMs)) {
                mlux = now;
                since = 0;
                fresh = true;
            }
        }
        if (!fresh && ms - told < kRepeatMs) {
            return false;
        }
        fresh = false;
        told = ms;
        return true;
    }
};
#endif
