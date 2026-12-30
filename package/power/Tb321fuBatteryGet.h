// SPDX-License-Identifier: BSD-2-Clause-Patent
// Field numbers match the battery_prop_map, usb_prop_map and enums in the TB321FU 1.5.10.184 qti_battery_charger kernel module.
// Everything is a question but one: Lenovo's group (0x60 asks, 0x61 sets), number 0x1c, "charging_enable" there: 0 pauses charging, 1 resumes it.
// The charger's firmware keeps it in its memory only and looks at it every two seconds; the tablet goes on running from the charger.
// tb321fu_battery_may_send is the gate: no other setting (current, voltage, input, persistent thresholds) can pass it.
#ifndef TB321FU_BATTERY_GET_H
#define TB321FU_BATTERY_GET_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

enum Tb321fuField {
    TbStatus, TbPresent, TbCapacity, TbVoltage, TbOnline, TbTemperature, TbCurrent,
    TbCycleCount, TbDesignCap, TbFullCap, TbChargeCounter, TbUsbVoltage, TbUsbCurrent, TbFields,
    TbChargeState, TbChargeSwitch   // not readings: what the firmware does about charging, and the switch
};
enum { TbBatteryOwner=32778u, TbBatteryGet=0x30u, TbUsbGet=0x32u, TbLenovoGet=0x60u, TbLenovoSet=0x61u, TbChargeEnable=0x1cu, TbMessage=24u };
typedef struct {
    int32_t values[TbFields];
    uint32_t valid;
} Tb321fuBatteryReading;

static inline unsigned tb321fu_battery_property(unsigned index) {
    const uint8_t fields[TbFields]={0,2,4,7,0,12,9,15,16,17,14,1,3};   // the last two and TbOnline are the port's
    if (index==TbChargeState || index==TbChargeSwitch) return TbChargeEnable;
    return index<TbFields ? fields[index] : 0xffu;
}
static inline uint32_t tb321fu_battery_kind(unsigned index) {
    if (index==TbChargeState) return TbLenovoGet;
    if (index==TbChargeSwitch) return TbLenovoSet;
    return index==TbOnline || index==TbUsbVoltage || index==TbUsbCurrent ? TbUsbGet : TbBatteryGet;
}
static inline uint32_t tb321fu_battery_word(const uint8_t *p) {
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
// Whether the charger's firmware may get this message at all; asked right before every one is sent.
static inline bool tb321fu_battery_may_send(const uint8_t *frame,unsigned size) {
    if (!frame || size!=TbMessage || tb321fu_battery_word(frame)!=TbBatteryOwner || tb321fu_battery_word(frame+4)!=1u ||
        tb321fu_battery_word(frame+12)!=0u) return false;
    const uint32_t kind=tb321fu_battery_word(frame+8),property=tb321fu_battery_word(frame+16),value=tb321fu_battery_word(frame+20);
    if (kind==TbLenovoSet) return property==TbChargeEnable && value<=1u;
    if (kind==TbLenovoGet) return property==TbChargeEnable && value==0u;
    return (kind==TbBatteryGet || kind==TbUsbGet) && value==0u;
}
// value: for the switch only.
static inline unsigned tb321fu_battery_ask(uint8_t *out,unsigned index,uint32_t value) {
    if (!out || (index>=TbFields && index!=TbChargeState && index!=TbChargeSwitch)) return 0;
    const uint32_t words[]={TbBatteryOwner,1u,tb321fu_battery_kind(index),
                            0u,tb321fu_battery_property(index),value};
    for (unsigned i=0;i<TbMessage;++i) out[i]=(uint8_t)(words[i/4]>>((i%4)*8));
    return tb321fu_battery_may_send(out,TbMessage) ? TbMessage : 0;
}
static inline unsigned tb321fu_battery_get(uint8_t *out,unsigned index) {
    return index<TbFields ? tb321fu_battery_ask(out,index,0) : 0;
}
// 0 = unrelated, malformed or late response, -1 = refused by the firmware.
static inline int tb321fu_battery_answer(int32_t *value,unsigned index,const uint8_t *data,unsigned n) {
    if (!value || index==TbFields || index>TbChargeSwitch || !data || n!=TbMessage ||
        tb321fu_battery_word(data)!=TbBatteryOwner || tb321fu_battery_word(data+4)!=1 ||
        tb321fu_battery_word(data+8)!=tb321fu_battery_kind(index) ||
        tb321fu_battery_word(data+12)!=tb321fu_battery_property(index)) return 0;
    if (tb321fu_battery_word(data+20)) return -1;
    *value=(int32_t)tb321fu_battery_word(data+16);
    return 1;
}
static inline int tb321fu_battery_receive(Tb321fuBatteryReading *r,unsigned index,const uint8_t *data,unsigned n) {
    int32_t value=0;
    if (!r || index>=TbFields) return 0;
    const int result=tb321fu_battery_answer(&value,index,data,n);
    if (result==1) {r->values[index]=value;r->valid|=1u<<index;}
    return result;
}
static inline int tb321fu_battery_percent(const Tb321fuBatteryReading *r) {
    const unsigned required=(1u<<TbStatus)|(1u<<TbPresent)|(1u<<TbCapacity)|(1u<<TbVoltage)|(1u<<TbOnline);
    if (!r || (r->valid&required)!=required || r->values[TbPresent]!=1 ||
        r->values[TbCapacity]<0 || r->values[TbCapacity]>10000 ||
        r->values[TbVoltage]<2000000 || r->values[TbVoltage]>10000000 ||
        r->values[TbStatus]<1 || r->values[TbStatus]>4 ||
        r->values[TbOnline]<0 || r->values[TbOnline]>1 ||
        (r->values[TbStatus]==1 && !r->values[TbOnline])) return -1;
    return (r->values[TbCapacity]+50)/100;
}
#endif
