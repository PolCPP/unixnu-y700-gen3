// SPDX-License-Identifier: BSD-2-Clause-Patent
// The Bluetooth controller's serial port: set up, started, stopped, and its two outgoing lines held by the pins while the system sleeps.
// Io: uart(at), uart(at, value), gcc(at), pins(at), pins(at, value), us(n). Nothing here touches the controller's own power. Tried by the delivery's test/port.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "qbt_geni_regs.h"

namespace bt_rest {
constexpr uint32_t kRxEvents = (1u << 26) | (1u << 27), kTxDone = 1, kTxFaults = G_CMD_ERRORS | (3u << 28), kRxFaults = G_CMD_ERRORS | (3u << 24);
constexpr uint32_t kRts = 25 * 0x1000, kTx = 26 * 0x1000;                // the pins' control words; + 4: bit 1 what they put out
constexpr uint32_t kHigh = 2, kHeldTx = 1u << 9 | 3, kHeldRts = 1u << 9;  // a plain output of 2 mA, TX pulled up as ever
constexpr uint32_t kPortTx = 7, kPortRts = 5;                            // the port's own, as the tablet's Android has them

// Everything but the speed. The receiver does not run yet.
template <typename Io> void program(Io &io, uint32_t rxDepth) {
    io.uart(G_IRQ_EN, 0);
    io.uart(G_GSI_EVENT, 0);
    io.uart(G_DMA_MODE, 0);
    io.uart(G_CGC, io.uart(G_CGC) | 0x7f);
    io.uart(G_OUTPUT, 0x7f);
    io.uart(G_FORCE_DEFAULT, 1);
    io.uart(0x240, 0x431c);
    io.uart(G_LOOPBACK, 0);
    io.uart(G_TX_CFG, 0);
    io.uart(G_RX_CFG, 0);
    io.uart(G_TX_WORD, 8);
    io.uart(G_RX_WORD, 8);
    io.uart(G_TX_STOP, 0);
    io.uart(G_TX_PARITY, 0);
    io.uart(G_RX_PARITY, 0);
    io.uart(G_RX_STALE, 160);
    io.uart(G_TX_PACK0, 0xe | (0x10eu << 10));
    io.uart(G_TX_PACK1, 0x20e | (0x30fu << 10));
    io.uart(G_RX_PACK0, 0xe | (0x10eu << 10));
    io.uart(G_RX_PACK1, 0x20e | (0x30fu << 10));
    io.uart(G_BYTE_GRAN, 0);
    io.uart(G_RX_WM, 1);
    io.uart(G_RX_RFR_WM, rxDepth - 2);
}
template <typename Io> void start(Io &io) {
    io.uart(G_M_CLEAR, UINT32_MAX);
    io.uart(G_S_CLEAR, UINT32_MAX);
    io.uart(G_M_IRQ_EN, (1u << 31) | kTxDone | kTxFaults);
    io.uart(G_S_IRQ_EN, kRxEvents | kRxFaults);
    io.uart(G_S_CMD, (1u << 27) | (1u << 7));
}
// False: one of the two sides did not end, even when forced.
template <typename Io> bool stop(Io &io) {
    io.uart(G_IRQ_EN, 0);
    io.uart(G_M_IRQ_EN, 0);
    io.uart(G_S_IRQ_EN, 0);
    for (uint32_t how = G_CANCEL; how >= G_ABORT; how >>= 1) {     // asked, then forced
        if (io.uart(G_STATUS) & G_S_ACTIVE) io.uart(G_S_CTRL, how);
        if (io.uart(G_STATUS) & G_M_ACTIVE) io.uart(G_M_CTRL, how);
        for (unsigned i = 0; i < 1000 && (io.uart(G_STATUS) & (G_M_ACTIVE | G_S_ACTIVE)); ++i) io.us(1);
    }
    return !(io.uart(G_STATUS) & (G_M_ACTIVE | G_S_ACTIVE));
}
template <typename Io> void hush(Io &io) { io.uart(G_MANUAL_RFR, G_RFR_OFF); }
template <typename Io> void clocksOff(Io &io) { io.uart(G_M_CLK, io.uart(G_M_CLK) & ~1u); io.uart(G_S_CLK, io.uart(G_S_CLK) & ~1u); }
// TX stays at rest (high) and RTS says "wait" (high), whatever becomes of the port. The level first, then the change of hands: no edge.
template <typename Io> void hold(Io &io) {
    io.pins(kTx + 4, kHigh);
    io.pins(kRts + 4, kHigh);
    io.pins(kTx, kHeldTx);
    io.pins(kRts, kHeldRts);
}
template <typename Io> void release(Io &io) {
    io.pins(kTx, kPortTx);
    io.pins(kRts, kPortRts);
}

// The registers a sleep could have taken, before and after it.
struct Look {
    static constexpr uint32_t kUart[] = {G_OUTPUT, G_CGC, G_STATUS, G_M_CLK, G_S_CLK, G_FW_REV, G_CLK_SEL, G_TX_CFG, G_RX_CFG, G_RX_STALE, G_MANUAL_RFR, G_M_IRQ, G_M_IRQ_EN, G_S_IRQ,
                                         G_S_IRQ_EN, G_TX_FIFO_STATUS, 0x804, G_RX_WM, G_RX_RFR_WM, 0x908, G_IRQ_EN};
    static constexpr uint32_t kGcc[] = {0x1e754, 0x1e760, 0x1e764, 0x1e768, 0x1e76c, 0x1e770, 0x1e774, 0x2328c, 0x23290, 0x23294, 0x232a4, 0x52010};
    static constexpr uint32_t kPins[] = {17 * 0x1000, 24 * 0x1000, 24 * 0x1000 + 4, kRts, kRts + 4, kTx, kTx + 4, 27 * 0x1000, 27 * 0x1000 + 4};
    static constexpr unsigned kU = sizeof(kUart) / 4, kG = sizeof(kGcc) / 4, kP = sizeof(kPins) / 4, kAll = kU + kG + kP;
    uint32_t word[kAll];
    template <typename Io> void take(Io &io) {
        for (unsigned i = 0; i < kU; ++i) word[i] = io.uart(kUart[i]);
        for (unsigned i = 0; i < kG; ++i) word[kU + i] = io.gcc(kGcc[i]);
        for (unsigned i = 0; i < kP; ++i) word[kU + kG + i] = io.pins(kPins[i]);
    }
    const char *changes(const Look &was, char *text, size_t room) const {
        int at = snprintf(text, room, "%s", "");
        for (unsigned i = 0; i < kAll && at >= 0 && size_t(at) + 32 < room; ++i)
            if (word[i] != was.word[i])
                at += snprintf(text + at, room - size_t(at), " %s%x %x>%x", i < kU ? "port " : i < kU + kG ? "clock " : "pin ",
                               i < kU ? kUart[i] : i < kU + kG ? kGcc[i - kU] : kPins[i - kU - kG], was.word[i], word[i]);
        if (!at) snprintf(text, room, " nothing");
        return text;
    }
};
}   // namespace bt_rest
