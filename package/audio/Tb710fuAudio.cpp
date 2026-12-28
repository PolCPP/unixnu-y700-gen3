// SPDX-License-Identifier: BSD-2-Clause-Patent
// TB710FU audio: the four Awinic AW88461 speakers and the DSP's playback and capture graphs, on
// macOS 27.3 / SM8650Q-AB. This file owns bring-up (I2C, amplifiers, the APM graphs, the shared
// buffer) and the run loop; Tb710fuAudioService.cpp owns the IOService + IOUserClient pair.
//
// Staged bring-up, selected by the boot argument audio=N (default 0, nothing is touched):
//   audio=1  GENI I2C on i2c_hub_4 comes up and the four parts at 0x34..0x37 are identified by
//            read-only register reads. Nothing is written.
//   audio=2  the stock ACF profile (awinic/aw88461_tb710fu.bin) is replayed into each part and
//            the part's control word is confirmed. No tones, no graph.
//   audio=3  the ADSP's GPR/APM answers, and the speaker and (optionally) microphone graphs are
//            opened, configured, prepared and started.
//   audio=4  a physically contiguous region is mapped into the DSP's shared-memory endpoint and
//            the service accepts chunks from its user client: audio actually flows.
// Every stage stops at the first answer it does not understand and reports the step number, so a
// hardware run bisects without a rebuild. The I2C and amplifier stages are complete work; the
// graph stage speaks the same AudioReach protocol the sheng stack runs on SM8550, with the
// TB710FU TDM frame (4 slots of 32 bits, from the board DTS) as its only platform input.
//
// The stock profile keeps the amplifiers muted at startup. Release that mute after the DSP
// accepts playback data and the amplifier reports its clock and boost are ready.
//
// No IOAudioFamily: the service is an IOService plus an IOUserClient (Tb710fuAudioAbi.h), and the
// family is only looked up by name to report whether it is present. See docs/AUDIO_AW88461_ADSP.md.
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOService.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOTimerEventSource.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSMetaClass.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSymbol.h>
#include <libkern/libkern.h>
#include <kern/clock.h>
#include <mach/mach_time.h>
#include <mach/vm_param.h>
#include <pexpert/device_tree.h>
#include <pexpert/pexpert.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#include "Tb710fuAudioService.h"

// [0] stage reached, [1] requested stage, [2] amps present, [3] amps loaded, [4] amp writes,
// [5] amp write errors | readback bad << 16, [6] GPR packets sent, [7] answers, [8] timeouts,
// [9] graph step, [10] last status, [11] I2C transfers ok, [12] I2C failures, [13] write completions,
// [14] read completions, [15] last error | flags << 16
extern "C" {
volatile int32_t native_tb710fu_audio_stats[16];
volatile int32_t native_tb710fu_audio_pins[4];   // TLMM GPIO_CFG of the four reset lines, as read
char native_tb710fu_audio_text[TB710FU_AUDIO_TEXT_BYTES];
/* Slot order (see tb710fu_audio_report): 0 opens, 1 closes, 2 maps granted, 3 maps refused,
 * 4 GetStatus calls, 5 Start calls, 6 Stop calls, 7 CommitPlayback calls, 8 CommitPlayback
 * rejections, 9 SetVolume calls, 10 SetMute calls, 11 GetText calls, 12 unsupported selectors,
 * 13 shared->produced, 14 shared->consumed, 15 streamMask, 16 clientDied calls, 17 clients whose
 * start() attached to the device. */
volatile int32_t native_tb710fu_audio_client[20];
char native_tb710fu_audio_owner[32];
/* The plugin's counters, copied out of the shared header's reserved words by tickOnce so the
 * free-standing report can print them. Slot order matches the kTrace enum in the HAL:
 * 0 HasProperty, 1 GetPropertyDataSize, 2 GetPropertyData, 3 StartIO, 4 StopIO, 5 refused
 * queries, 6 the last refused selector, 7 dropped capture periods (kernel). */
volatile int32_t native_tb710fu_audio_hal[8];
static volatile uint32_t micReport[5];
vm_offset_t tb710fu_cdc_smmu_va(void) __attribute__((weak_import));
IOLock *tb710fu_apps_smmu_lock(void) __attribute__((weak_import));
}

IOLock *gTextLock = nullptr;

void tb710fu_audio_note(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    if (gTextLock) IOLockLock(gTextLock);
    vsnprintf(native_tb710fu_audio_text, sizeof native_tb710fu_audio_text, format, args);
    if (gTextLock) IOLockUnlock(gTextLock);
    va_end(args);
}

/* ------------------------------ programmable I2C ------------------------------ */

bool Tb710fuAudioGeniChannel::mapRegisters()
{
    IOMemoryDescriptor *descriptor =
        IOMemoryDescriptor::withPhysicalAddress((IOPhysicalAddress)kI2cBase, kI2cBytes, kIODirectionInOut);
    if (!descriptor) return false;
    map = descriptor->map(kIOMapAnywhere | kIOMapInhibitCache);
    descriptor->release();
    return map != nullptr;
}

uint32_t Tb710fuAudioGeniChannel::readRegister(void *context, uint32_t offset)
{
    Tb710fuAudioGeniChannel *self = static_cast<Tb710fuAudioGeniChannel *>(context);
    uint8_t *base = (uint8_t *)self->map->getVirtualAddress();
    // Aligned 32-bit access only: byte-granular loads on this MMIO have produced ESR 0x96000061.
    return *(volatile uint32_t *)(base + (offset & ~3u));
}

void Tb710fuAudioGeniChannel::writeRegister(void *context, uint32_t offset, uint32_t value)
{
    Tb710fuAudioGeniChannel *self = static_cast<Tb710fuAudioGeniChannel *>(context);
    uint8_t *base = (uint8_t *)self->map->getVirtualAddress();
    *(volatile uint32_t *)(base + (offset & ~3u)) = value;
}

int Tb710fuAudioGeniChannel::finishTransfer()
{
    // ~2 ms at 10 us per poll; the engine's own cancel/abort sequence is what ends a stuck command.
    for (uint32_t waited = 0; waited < kI2cTimeoutUs / 10; ++waited) {
        const int status = tb710fu_geni_poll(&geni);
        if (status == Tb710fuGeniDone) {
            ok++;
            native_tb710fu_audio_stats[11] = (int32_t)ok;
            return 0;
        }
        if (status == Tb710fuGeniFailed) {
            fail++;
            native_tb710fu_audio_stats[12] = (int32_t)fail;
            if (fail <= 6u) {
                printf("TB710FU audio: i2c fail #%u addr=0x%02x err=%u irq=0x%08x geni_st=0x%08x\n",
                       fail, geni.address, geni.error, geni.error_status, readRegister(this, 0x40u));
            }
            /* Linux i2c-qcom-geni.c: on NACK/bus error the GENI SE may keep M_GENI_CMD_ACTIVE
             * (0x40 bit 0) set until M_CMD_CANCEL/ABORT completes. Drain it so the next transfer
             * does not hit M_CMD_OVERRUN. */
            if (readRegister(this, 0x40u) & 1u) {
                writeRegister(this, TB710FU_GENI_TX_WATERMARK, 0u);
                writeRegister(this, TB710FU_GENI_M_CMD_CTRL, TB710FU_GENI_CMD_CTRL_CANCEL);
                for (uint32_t c = 0; c < 100u && (readRegister(this, 0x40u) & 1u); ++c) IODelay(20);
                if (readRegister(this, 0x40u) & 1u) {
                    writeRegister(this, TB710FU_GENI_M_CMD_CTRL, TB710FU_GENI_CMD_CTRL_ABORT);
                    for (uint32_t c = 0; c < 100u && (readRegister(this, 0x40u) & 1u); ++c) IODelay(20);
                }
            }
            writeRegister(this, TB710FU_GENI_M_IRQ_CLEAR, 0xffffffffu);
            return -1;
        }
        IODelay(10);
    }
    timeouts++;
    native_tb710fu_audio_stats[12] = (int32_t)fail;
    // Cancel, then abort, then give up with the engine idle so the next transfer can start.
    for (uint32_t i = 0; i < 64; ++i) {
        const int status = tb710fu_geni_timeout(&geni);
        if (status == Tb710fuGeniFailed) { fail++; return -1; }
        IODelay(10);
    }
    geni.phase = Tb710fuGeniIdle;
    fail++;
    return -1;
}

int Tb710fuAudioGeniChannel::write(uint8_t address, const uint8_t *bytes, uint32_t length)
{
    if (!map || tb710fu_geni_busy(&geni)) return -1;
    geni.address = address;
    if (tb710fu_geni_write(&geni, bytes, length)) return -1;
    return finishTransfer();
}

int Tb710fuAudioGeniChannel::read(uint8_t address, const uint8_t *command, uint32_t commandLength, uint8_t *to,
                                  uint32_t readLength)
{
    if (!map || !to || tb710fu_geni_busy(&geni)) return -1;
    geni.address = address;
    if (tb710fu_geni_read(&geni, command, commandLength, readLength)) return -1;
    if (finishTransfer()) return -1;
    if (geni.rx_filled < readLength || geni.data_bytes < readLength) return -1;
    for (uint32_t i = 0; i < readLength; ++i) to[i] = geni.rx[i];
    return 0;
}

// Awinic AW88461 I2C wire convention (hardware-verified on 0x34/0x35 returning chip ID 0x2308):
// 8-bit register address (1 byte) followed by 16-bit big-endian register value (2 bytes).
static int ampWrite(void *context, uint16_t address, uint16_t value)
{
    Tb710fuAudioGeniChannel *channel = static_cast<Tb710fuAudioGeniChannel *>(context);
    const uint8_t bytes[3] = {(uint8_t)(address & 0xffu), (uint8_t)(value >> 8), (uint8_t)(value & 0xffu)};
    return channel->write(channel->geni.address, bytes, 3);
}

static int ampRead(void *context, uint16_t address, uint16_t *value)
{
    Tb710fuAudioGeniChannel *channel = static_cast<Tb710fuAudioGeniChannel *>(context);
    const uint8_t command[1] = {(uint8_t)(address & 0xffu)};
    uint8_t bytes[2] = {0, 0};
    if (channel->read(channel->geni.address, command, 1, bytes, 2)) return -1;
    *value = (uint16_t)((uint16_t)bytes[0] << 8 | bytes[1]);
    return 0;
}

/* ------------------------------ link callbacks ------------------------------- */

void Tb710fuAudioDevice::linkState(void *context, int up)
{
    Tb710fuAudioDevice *self = static_cast<Tb710fuAudioDevice *>(context);
    if (!up && __atomic_load_n(&self->linkUp, __ATOMIC_RELAXED))
        __atomic_add_fetch(&self->linkEpoch, 1u, __ATOMIC_RELEASE);
    __atomic_store_n(&self->linkUp, up ? 1u : 0u, __ATOMIC_RELEASE);
}

void Tb710fuAudioDevice::linkReceive(void *context, const uint8_t *data, uint32_t length)
{
    Tb710fuAudioDevice *self = static_cast<Tb710fuAudioDevice *>(context);
    if (!data || !length || length > kMessage) return;
    IOSimpleLockLock(self->ringLock);
    if (self->ringCount < kRing) {
        auto &slot = self->ring[(self->ringHead + self->ringCount) % kRing];
        memcpy(slot.data, data, length);
        slot.length = length;
        self->ringCount++;
    }
    IOSimpleLockUnlock(self->ringLock);
}

void Tb710fuAudioDevice::onTick(OSObject *owner, IOTimerEventSource *sender)
{
    Tb710fuAudioDevice *self = static_cast<Tb710fuAudioDevice *>(owner);
    if (!self) return;
    self->tickOnce();
    if (sender) {
        const bool idle = (self->stage == Tb710fuAudioStreaming &&
                           (self->graph.step == Tb710fuGraphRunning || self->graph.step == Tb710fuGraphRested) &&
                           self->streamMask == 0u &&
                           __atomic_load_n(&self->ringCount, __ATOMIC_RELAXED) == 0u);
        sender->setTimeoutMS(idle ? 50u : kTickMs);
    }
}

/* ------------------------------ bring-up stages ------------------------------ */

struct AudioWindow {
    IOMemoryMap *map = nullptr;
    uintptr_t va = 0;
    AudioWindow(uint64_t at, uint32_t bytes)
    {
        IOMemoryDescriptor *memory = IOMemoryDescriptor::withPhysicalAddress((IOPhysicalAddress)at, bytes, kIODirectionInOut);
        map = memory ? memory->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
        if (memory) memory->release();
        va = map ? (uintptr_t)map->getVirtualAddress() : 0;
    }
    ~AudioWindow() { if (map) map->release(); }
    uint32_t get(uint32_t at) const { return *(volatile uint32_t *)(va + at); }
    void put(uint32_t at, uint32_t value) const
    {
        *(volatile uint32_t *)(va + at) = value;
        __asm__ volatile("dsb sy" ::: "memory");
    }
};

/* gcc-sm8650.c: GPLL0 vote 0x52020 bit 0, QUPv3 wrapper 2 votes 0x52010 bits 0..4 (core 2x, core, master and slave AHB,
 * S0), the S0 source 0x1e010 with its DFS levels. The same bus and values as UniXNU-houji's HoujiAudioProbe.cpp. */
static constexpr uint64_t kGcc = 0x100000;
static constexpr uint32_t kNoLevel = 0xffu;

static uint64_t dfsLevelHz(uint32_t cfg, uint32_t m, uint32_t n)
{
    const uint32_t source = (cfg >> 8) & 7u, half = cfg & 0x1fu;
    uint64_t hz = source == 0 ? 19200000ull : source == 1 ? 600000000ull : source == 6 ? 300000000ull : 0ull;
    if (half) hz = hz * 2u / (half + 1u);
    if ((cfg >> 12) & 3u) {
        const uint32_t top = m & 0xffffu, bottom = (~n & 0xffffu) + top;
        if (bottom) hz = hz * top / bottom;
    }
    return hz;
}

static bool enableBusClocks(uint32_t *level)
{
    constexpr uint32_t kWrap2 = 0x1fu, kClkOff = 1u << 31;
    constexpr uint32_t kHalts[] = {0x28cu, 0x290u, 0x294u, 0x2a4u};   // in the page at 0x23000
    AudioWindow low(kGcc, 0x1000), engine(kGcc + 0x1e000, 0x1000), wrapper(kGcc + 0x23000, 0x1000),
        votes(kGcc + 0x52000, 0x1000);
    if (!low.va || !engine.va || !wrapper.va || !votes.va) {
        tb710fu_audio_note("i2c: GCC did not map\n");
        return false;
    }
    if (!(votes.get(0x20) & 1u)) votes.put(0x20, votes.get(0x20) | 1u);
    for (unsigned i = 0; i < 100 && !(low.get(0) & (1u << 31)); ++i) IODelay(10);
    const uint32_t before = votes.get(0x10);
    if ((before & kWrap2) != kWrap2) votes.put(0x10, before | kWrap2);
    bool ready = false;
    for (unsigned i = 0; i < 2000 && !ready; ++i) {
        ready = !(engine.get(0x4) & kClkOff);
        for (uint32_t halt : kHalts) {
            const uint32_t value = wrapper.get(halt);
            if ((value & kClkOff) && !(value & 2u)) ready = false;
        }
        if (!ready) IODelay(10);
    }
    *level = kNoLevel;
    for (uint32_t l = 0; l < 8 && *level == kNoLevel; ++l)
        if (dfsLevelHz(engine.get(0x2c + 4 * l), engine.get(0x6c + 4 * l), engine.get(0xac + 4 * l)) == 19200000ull)
            *level = l;
    printf("tb321fu audio: bus clocks vote=%x->%x halts=%x %x %x %x %x pll=%x level=%u ready=%u\n", before,
           votes.get(0x10), wrapper.get(kHalts[0]), wrapper.get(kHalts[1]), wrapper.get(kHalts[2]),
           wrapper.get(kHalts[3]), engine.get(0x4), low.get(0), *level, ready ? 1u : 0u);
    if (!ready) tb710fu_audio_note("i2c: bus clocks stay gated\n");
    return ready;
}

static bool configureBusPinsAndResetAmps()
{
    constexpr uint32_t kMuxMask = 0xfu << 2, kOutput = 1u << 9, kExtended = 1u << 11, kExtendedOn = 1u << 12;
    AudioWindow tlmm(kTlmmBase, kTlmmBytes);
    if (!tlmm.va) return false;
    for (uint32_t pin = 0; pin < 2; ++pin) {   // qup2_se0, 2 mA, pull up; ours, not the sensor island's
        const uint32_t before = tlmm.get(pin * kTlmmPinStride);
        tlmm.put(pin * kTlmmPinStride, 3u | 1u << 2 | kExtendedOn | (before & kExtended));
        printf("tb321fu audio: bus pin gpio%u %08x->%08x\n", pin, before, tlmm.get(pin * kTlmmPinStride));
    }
    for (uint32_t pin : kResetPin) {
        uint32_t control = tlmm.get(pin * kTlmmPinStride);
        if (control & kExtended) control |= kExtendedOn;
        tlmm.put(pin * kTlmmPinStride + 4, 0u);
        tlmm.put(pin * kTlmmPinStride, (control & ~kMuxMask) | kOutput);
    }
    IODelay(2000);
    for (uint32_t pin : kResetPin) tlmm.put(pin * kTlmmPinStride + 4, 2u);
    IODelay(3000);
    return true;
}

/* An engine nobody has used since power-on has its firmware but no timing: 400 kHz from the 19.2 MHz level, the numbers
 * of i2c-qcom-geni.c. */
static void timeBus(Tb710fuAudioGeniChannel *bus, uint32_t level)
{
    auto rd = [bus](uint32_t at) { return Tb710fuAudioGeniChannel::readRegister(bus, at); };
    auto wr = [bus](uint32_t at, uint32_t value) { Tb710fuAudioGeniChannel::writeRegister(bus, at, value); };
    printf("tb321fu audio: bus engine fw=%x off=%x clk=%x counters=%x\n", rd(TB710FU_GENI_FW_REVISION),
           rd(TB710FU_GENI_IF_DISABLE), rd(TB710FU_GENI_CLK_CFG), rd(TB710FU_GENI_SCL_COUNTERS));
    if (((rd(TB710FU_GENI_FW_REVISION) >> 8) & 0xffu) != TB710FU_GENI_PROTO_I2C || level == kNoLevel ||
        ((rd(TB710FU_GENI_CLK_CFG) & 1u) && rd(TB710FU_GENI_SCL_COUNTERS))) return;
    wr(0x28, rd(0x28) | 0x7fu);
    wr(0xe30, rd(0xe30) | 0xfu);
    wr(0x24, 0x7f);
    wr(0x20, 1);
    wr(0xe18, 0);
    wr(0x7c, level);
    wr(TB710FU_GENI_CLK_CFG, 2u << 4 | 1u);
    wr(TB710FU_GENI_SCL_COUNTERS, 5u << 20 | 12u << 10 | 24u);
}

/*
 * The board DTS applies tdm1_default through the sndcard node's pinctrl-0, which macOS has no
 * driver for, so nothing on this side ever muxed gpio121..124 away from GPIO mode. The AW88461
 * parts then see no bit clock and report SYSST.NOCLKS (bit 5), which blocks their unmute.
 *
 * sm8650-lenovo-tb710fu.dts, all four groups identical in the properties that matter:
 *   clk-pins  gpio121 i2s1_sck    drive-strength 8, bias-disable
 *   ws-pins   gpio123 i2s1_ws     drive-strength 8, bias-disable
 *   din-pins  gpio122 i2s1_data0  drive-strength 8, bias-disable
 *   dout-pins gpio124 i2s1_data1  drive-strength 8, bias-disable
 *
 * msm_pinmux_set_mux() writes the index of the requested function inside the pin's funcs array,
 * not the enum id: pinctrl-sm8650.c lists gpio first and i2s1_* second for all four pins, so the
 * value is 1. mux_bit is 2, drv_bit is 6, and msm_regval_to_drive(v) is (v + 1) * 2, so 8 mA is 3.
 * bias-disable leaves pull at 0. The DTS sets no output-high/output-low on any of them, so OE
 * (bit 9) stays clear and the LPASS block, not the TLMM pad driver, owns the direction.
 */
static bool configureTdmPins()
{
    constexpr uint32_t kFuncI2s1 = 1u;
    constexpr uint32_t kMuxShift = 2u;
    constexpr uint32_t kDriveShift = 6u;
    constexpr uint32_t kDrive8mA = 3u;
    struct Pin {
        uint32_t gpio;
        const char *name;
    };
    const Pin pins[] = {
        {121u, "sck"},
        {123u, "ws"},
        {122u, "data0"},
        {124u, "data1"},
    };
    IOMemoryDescriptor *tlmm =
        IOMemoryDescriptor::withPhysicalAddress((IOPhysicalAddress)kTlmmBase, kTlmmBytes, kIODirectionInOut);
    IOMemoryMap *map = tlmm ? tlmm->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    if (tlmm) tlmm->release();
    if (!map) {
        tb710fu_audio_note("tdm: TLMM did not map\n");
        return false;
    }
    uint8_t *base = (uint8_t *)map->getVirtualAddress();
    const uint32_t cfg = (kFuncI2s1 << kMuxShift) | (kDrive8mA << kDriveShift);
    for (unsigned i = 0; i < sizeof pins / sizeof pins[0]; ++i) {
        volatile uint32_t *ctl = (volatile uint32_t *)(base + pins[i].gpio * kTlmmPinStride);
        const uint32_t before = *ctl;
        *ctl = cfg;
        const uint32_t after = *ctl;
        printf("TB710FU audio: tdm pin gpio%u %s cfg=%08x->%08x\n", pins[i].gpio, pins[i].name, before, after);
    }
    map->release();
    tb710fu_audio_note("tdm pins muxed (i2s1 sck/ws/data0/data1)\n");
    return true;
}

bool Tb710fuAudioDevice::bringUpI2c()
{
    uint32_t level = kNoLevel;
    lastError = Tb710fuAudioErrorI2c;
    if (!enableBusClocks(&level)) return false;
    if (!configureBusPinsAndResetAmps()) {
        tb710fu_audio_note("i2c: TLMM did not map\n");
        return false;
    }
    configureTdmPins();   // nothing else here puts the sound port's pins on the pads
    if (!i2c.mapRegisters()) {
        tb710fu_audio_note("i2c: engine at 0x%08x did not map\n", kI2cBase);
        return false;
    }
    timeBus(&i2c, level);
    const Tb710fuGeniIo io = {&Tb710fuAudioGeniChannel::readRegister, &Tb710fuAudioGeniChannel::writeRegister, &i2c};
    const int prepared = tb710fu_geni_prepare(&i2c.geni, &io, kAmpAddress[0], 0 /* a classic engine */);
    printf("tb321fu audio: bus proto=%u clk=0x%x counters=0x%x fifo=%u/%u prepare=%d\n", i2c.geni.proto,
           i2c.geni.clock_config, i2c.geni.timing_counters, i2c.geni.tx_fifo_words, i2c.geni.rx_fifo_words, prepared);
    tb710fu_audio_note("i2c proto=%u clk=0x%x fifo=%u/%u\n", i2c.geni.proto, i2c.geni.clock_config,
                       i2c.geni.tx_fifo_words, i2c.geni.rx_fifo_words);
    if (prepared != Tb710fuGeniOk) return false;
    lastError = Tb710fuAudioNoError;
    return true;
}

bool Tb710fuAudioDevice::loadAcf()
{
    if (!tb710fu_fw_open) {
        tb710fu_audio_note("acf: no firmware reader in this kernel\n");
        return false;
    }
    void *handle = nullptr;
    uint64_t size = 0;
    int error = tb710fu_fw_open(options.acfPath, &handle, &size);
    if (error && tb710fu_fw_open_addon)
        error = tb710fu_fw_open_addon("aw88461_tb321fu.bin", &handle, &size);
    if (error && tb710fu_fw_open_addon_path)
        error = tb710fu_fw_open_addon_path("awinic/aw88461_tb321fu.bin", &handle, &size);
    if (error || !handle || !size) {
        lastError = Tb710fuAudioErrorFirmware;
        tb710fu_audio_note("acf: unavailable on Data and in the boot addon (error %d)\n", error);
        return false;
    }
    if (size > 64 * 1024) { tb710fu_fw_close(handle); return false; }
    acfBytes = (uint8_t *)IOMalloc((vm_size_t)size);
    if (!acfBytes) { tb710fu_fw_close(handle); return false; }
    if (tb710fu_fw_read(handle, 0, acfBytes, (size_t)size)) {
        tb710fu_fw_close(handle);
        tb710fu_audio_note("acf: read failed\n");
        return false;
    }
    tb710fu_fw_close(handle);
    acfLength = (uint32_t)size;
    char why[48] = {0};
    const int opened = tb710fu_acf_open(&acf, acfBytes, acfLength, why, sizeof why);
    if (opened != Tb710fuAcfOk) {
        tb710fu_audio_note("acf: refused (%d: %s)\n", opened, why);
        lastError = Tb710fuAudioErrorFirmware;
        return false;
    }
    printf("TB710FU audio: acf %u bytes project=%s part=%s records=%u profiles=%u image=0x%x\n", acfLength,
           acf.project, acf.record[0].model, acf.record_count, acf.profile_count, acf.image_id);
    tb710fu_audio_note("acf %uB %s/%s rec=%u\n", acfLength, acf.project, acf.record[0].model, acf.record_count);
    return true;
}

bool Tb710fuAudioDevice::bringUpAmps()
{
    ampBus.write = &ampWrite;
    ampBus.read = &ampRead;
    ampBus.context = &i2c;
    // The ACF's per-profile identity word is what the probe records next to the live reads, so
    // the profile file is opened before the parts are identified when this stage needs it.
    if (options.stage >= Tb710fuAudioAmpInit && !acf.record_count && !loadAcf()) return false;
    uint32_t present = 0, loaded = 0;
    for (uint32_t i = 0; i < kAmpCount; ++i) {
        const uint8_t address = kAmpAddress[i];
        const Tb710fuAcfRecord *record = acf.record_count ? tb710fu_acf_find(&acf, (uint16_t)i, 0) : nullptr;
        const uint32_t identity = record ? record->identity : 0;
        i2c.geni.address = address;
        if (tb710fu_amp_probe(&amp[i], &ampBus, address, (uint8_t)i, identity) == 0) {
            present++;
            printf("TB710FU audio: amp %u at 0x%02x identity=0x%x reads=%04x %04x %04x %04x\n", i, address, identity,
                   amp[i].probe[0], amp[i].probe[1], amp[i].probe[2], amp[i].probe[3]);
        } else {
            printf("TB710FU audio: amp %u at 0x%02x silent (reads=%04x %04x %04x %04x errors=%u)\n", i, address,
                   amp[i].probe[0], amp[i].probe[1], amp[i].probe[2], amp[i].probe[3], amp[i].read_errors);
        }
    }
    native_tb710fu_audio_stats[2] = (int32_t)present;
    tb710fu_audio_note("amps %u/%u present\n", present, kAmpCount);
    if (!present) {
        lastError = Tb710fuAudioErrorAmp;
        return false;
    }
    if (options.stage < Tb710fuAudioAmpInit) {
        stage = Tb710fuAudioI2cProbe;
        return true;
    }
    for (uint32_t i = 0; i < kAmpCount; ++i) {
        if (!amp[i].present) continue;
        const Tb710fuAcfRecord *record = tb710fu_acf_find(&acf, (uint16_t)i, 0);
        if (!record) {
            tb710fu_audio_note("acf: no profile for channel %u\n", i);
            continue;
        }
        i2c.geni.address = amp[i].address;
        if (tb710fu_amp_load(&amp[i], &acf, record, 8) == 0) {
            loaded++;
            printf("TB710FU audio: amp %u loaded %u pairs, readback %u/%u ok\n", i, amp[i].pairs,
                   amp[i].readback - amp[i].readback_bad, amp[i].readback);
        } else {
            printf("TB710FU audio: amp %u load failed after %u pairs (%u write errors, %u readback bad)\n", i,
                   amp[i].pairs, amp[i].pair_errors, amp[i].readback_bad);
        }
    }
    native_tb710fu_audio_stats[3] = (int32_t)loaded;
    native_tb710fu_audio_stats[4] = (int32_t)amp[0].writes;
    native_tb710fu_audio_stats[5] = (int32_t)(amp[0].write_errors | amp[0].readback_bad << 16);
    if (!loaded) {
        lastError = Tb710fuAudioErrorAmp;
        return false;
    }
    if (options.ampMute) setMute(0);
    stage = Tb710fuAudioAmpInit;
    return true;
}

void Tb710fuAudioDevice::enablePlaybackAmps(uint64_t now)
{
    /* The amplifier only reports BSTS/CLKS/PLLS once the TDM bit clock is running, which happens
     * when the DSP's hardware endpoint actually starts streaming - later than the first write.
     * Keep polling for half a minute instead of giving up after one second; the earlier window
     * expired long before the clock appeared and left the parts muted for the whole session. */
    constexpr uint32_t kAttempts = 600;
    constexpr uint64_t kRetryUs = 50000u;
    if (!graph.write_done || ampEnableAttempts >= kAttempts || now < ampEnableAfterUs) return;
    ampEnableAfterUs = now + kRetryUs;
    ++ampEnableAttempts;
    bool pending = false;
    for (auto &part : amp) {
        if (!part.present || !part.pairs || part.pair_errors || part.output_enabled) continue;
        i2c.geni.address = part.address;
        if (tb710fu_amp_enable(&part) == 0) {
            printf("TB710FU audio: amp 0x%02x output enabled SYSST=0x%04x\n", part.address, part.status_word);
        } else {
            pending = true;
            if (ampEnableAttempts == kAttempts)
                printf("TB710FU audio: amp 0x%02x remains muted SYSST=0x%04x\n", part.address, part.status_word);
        }
    }
    if (!pending) ampEnableAttempts = kAttempts;
}

/* Vote for the secondary interface's internal bit clock before opening the speaker graph. */
void Tb710fuAudioDevice::requestSpeakerClock()
{
    uint8_t packet[kMessage];
    /* One bclk per slot bit: rate x slots x slot_width, from the same TDM frame the endpoint runs. */
    const uint32_t slots = graphConfig.tdm.slots ? graphConfig.tdm.slots : options.speakerChannels;
    const uint32_t slotBits = graphConfig.tdm.slot_bits ? graphConfig.tdm.slot_bits : options.speakerBits;
    const uint32_t hz = options.rate * slots * slotBits;
    const uint32_t clock = graphConfig.tdm.use_tdm ? TB710FU_AR_CLK_SEC_TDM_IBIT : TB710FU_AR_CLK_SEC_I2S_IBIT;
    const uint32_t bytes = tb710fu_ar_prm_clock(packet, sizeof packet, &graph.gpr, 0, clock, hz);
    if (!bytes) {
        tb710fu_audio_note("prm: bclk request did not encode\n");
        return;
    }
    /* The builder wrote token 0; give it a real one so a completion can be told apart. */
    const uint32_t token = graph.gpr.next_token + 1u;
    graph.gpr.next_token = token;
    packet[16] = (uint8_t)token;
    packet[17] = (uint8_t)(token >> 8);
    packet[18] = (uint8_t)(token >> 16);
    packet[19] = (uint8_t)(token >> 24);
    graph.gpr.sent++;
    const int rc = pushPacket(packet, bytes);
    printf("TB710FU audio: prm bclk request clock=0x%x hz=%u token=%u rc=%d\n", clock, hz, token, rc);
    if (!rc) speakerClockToken = token;
}

static void micDelayUs(uint32_t us)
{
    if (us >= 2000u) IOSleep(us / 1000u);
    else IODelay(us);
}

void Tb710fuAudioDevice::requestMicClocks()
{
    if (micClockSent || !options.enableCapture) return;
    uint8_t packet[kMessage];
    const uint32_t votes[2] = {TB710FU_AR_HW_MACRO, TB710FU_AR_HW_DCODEC};
    for (unsigned i = 0; i < 2u; ++i) {
        const uint32_t token = graph.gpr.next_token + 1u;
        const uint32_t bytes = tb710fu_ar_prm_vote(packet, sizeof packet, &graph.gpr, token, votes[i], 1);
        if (bytes) {
            graph.gpr.next_token = token;
            graph.gpr.sent++;
            if (!pushPacket(packet, bytes)) micClockTokens[i] = token;
        }
    }
    const uint32_t token = graph.gpr.next_token + 1u;
    const uint32_t bytes = tb710fu_ar_prm_clock(packet, sizeof packet, &graph.gpr, token,
                                                TB710FU_AR_CLK_TX_CORE_MCLK, 19200000u);
    if (bytes) {
        graph.gpr.next_token = token;
        graph.gpr.sent++;
        if (!pushPacket(packet, bytes)) micClockTokens[2] = token;
    }
    micClockSent = 1u;
    printf("TB710FU audio: requested TX_CORE_MCLK + MACRO/DCODEC PRM votes tokens=(%u,%u,%u)\n",
           micClockTokens[0], micClockTokens[1], micClockTokens[2]);
}

void Tb710fuAudioDevice::initMicHardware()
{
    if (micHwInitDone || !options.enableCapture) return;
    micHwInitDone = 1u;
    IOMemoryDescriptor *dTlmm = IOMemoryDescriptor::withPhysicalAddress(kTlmmBase, kTlmmBytes, kIODirectionInOut);
    IOMemoryDescriptor *dLpi = IOMemoryDescriptor::withPhysicalAddress(TB710FU_LPASS_TLMM_BASE, TB710FU_LPASS_TLMM_SIZE, kIODirectionInOut);
    IOMemoryDescriptor *dVa = IOMemoryDescriptor::withPhysicalAddress(TB710FU_LPASS_VAMACRO_BASE, TB710FU_LPASS_VAMACRO_SIZE, kIODirectionInOut);
    IOMemoryDescriptor *dTx = IOMemoryDescriptor::withPhysicalAddress(TB710FU_LPASS_TXMACRO_BASE, TB710FU_LPASS_TXMACRO_SIZE, kIODirectionInOut);
    IOMemoryDescriptor *dSwr = IOMemoryDescriptor::withPhysicalAddress(TB710FU_SWR2_BASE, TB710FU_SWR2_SIZE, kIODirectionInOut);
    IOMemoryMap *mTlmm = dTlmm ? dTlmm->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    IOMemoryMap *mLpi = dLpi ? dLpi->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    IOMemoryMap *mVa = dVa ? dVa->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    IOMemoryMap *mTx = dTx ? dTx->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    IOMemoryMap *mSwr = dSwr ? dSwr->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    if (dTlmm) dTlmm->release();
    if (dLpi) dLpi->release();
    if (dVa) dVa->release();
    if (dTx) dTx->release();
    if (dSwr) dSwr->release();
    Tb710fuMicHwStatus st = {};
    int rc = -1;
    if (mTlmm && mLpi && mVa && mTx && mSwr) {
        // After a sleep the codec may still be finding its way back onto the bus: asked again, up to four times.
        for (unsigned tries = 0; tries < 4u && rc; ++tries) {
            if (tries) IOSleep(30);
            st = {};
            rc = tb710fu_mic_hw_init((uintptr_t)mTlmm->getVirtualAddress(),
                                     mLpi ? (uintptr_t)mLpi->getVirtualAddress() : 0u,
                                     mVa ? (uintptr_t)mVa->getVirtualAddress() : 0u,
                                     (uintptr_t)mTx->getVirtualAddress(),
                                     (uintptr_t)mSwr->getVirtualAddress(),
                                     &micDelayUs, &st);
            if (tries) printf("TB710FU audio: mic hw init, try %u: %d\n", tries + 1u, rc);
        }
    }
    micHwOk = (rc == 0) ? 1u : 0u;
    printf("TB710FU audio: mic hw init rc=%d stage=%u va=(0x%x,0x%x,0x%x) tx=(0x%x,0x%x,0x%x,0x%x) swr_ver=0x%x st=0x%x link=0x%x cfg=0x%x ee=0x%x clk=0x%x int=0x%x mcp=0x%x slv=0x%x dev=%u chip=0x%04x variant=%u\n",
           rc, st.stage, st.va_clk, st.va_top, st.va_swr, st.tx_mclk, st.tx_fs, st.tx_swr, st.tx_freq,
           st.swr_version, st.swr_status, st.link_status,
           st.swr_cfg, st.swr_ee, st.swr_clk, st.swr_int,
           st.mcp_status, st.slave_status, st.slave_dev, st.chip_id, st.variant);
    if (mSwr) mSwr->release();
    if (mTx) mTx->release();
    if (mVa) mVa->release();
    if (mLpi) mLpi->release();
    if (mTlmm) mTlmm->release();
}

/* The system sleeps: the DSP can only rest once the four subgraphs stand still and nobody holds its clocks (Tb321fuSleep.cpp asks). */
static volatile uint32_t gRestWanted, gRestState;

void Tb710fuAudioDevice::releaseClocks()
{
    uint8_t packet[kMessage];
    auto give = [&](uint32_t bytes, uint32_t token) {
        if (!bytes) return;
        graph.gpr.next_token = token;
        graph.gpr.sent++;
        (void)pushPacket(packet, bytes);
    };
    uint32_t token = graph.gpr.next_token + 1u;
    if (speakerClockToken)
        give(tb710fu_ar_prm_clock(packet, sizeof packet, &graph.gpr, token,
                                  graphConfig.tdm.use_tdm ? TB710FU_AR_CLK_SEC_TDM_IBIT : TB710FU_AR_CLK_SEC_I2S_IBIT, 0), token);
    if (micClockSent) {
        token = graph.gpr.next_token + 1u;
        give(tb710fu_ar_prm_clock(packet, sizeof packet, &graph.gpr, token, TB710FU_AR_CLK_TX_CORE_MCLK, 0), token);
        const uint32_t blocks[2] = {TB710FU_AR_HW_DCODEC, TB710FU_AR_HW_MACRO};
        for (const uint32_t block : blocks) {
            token = graph.gpr.next_token + 1u;
            give(tb710fu_ar_prm_vote(packet, sizeof packet, &graph.gpr, token, block, 0), token);
        }
    }
    speakerClockToken = 0;
    micClockSent = micClockReady = micHwInitDone = micHwOk = 0;
    for (auto &t : micClockTokens) t = 0;
}

/* With stateLock held and the link up. True: at rest, nothing else to do in this tick. */
bool Tb710fuAudioDevice::restStep()
{
    const bool wanted = __atomic_load_n(&gRestWanted, __ATOMIC_ACQUIRE) != 0;
    if (wanted && !restState && graph.step == Tb710fuGraphRunning && !streamMask && !graph.data_count) {
        for (auto &part : amp) {
            if (!part.present) continue;
            i2c.geni.address = part.address;
            (void)tb710fu_amp_quiet(&part);
        }
        if (tb710fu_graph_rest(&graph)) restState = 1;
    }
    if (restState == 1 && graph.step == Tb710fuGraphRested) {
        releaseClocks();
        restState = 2;
    }
    if (restState == 2 && !wanted && tb710fu_graph_resume(&graph)) {
        restState = 0;                   // clocks, microphone and amplifiers as at the start
        ampEnableAttempts = 0;
        ampEnableAfterUs = 0;
    }
    __atomic_store_n(&gRestState, restState, __ATOMIC_RELEASE);
    return restState == 2;
}

/* A thread. down: 0 once the sound is at rest, else its step (somebody still plays or records, or it never ran). */
extern "C" int tb321fu_audio_rest(int down)
{
    __atomic_store_n(&gRestWanted, down ? 1u : 0u, __ATOMIC_RELEASE);
    for (unsigned ms = 0; down && ms < 1500 && __atomic_load_n(&gRestState, __ATOMIC_ACQUIRE) != 2; ms += 10) IOSleep(10);
    return !down || __atomic_load_n(&gRestState, __ATOMIC_ACQUIRE) == 2 ? 0 : native_tb710fu_audio_stats[9] + 1;
}

void Tb710fuAudioDevice::pumpCaptureReads(uint64_t now)
{
    if (!options.enableCapture || !graph.handle || !playbackMap || !sharedHeader) return;
    if (!(streamMask & 2u)) return;
    for (uint32_t n = 0; n < TB710FU_AUDIO_CHUNKS; ++n) {
        uint32_t dmaOffset = 0;
        if (tb710fu_graph_period(&graph, 1, &dmaOffset)) break;
        if (tb710fu_graph_read(&graph, dmaOffset, TB710FU_AUDIO_CHUNK_BYTES, now) != 0) break;
    }
}

bool Tb710fuAudioDevice::bringUpGraph()
{
    if (!tb710fu_power_link_acquire || !tb710fu_power_link_send) {
        tb710fu_audio_note("graph: no ADSP transport in this kernel\n");
        lastError = Tb710fuAudioErrorLink;
        return false;
    }
    const Tb710fuPowerLinkClient client = {&Tb710fuAudioDevice::linkState, &Tb710fuAudioDevice::linkReceive};
    link = tb710fu_power_link_acquire(kChannel, kMessage, 4, &client, this);
    if (!link) {
        tb710fu_audio_note("graph: adsp_apps not registered (add adsp=2)\n");
        lastError = Tb710fuAudioErrorLink;
        return false;
    }
    graphConfig.gpr_src_domain = options.gprSrc;
    graphConfig.gpr_dst_domain = options.gprDst;
    graphConfig.speaker.rate = (uint16_t)options.rate;
    graphConfig.speaker.bits = (uint16_t)options.speakerBits;
    graphConfig.speaker.channels = (uint16_t)options.speakerChannels;
    graphConfig.capture.rate = (uint16_t)options.rate;
    graphConfig.capture.bits = (uint16_t)options.captureBits;
    graphConfig.capture.channels = (uint16_t)options.captureChannels;
    graphConfig.tdm.lpaif = 0;
    graphConfig.tdm.interface = options.tdmInterface;
    graphConfig.tdm.sd_line = options.tdmSd;
    graphConfig.tdm.ws_source = options.tdmWs;
    // The working board topology uses slots 0..3 of an eight-slot DSP_B frame.
    graphConfig.tdm.slots = options.tdmParam ? 8u : options.speakerChannels;
    graphConfig.tdm.slot_bits = options.tdmParam ? 32u : options.speakerBits;
    graphConfig.tdm.channels = options.speakerChannels;
    graphConfig.tdm.use_tdm = (int)options.tdmParam;
    graphConfig.mic.lpaif = 1;
    graphConfig.mic.codec_dma_index = 4;   // TX_CODEC_DMA_TX_3
    graphConfig.mic.channel_mask = options.captureChannels > 1 ? 0x3u : 0x1u;
    graphConfig.open_capture = options.enableCapture;
    graphConfig.map_buffer = playbackMap != nullptr;
    graphConfig.buffer_address = sharedDspAddress;
    graphConfig.buffer_bytes = playbackMap ? static_cast<uint32_t>(playbackMap->getLength()) : 0;
    const Tb710fuAudioPort port = {&Tb710fuAudioDevice::portSend, this};
    tb710fu_graph_init(&graph, &port, &graphConfig);
    tb710fu_audio_note("graph armed spk=%uch@%u/%ubit %s intf=%u slots=%u width=%u cap=%uch gpr=%u->%u\n",
                       options.speakerChannels, options.rate, options.speakerBits, options.tdmParam ? "TDM" : "I2S",
                       options.tdmInterface, graphConfig.tdm.slots, graphConfig.tdm.slot_bits,
                       options.enableCapture ? options.captureChannels : 0, options.gprSrc, options.gprDst);
    stage = Tb710fuAudioGraphOpen;
    return true;
}

/*
 * Qualcomm firmware can reject S2CR.TYPE=BYPASS. Share an existing VA64
 * Stage-1 identity bank, following the storage/CDC pass-through sequence.
 * The CDC route lives for the boot once its takeover completes. Audio owns
 * only its own stream entries and never changes the bank's registers.
 */
template <typename Read, typename Write>
static const char *configureAudioSmmu(Read rd, Write wr)
{
    constexpr uint32_t kValid = 1u << 31;
    constexpr uint32_t kDwc3Sid = 0x40u;
    constexpr uint32_t kSids[] = {0x1001u, 0x1081u, 0x1061u};
    constexpr unsigned kStreams = sizeof(kSids) / sizeof(kSids[0]);
    constexpr unsigned kUfsReservedBanks = 8;
    constexpr unsigned kSmmuBytes = 0x100000u;
    const uint32_t scr0 = rd(0x000u);
    if (scr0 & 1u) return nullptr; // CLIENTPD: traffic already passes through.
    const uint32_t idr0 = rd(0x020u);
    const uint32_t idr1 = rd(0x024u);
    const uint32_t idr2 = rd(0x028u);
    const unsigned groups = idr0 & 0xffu;
    const unsigned banks = idr1 & 0xffu;
    const unsigned pages = 1u << (((idr1 >> 28) & 7u) + 1u);
    if ((scr0 & 8u) || !(idr0 & (1u << 27)) || !(idr0 & (1u << 30)) || !(idr2 & (1u << 12)) ||
        (idr1 & (1u << 31)) || groups < 2 || groups > 128 || !banks || banks > 128 ||
        pages > 128 || (pages + banks) * 4096u > kSmmuBytes) {
        return "unsupported APPS SMMU geometry";
    }
    for (unsigned shift = 0; shift <= 8; shift += 4)
        if (((idr2 >> shift) & 0xfu) > 5u) return "unsupported APPS SMMU address width";

    auto identityBank = [&](uint32_t s2cr) {
        const unsigned bank = s2cr & 0xffu;
        if ((s2cr & 0x30000u) || !bank || bank >= banks || banks - bank <= kUfsReservedBanks)
            return false;
        // Inspect GR1 first so only a nominated identity context page is read.
        return rd(0x1000u + 4u * bank) == 0x10000u && rd(0x1800u + 4u * bank) == 1u &&
               rd((pages + bank) * 4096u) == 0u;
    };
    struct Route {
        unsigned slot;
        uint32_t smr, s2cr;
    };
    Route matches[kStreams] = {};
    Route freeSlots[kStreams] = {};
    bool bankUsed[128] = {};
    unsigned freeCount = 0;
    unsigned sharedBank = 0;
    unsigned cdcMatches = 0;
    for (unsigned g = groups; g-- > 0;) {
        const uint32_t smr = rd(0x800u + 4u * g);
        if (!(smr & kValid)) {
            // Storage takes its group from the top. CDC and Wi-Fi allocate from the bottom.
            if (g + 1u < groups && freeCount < kStreams)
                freeSlots[freeCount++] = {g, smr, rd(0xc00u + 4u * g)};
            continue;
        }
        const uint32_t s2cr = rd(0xc00u + 4u * g);
        if (((s2cr >> 16) & 3u) == 0u && (s2cr & 0xffu) < 128u) {
            bankUsed[s2cr & 0xffu] = true;
        }
        const uint32_t mask = (smr >> 16) & 0x7fffu;
        if (((smr ^ kDwc3Sid) & 0xffffu & ~mask) == 0u) {
            if (++cdcMatches == 1u && mask == 0u && identityBank(s2cr))
                sharedBank = s2cr & 0xffu;
            else
                sharedBank = 0;
        }
        for (unsigned i = 0; i < kStreams; ++i) {
            if (((smr ^ kSids[i]) & 0xffffu & ~mask) != 0u) continue;
            if (matches[i].smr) return "overlapping ADSP stream entries";
            if ((s2cr & 0x30000u) != 0x10000u && !identityBank(s2cr))
                return "ADSP stream has a non-identity route";
            matches[i] = {g, smr, s2cr};
        }
    }

    unsigned needed = 0;
    for (const Route &match : matches)
        if (!match.smr) ++needed;
    if (!needed) return nullptr;
    if (needed > freeCount) return "no free ADSP stream groups";
    if (!sharedBank) {
        // Fallback when USB CDC reused an existing firmware route or is disabled:
        // claim an unused APSS-accessible disabled VA64 Stage-1 context bank.
        const unsigned startBank = banks > kUfsReservedBanks + 1u ? banks - kUfsReservedBanks - 1u : banks - 2u;
        for (unsigned bank = startBank; bank >= 1u; --bank) {
            if (bankUsed[bank]) continue;
            const unsigned cbOff = (pages + bank) * 4096u;
            const unsigned cbarOff = 0x1000u + 4u * bank;
            const unsigned cba2rOff = 0x1800u + 4u * bank;
            const uint32_t savedSctlr = rd(cbOff);
            if (savedSctlr & 1u) continue; // Never disable a live translating bank.
            const uint32_t savedCbar = rd(cbarOff);
            const uint32_t savedCba2r = rd(cba2rOff);
            wr(cbOff, 0u);
            if (rd(cbOff) != 0u) {
                wr(cbOff, savedSctlr);
                continue;
            }
            wr(cba2rOff, 1u);
            wr(cbarOff, 0x10000u);
            if (rd(cba2rOff) != 1u || rd(cbarOff) != 0x10000u || rd(cbOff) != 0u) {
                wr(cbOff, 0u);
                wr(cba2rOff, savedCba2r);
                wr(cbarOff, savedCbar);
                wr(cbOff, savedSctlr);
                continue;
            }
            sharedBank = bank;
            printf("TB710FU audio: allocated ADSP identity context bank %u (cdcMatches=%u)\n",
                   sharedBank, cdcMatches);
            break;
        }
    }
    if (!sharedBank) return "no free VA64 identity context for ADSP";

    unsigned applied = 0;
    uint32_t newSmrs[kStreams] = {};
    const char *error = nullptr;
    for (unsigned i = 0; i < kStreams; ++i) {
        if (matches[i].smr) continue;
        const Route &route = freeSlots[applied];
        const unsigned smrOff = 0x800u + 4u * route.slot;
        const unsigned s2crOff = 0xc00u + 4u * route.slot;
        if (rd(smrOff) != route.smr || rd(s2crOff) != route.s2cr) {
            error = "ADSP stream group changed before setup";
            break;
        }
        const uint32_t smr = kValid | kSids[i];
        newSmrs[applied++] = smr;
        wr(s2crOff, sharedBank);
        if (rd(s2crOff) != sharedBank) {
            error = "ADSP stream context readback";
            break;
        }
        wr(smrOff, smr);
        if (rd(smrOff) != smr || rd(s2crOff) != sharedBank) {
            error = "ADSP stream mapping readback";
            break;
        }
    }
    if (error) {
        while (applied) {
            --applied;
            const Route &route = freeSlots[applied];
            const unsigned smrOff = 0x800u + 4u * route.slot;
            const unsigned s2crOff = 0xc00u + 4u * route.slot;
            if (rd(smrOff) == newSmrs[applied]) wr(smrOff, route.smr);
            if (rd(smrOff) == route.smr && rd(s2crOff) != route.s2cr) wr(s2crOff, route.s2cr);
        }
    }
    return error;
}

static const char *setupAudioSmmu()
{
    constexpr uint64_t kSmmuBase = 0x15000000ULL;
    constexpr uint32_t kSmmuBytes = 0x100000u;
    IOMemoryMap *map = nullptr;
    uintptr_t va = tb710fu_cdc_smmu_va ? tb710fu_cdc_smmu_va() : 0;
    if (!va) {
        IOMemoryDescriptor *desc = IOMemoryDescriptor::withPhysicalAddress(kSmmuBase, kSmmuBytes, kIODirectionInOut);
        map = desc ? desc->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
        if (desc) desc->release();
        if (!map) return "APPS SMMU map failed";
        va = (uintptr_t)map->getVirtualAddress();
    }
    auto rd = [va](uint32_t off) -> uint32_t {
        uint32_t value;
        __asm__ volatile("ldr %w0, [%1]\n\tdsb sy" : "=r"(value) : "r"(va + off) : "memory");
        return value;
    };
    auto wr = [va](uint32_t off, uint32_t value) {
        __asm__ volatile("str %w0, [%1]\n\tdsb sy" :: "r"(value), "r"(va + off) : "memory");
    };
    IOLock *smmuLock = tb710fu_apps_smmu_lock ? tb710fu_apps_smmu_lock() : nullptr;
    if (smmuLock) IOLockLock(smmuLock);
    const char *error = va ? configureAudioSmmu(rd, wr) : "APPS SMMU map has no address";
    if (smmuLock) IOLockUnlock(smmuLock);
    if (map) map->release();
    return error;
}

bool Tb710fuAudioDevice::mapBuffer()
{
    const uint32_t bytes = TB710FU_AUDIO_SHARED_HEADER + 2u * TB710FU_AUDIO_SHARED_BYTES;
    const uint32_t mappedBytes = (bytes + PAGE_SIZE - 1u) & ~(PAGE_SIZE - 1u);
    const uint32_t playbackBytes = TB710FU_GRAPH_DATA_DEPTH * TB710FU_AUDIO_CHUNK_BYTES;
    const uint32_t playbackMappedBytes = (playbackBytes + PAGE_SIZE - 1u) & ~(PAGE_SIZE - 1u);
    const uint32_t reservedBytes = mappedBytes + playbackMappedBytes;
    // AudioReach takes a 32-bit address tagged with the stream index in bits [35:32].
    // 0xd0000000, the sister's place, lies in this port's UEFI heap (0xb8000000 to 0xd3a00000). The 64 KiB after it are plain
    // memory to Android, reserved by nobody in the live device tree, and below the 0x8c0000000 bank macOS lives in.
    constexpr uint64_t kBufferStart = 0xd4000000ULL;
    constexpr uint64_t kBufferEnd = kBufferStart + 0x10000u;
    uint64_t pa = kBufferStart;
    PE_parse_boot_argn("audio-pa", &pa, sizeof pa);
    if (reservedBytes > kBufferEnd - kBufferStart || (pa & (PAGE_SIZE - 1u)) ||
        pa < kBufferStart || pa > kBufferEnd - reservedBytes) {
        tb710fu_audio_note("buffer: invalid low-DRAM pa 0x%llx\n", pa);
        lastError = Tb710fuAudioErrorBuffer;
        return false;
    }
    IOMemoryDescriptor *buf = IOMemoryDescriptor::withPhysicalAddress(
        (IOPhysicalAddress)pa, (IOByteCount)mappedBytes, kIODirectionOutIn);
    if (!buf) {
        tb710fu_audio_note("buffer: low-DRAM descriptor failed at 0x%llx\n", pa);
        lastError = Tb710fuAudioErrorBuffer;
        return false;
    }
    IOMemoryMap *map = buf->map(kIOMapAnywhere | kIOMapWriteCombineCache);
    void *address = map ? reinterpret_cast<void *>(map->getVirtualAddress()) : nullptr;
    if (!map || !address) {
        tb710fu_audio_note("buffer: low-DRAM map failed at 0x%llx\n", pa);
        lastError = Tb710fuAudioErrorBuffer;
        if (map) map->release();
        buf->release();
        return false;
    }
    // Keep HAL staging separate from periods that the DSP still owns.
    const uint64_t playbackPa = pa + mappedBytes;
    IOMemoryDescriptor *playback = IOMemoryDescriptor::withPhysicalAddress(
        (IOPhysicalAddress)playbackPa, (IOByteCount)playbackMappedBytes, kIODirectionOutIn);
    IOMemoryMap *dma = playback ? playback->map(kIOMapAnywhere | kIOMapWriteCombineCache) : nullptr;
    if (playback) playback->release();
    if (!dma || !dma->getVirtualAddress()) {
        tb710fu_audio_note("buffer: playback DMA map failed at 0x%llx\n", playbackPa);
        lastError = Tb710fuAudioErrorBuffer;
        if (dma) dma->release();
        map->release();
        buf->release();
        return false;
    }

    printf("TB710FU audio: configuring ADSP stream routes\n");
    const char *routeError = setupAudioSmmu();
    if (routeError) {
        tb710fu_audio_note("buffer: %s\n", routeError);
        printf("TB710FU audio: %s\n", routeError);
        lastError = Tb710fuAudioErrorBuffer;
        dma->release();
        map->release();
        buf->release();
        return false;
    }
    tb710fu_audio_clear_dma(static_cast<volatile uint32_t *>(address), mappedBytes / sizeof(uint32_t));
    shared = buf;
    sharedMap = map;
    playbackMap = dma;
    sharedBytes = bytes;
    sharedPhysical = playbackPa;
    sharedDspAddress = playbackPa | (1ULL << 32); /* stream index 1 (0x1001 & 0xf) */
    sharedHeader = static_cast<Tb710fuAudioSharedHeader *>(address);
    sharedHeader->magic = TB710FU_AUDIO_ABI_MAGIC;
    sharedHeader->version = TB710FU_AUDIO_ABI_VERSION;
    sharedHeader->bytes = bytes;
    sharedHeader->chunk_bytes = TB710FU_AUDIO_CHUNK_BYTES;
    sharedHeader->chunks = TB710FU_AUDIO_CHUNKS;
    printf("TB710FU audio: low-DRAM playback %u bytes (%u mapped) pa=0x%llx dsp=0x%llx\n",
           playbackBytes, playbackMappedBytes, sharedPhysical, sharedDspAddress);
    tb710fu_audio_note("buffer %u bytes pa=0x%llx dsp=0x%llx\n",
                       playbackBytes, sharedPhysical, sharedDspAddress);
    return true;
}

bool Tb710fuAudioDevice::startGraph(bool allowStreaming)
{
    if (options.stage >= Tb710fuAudioStreaming) {
        if (allowStreaming) {
            (void)mapBuffer(); // Keep the graph available when DMA cannot be established.
        } else {
            lastError = Tb710fuAudioErrorTimeout;
            printf("TB710FU audio: DSP DMA setup deferred, starting graph-only audio\n");
        }
    }
    if (!bringUpGraph()) return false;
    native_tb710fu_audio_stats[0] = (int32_t)stage;
    native_tb710fu_audio_stats[15] = (int32_t)lastError;
    setProperty("tb710fu-audio-stage", (unsigned long long)stage, 32);
    tick->setTimeoutMS(kTickMs);
    return true;
}

/* ---------------------------------- run loop --------------------------------- */

int Tb710fuAudioDevice::portSend(void *context, const uint8_t *packet, uint32_t bytes)
{
    Tb710fuAudioDevice *self = static_cast<Tb710fuAudioDevice *>(context);
    return self ? self->pushPacket(packet, bytes) : -1;
}

uint64_t Tb710fuAudioDevice::nowUs()
{
    uint64_t nanoseconds = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &nanoseconds);
    return nanoseconds / 1000u;
}

bool Tb710fuAudioDevice::linkReady()
{
    return link && __atomic_load_n(&linkUp, __ATOMIC_ACQUIRE) &&
        __atomic_load_n(&linkEpoch, __ATOMIC_ACQUIRE) == graphLinkEpoch;
}

int Tb710fuAudioDevice::pushPacket(const uint8_t *packet, uint32_t bytes)
{
    if (!linkReady() || !tb710fu_power_link_send) return -1;
    return tb710fu_power_link_send(link, packet, bytes) ? -1 : 0;
}

void Tb710fuAudioDevice::serviceRing()
{
    for (;;) {
        uint32_t length = 0;
        uint8_t packet[kMessage];
        IOSimpleLockLock(ringLock);
        if (!ringCount) { IOSimpleLockUnlock(ringLock); return; }
        auto &slot = ring[ringHead];
        length = slot.length;
        memcpy(packet, slot.data, length);
        ringHead = (ringHead + 1) % kRing;
        ringCount--;
        IOSimpleLockUnlock(ringLock);
        Tb710fuArAnswer answer;
        const int kind = tb710fu_ar_parse(packet, length, &answer);
        if (speakerClockToken && answer.token == speakerClockToken && answer.src_port == TB710FU_GPR_PORT_PRM &&
            ((kind == Tb710fuArPrmDone && answer.opcode == TB710FU_AR_OP_PRM_REQUEST_DONE) ||
             (kind == Tb710fuArBasicResult && answer.result_opcode == TB710FU_AR_OP_PRM_REQUEST))) {
            printf("TB710FU audio: prm bclk response opcode=0x%x status=0x%x\n", answer.opcode, answer.status);
            continue;
        }
        bool micPrmMatched = false;
        for (unsigned mi = 0; mi < 3u; ++mi) {
            if (micClockTokens[mi] && answer.token == micClockTokens[mi] && answer.src_port == TB710FU_GPR_PORT_PRM) {
                printf("TB710FU audio: prm mic[%u] response kind=%d opcode=0x%x status=0x%x\n",
                       mi, kind, answer.opcode, answer.status);
                const bool response = (kind == Tb710fuArPrmDone && answer.opcode == TB710FU_AR_OP_PRM_REQUEST_DONE) ||
                    (kind == Tb710fuArBasicResult && answer.result_opcode == TB710FU_AR_OP_PRM_REQUEST);
                if (response && !answer.status) micClockReady |= 1u << mi;
                micPrmMatched = true;
                break;
            }
        }
        if (micPrmMatched) continue;
        const uint32_t activeStep = graph.step;
        const uint32_t prevReadDone = graph.read_done;
        const uint32_t prevForeign = graph.foreign;
        const int gprRc = tb710fu_graph_packet(&graph, packet, length);
        if (graph.foreign != prevForeign && graph.foreign <= 8u) {
            printf("TB710FU audio: foreign#%u len=%u kind=%d op=0x%x src=0x%x tok=%u st=0x%x addr=0x%llx h=0x%x db=%u off=%u\n",
                   graph.foreign, length, kind, answer.opcode, answer.src_port, answer.token,
                   answer.status, (unsigned long long)answer.address, answer.handle,
                   answer.data_bytes, answer.offset);
        }
        if (gprRc < 0) {
            lastError = Tb710fuAudioErrorGraph;
            native_tb710fu_audio_stats[9] = (int32_t)graph.step;
            native_tb710fu_audio_stats[10] = (int32_t)graph.last_status;
            printf("TB710FU audio: graph refused step %u status 0x%x\n", activeStep, graph.last_status);
            tb710fu_audio_note("graph stopped at step %u status 0x%x\n", graph.step, graph.last_status);
        } else {
            if (graph.read_done != prevReadDone && !graph.discard_completed && (streamMask & 2u) &&
                playbackMap && sharedHeader &&
                answer.address >= sharedDspAddress) {
                const uint64_t dmaOff = answer.address - sharedDspAddress;
                if (dmaOff >= TB710FU_AUDIO_SHARED_BYTES && dmaOff < 2u * TB710FU_AUDIO_SHARED_BYTES &&
                    dmaOff % TB710FU_AUDIO_CHUNK_BYTES == 0 &&
                    dmaOff + TB710FU_AUDIO_CHUNK_BYTES <= playbackMap->getLength()) {
                    const uintptr_t srcVa = playbackMap->getVirtualAddress() + (uintptr_t)dmaOff;
                    uint64_t ctr = 0;
                    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
                    const uintptr_t line = 4u << ((ctr >> 16) & 15u);
                    for (uintptr_t at = srcVa & ~(line - 1u); at < srcVa + TB710FU_AUDIO_CHUNK_BYTES; at += line)
                        __asm__ volatile("dc ivac, %0" :: "r"(at) : "memory");
                    __asm__ volatile("dsb sy" ::: "memory");
                    const int rc = tb710fu_capture_publish(sharedHeader,
                        reinterpret_cast<const volatile uint8_t *>(srcVa), answer.offset, answer.data_bytes,
                        options.captureChannels, options.captureBits);
                    if (rc) ++captureDrops;
                }
            }
            native_tb710fu_audio_stats[9] = (int32_t)graph.step;
            native_tb710fu_audio_stats[10] = (int32_t)graph.last_status;
        }
    }
}

void Tb710fuAudioDevice::tickOnce()
{
    const uint64_t now = nowUs();
    IOLockLock(stateLock);
    native_tb710fu_audio_stats[1] = (int32_t)options.stage;
    if (link) {
        const uint32_t epoch = __atomic_load_n(&linkEpoch, __ATOMIC_ACQUIRE);
        if (!graph.gpr.sent) {
            graphLinkEpoch = epoch;
        } else if (epoch != graphLinkEpoch && graph.step != Tb710fuGraphFailed) {
            // The old DSP mapping may no longer exist. Keep its host buffer reserved.
            graph.waiting = 0;
            graph.step = Tb710fuGraphFailed;
            graph.last_error = Tb710fuAudioErrorLink;
            graph.failures++;
        }
        // Start command deadlines only when the remote GLINK channel can answer.
        uint64_t tickNow = now;
        if (graph.step != Tb710fuGraphFailed && linkReady()) serviceRing();
        if (graph.step != Tb710fuGraphFailed && linkReady() && !restStep()) {
            if (graphConfig.tdm.interface == 1u && graphConfig.tdm.ws_source == 1u &&
                !speakerClockToken && graph.step != Tb710fuGraphSpfProbe)
                requestSpeakerClock();
            if (options.enableCapture && !micClockSent && graph.step != Tb710fuGraphSpfProbe)
                requestMicClocks();
            (void)tb710fu_graph_timeout(&graph, tickNow);
            bool holdForMicHw = false;
            if (options.enableCapture && graph.step == Tb710fuGraphMicPrepare && !graph.waiting && !micHwInitDone) {
                if (micClockReady == 7u) {
                    initMicHardware();
                    tickNow = nowUs();
                } else {
                    holdForMicHw = true;
                }
            }
            if (!holdForMicHw)
                (void)tb710fu_graph_pump(&graph, tickNow);
        }
        if (graph.step == Tb710fuGraphFailed) {
            lastError = graph.last_error ? graph.last_error : Tb710fuAudioErrorGraph;
            native_tb710fu_audio_stats[15] = (int32_t)lastError;
            static uint32_t reportedStep = 0xffffffffu;
            if (reportedStep != graph.step) {
                reportedStep = graph.step;
                printf("TB710FU audio: graph failed err=0x%x status=0x%x timeouts=%u rx=%u foreign=%u rd=(%u,%u) wr=(%u,%u)\n",
                       lastError, graph.last_status, graph.timeouts, graph.gpr.received, graph.foreign,
                       graph.read_started, graph.read_done, graph.write_started, graph.write_done);
                if (graph.data_completion)
                    printf("TB710FU audio: outstanding PCM result=%d token=%u addr=0x%llx handle=0x%x bytes=%u\n",
                           graph.data_completion, graph.token, (unsigned long long)graph.data_address,
                           graph.handle, graph.data_bytes);
                tb710fu_audio_note("graph failed status=0x%x timeouts=%u\n", graph.last_status, graph.timeouts);
            }
        }
        native_tb710fu_audio_stats[6] = (int32_t)graph.gpr.sent;
        native_tb710fu_audio_stats[7] = (int32_t)graph.answers;
        native_tb710fu_audio_stats[8] = (int32_t)graph.timeouts;
        native_tb710fu_audio_stats[9] = (int32_t)graph.step;
        native_tb710fu_audio_stats[10] = (int32_t)graph.last_status;
        native_tb710fu_audio_stats[13] = (int32_t)graph.write_done;
        native_tb710fu_audio_stats[14] = (int32_t)graph.read_done;
        if (graph.step == Tb710fuGraphRunning)
            stage = graph.config.map_buffer ? Tb710fuAudioStreaming : Tb710fuAudioGraphOpen;
        if (stage == Tb710fuAudioStreaming && graph.step == Tb710fuGraphRunning) {
            enablePlaybackAmps(tickNow);
            // Fallback in case capture was enabled after graph start.
            if (options.enableCapture && (streamMask & 2u) && !micHwInitDone && micClockReady == 7u) {
                initMicHardware();
                tickNow = nowUs();
            }
            if (micHwOk) pumpCaptureReads(tickNow);
        }
    }
    /* Sampled outside the link branch so a dropped GLINK channel cannot hide the ring's state. */
    native_tb710fu_audio_client[13] = sharedHeader ? (int32_t)sharedHeader->produced : -1;
    native_tb710fu_audio_client[14] = sharedHeader ? (int32_t)sharedHeader->consumed : -1;
    native_tb710fu_audio_client[15] = (int32_t)streamMask;
    for (unsigned i = 0; i < sizeof(sharedHeader->reserved) / sizeof(sharedHeader->reserved[0]); ++i)
        native_tb710fu_audio_hal[i] = sharedHeader ? (int32_t)sharedHeader->reserved[i] : -1;
    native_tb710fu_audio_hal[7] = (int32_t)captureDrops;
    micReport[0] = micClockReady;
    micReport[1] = micHwOk;
    micReport[2] = graph.read_started;
    micReport[3] = sharedHeader ? __atomic_load_n(&sharedHeader->captured, __ATOMIC_ACQUIRE) : 0;
    micReport[4] = sharedHeader ? __atomic_load_n(&sharedHeader->fetched, __ATOMIC_ACQUIRE) : 0;
    IOLockUnlock(stateLock);
    native_tb710fu_audio_stats[0] = (int32_t)stage;
}

/* ------------------------------------ setup ---------------------------------- */

void tb710fu_audio_parse_options(Tb710fuAudioBootOptions *o)
{
    if (!o) return;
    memset(o, 0, sizeof *o);
    uint32_t value = 0;
    o->rate = 48000;
    /* Android's TDM-LPAIF-RX-SECONDARY: eight slots of 32 bits, of which the two parts take slots 0 and 1. */
    o->speakerBits = 32;
    o->speakerChannels = 2;
    o->captureBits = 16;
    o->captureChannels = 2;
    o->enableCapture = 1;        // audio-capture=0 keeps the microphones off
    o->capDb = 18;
    o->tdmInterface = 1;         // secondary: SECONDARY_TDM_RX_0
    o->tdmSd = 1;                // I2S_SD0 (1-based in AudioReach)
    o->tdmWs = 1;                // internal
    o->tdmParam = 1;
    o->gprDst = TB710FU_GPR_DOMAIN_ADSP;
    o->gprSrc = TB710FU_GPR_DOMAIN_APPS;
    strlcpy(o->acfPath, kAcfDefault, sizeof o->acfPath);
    if (!PE_parse_boot_argn("audio", &value, sizeof value)) return;   // default off
    o->stage = value > Tb710fuAudioStreaming ? Tb710fuAudioStreaming : value;
    if (PE_parse_boot_argn("audio-rate", &value, sizeof value) && value >= 8000 && value <= 192000) o->rate = value;
    if (PE_parse_boot_argn("audio-speaker-bits", &value, sizeof value) && (value == 16 || value == 32))
        o->speakerBits = value;
    if (PE_parse_boot_argn("audio-speaker-channels", &value, sizeof value) && value >= 1 && value <= 8)
        o->speakerChannels = value;
    if (PE_parse_boot_argn("audio-capture", &value, sizeof value)) o->enableCapture = value == 1;
    if (PE_parse_boot_argn("audio-capture-bits", &value, sizeof value) && (value == 16 || value == 32))
        o->captureBits = value;
    if (PE_parse_boot_argn("audio-capture-channels", &value, sizeof value) && (value == 1 || value == 2))
        o->captureChannels = value;
    if (PE_parse_boot_argn("audio-cap", &value, sizeof value) && value >= 6 && value <= 60) o->capDb = value;
    if (PE_parse_boot_argn("audio-amp-mute", &value, sizeof value)) o->ampMute = value ? 1 : 0;
    if (PE_parse_boot_argn("audio-amp-volume", &value, sizeof value)) o->ampVolume = value ? 1 : 0;
    if (PE_parse_boot_argn("audio-tdm-intf", &value, sizeof value)) o->tdmInterface = value;
    if (PE_parse_boot_argn("audio-tdm-sd", &value, sizeof value)) o->tdmSd = value;
    if (PE_parse_boot_argn("audio-tdm-ws", &value, sizeof value)) o->tdmWs = value;
    if (PE_parse_boot_argn("audio-tdm-param", &value, sizeof value)) o->tdmParam = value ? 1 : 0;
    if (PE_parse_boot_argn("audio-gpr-dst", &value, sizeof value)) o->gprDst = value;
    if (PE_parse_boot_argn("audio-gpr-src", &value, sizeof value)) o->gprSrc = value;
    if (PE_parse_boot_argn("audio-acf", o->acfPath, sizeof o->acfPath)) { /* keep the owner's path */ }
}

extern "C" void tb710fu_audio_report(void)
{
    printf("TB710FU audio: stage=%d/%d amps=%d/%d wr=%d err=%x gpr=%d/%d/%d step=%d st=%x i2c=%d/%d playback-done=%d text=%s\n",
           native_tb710fu_audio_stats[0], native_tb710fu_audio_stats[1],
           native_tb710fu_audio_stats[2], native_tb710fu_audio_stats[3],
           native_tb710fu_audio_stats[4], (unsigned)native_tb710fu_audio_stats[5],
           native_tb710fu_audio_stats[6], native_tb710fu_audio_stats[7], native_tb710fu_audio_stats[8],
           native_tb710fu_audio_stats[9], (unsigned)native_tb710fu_audio_stats[10],
           native_tb710fu_audio_stats[11], native_tb710fu_audio_stats[12],
           native_tb710fu_audio_stats[13], native_tb710fu_audio_text);
    /* What user space asked for. open/close/map-refused locate a HAL that never attached;
     * start/commit locate one that attached but was never driven; produced/consumed show whether
     * the ring moved at all. */
    printf("TB710FU audio-client: open=%d close=%d died=%d attached=%d map=%d/%d status=%d start=%d stop=%d "
           "commit=%d/%d volume=%d mute=%d text=%d unsup=%d produced=%d consumed=%d streams=%d owner=%s\n",
           native_tb710fu_audio_client[0], native_tb710fu_audio_client[1],
           native_tb710fu_audio_client[16], native_tb710fu_audio_client[17],
           native_tb710fu_audio_client[2], native_tb710fu_audio_client[3],
           native_tb710fu_audio_client[4], native_tb710fu_audio_client[5],
           native_tb710fu_audio_client[6], native_tb710fu_audio_client[7],
           native_tb710fu_audio_client[8], native_tb710fu_audio_client[9],
           native_tb710fu_audio_client[10], native_tb710fu_audio_client[11],
           native_tb710fu_audio_client[12], native_tb710fu_audio_client[13],
           native_tb710fu_audio_client[14], native_tb710fu_audio_client[15],
           native_tb710fu_audio_owner);
    /* The plugin's view of CoreAudio, sampled from the reserved words of the shared header by
     * tickOnce. An all-zero row means the bundle never reached a property query; a refused count
     * with a selector names the query that made CoreAudio drop the device. */
    printf("TB710FU audio-hal: has=%d size=%d data=%d startio=%d stopio=%d refused=%d last=0x%x\n",
           native_tb710fu_audio_hal[0], native_tb710fu_audio_hal[1],
           native_tb710fu_audio_hal[2], native_tb710fu_audio_hal[3],
           native_tb710fu_audio_hal[4], native_tb710fu_audio_hal[5],
           (unsigned)native_tb710fu_audio_hal[6]);
    printf("TB710FU audio-mic: clocks=0x%x hw=%u submitted=%u done=%u captured=%u fetched=%u drops=%u\n",
           micReport[0], micReport[1], micReport[2], (unsigned)native_tb710fu_audio_stats[14],
           micReport[3], micReport[4], (unsigned)native_tb710fu_audio_hal[7]);
}

bool Tb710fuAudioDevice::setup()
{
    IOLock *lock = IOLockAlloc();
    if (!lock) return false;
    stateLock = lock;
    stage = Tb710fuAudioOff;
    tb710fu_audio_parse_options(&options);
    native_tb710fu_audio_stats[1] = (int32_t)options.stage;
    if (!options.stage) {
        printf("TB710FU audio: not requested (add audio=1..4)\n");
        return false;
    }
    printf("TB710FU audio: stage=%u spk=%uch/%ubit@%u tdm if=%u sd=%u ws=%u cap=%uch/%ubit amp-mute=%u amp-volume=%u\n",
           options.stage, options.speakerChannels, options.speakerBits, options.rate, options.tdmInterface, options.tdmSd,
           options.tdmWs, options.captureChannels, options.captureBits, options.ampMute, options.ampVolume);
    ringLock = IOSimpleLockAlloc();
    loop = IOWorkLoop::workLoop();
    tick = IOTimerEventSource::timerEventSource(this, &Tb710fuAudioDevice::onTick);
    if (!ringLock || !loop || !tick || loop->addEventSource(tick) != kIOReturnSuccess) return false;
    if (!bringUpI2c()) return false;
    if (!bringUpAmps()) return false;
    if (options.stage == Tb710fuAudioGraphOpen && !startGraph(false)) return false;
    native_tb710fu_audio_stats[0] = (int32_t)stage;
    {
        // Is IOAudioFamily in this kernel? A name lookup, not a symbol: this archive stays free of
        // the family's link symbols either way, and a HAL plugin can read the answer from status.
        const OSSymbol *name = OSSymbol::withCString("IOAudioDevice");
        if (name) {
            ioAudioFamily = OSMetaClass::getMetaClassWithName(name) != nullptr;
            name->release();
        }
        printf("TB710FU audio: IOAudioFamily device class %s; serving through IOService + IOUserClient\n",
               ioAudioFamily ? "present" : "absent");
    }
    OSNumber *magic = OSNumber::withNumber((unsigned long long)TB710FU_AUDIO_ABI_MAGIC, 32);
    if (magic) { setProperty(TB710FU_AUDIO_PROPERTY, magic); magic->release(); }
    OSNumber *stageNumber = OSNumber::withNumber((unsigned long long)stage, 32);
    if (stageNumber) { setProperty("tb710fu-audio-stage", stageNumber); stageNumber->release(); }
    OSString *format = OSString::withCString(options.enableCapture
        ? "speaker TDM secondary; diagnostic TX3 capture graph"
        : "speaker TDM secondary");
    if (format) { setProperty("tb710fu-audio-format", format); format->release(); }
    tb710fu_audio_note("stage %u up\n", stage);
    return true;
}
