// Copyright (c) 2026, UniXNU contributors. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
// The channel calls of Tb321fuFastRpc.cpp and Tb321fuSensors.cpp (github.com/Nothing1024/y700-gen3-macos) on this build's link to the audio DSP.
#ifndef SHENG_ADSP_H
#define SHENG_ADSP_H
#include "Tb710fuPowerLink.h"
#define SHENG_ADSP_MAX_MESSAGE 1200
typedef Tb710fuPowerLinkClient ShengAdspClient;
typedef Tb710fuPowerLink ShengAdspChannel;
static inline ShengAdspChannel *sheng_adsp_channel(const char *name, uint32_t size, uint32_t count, int, const ShengAdspClient *client,
                                                   void *context)
{
    return tb710fu_power_link_acquire(name, size, count, client, context);
}
static inline int sheng_adsp_send(ShengAdspChannel *channel, const void *data, uint32_t length)
{
    return tb710fu_power_link_send(channel, data, length);
}
#endif
