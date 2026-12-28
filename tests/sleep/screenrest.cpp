// SPDX-License-Identifier: BSD-2-Clause-Patent
// Tb321fuScreenRest.h against a pretended display: clang++ -std=c++17 -Wall -Wextra -o /tmp/screenrest screenrest.cpp && /tmp/screenrest
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>
static uint32_t rd(uint32_t), gccRd(uint32_t);
static void wr(uint32_t, uint32_t), gccWr(uint32_t, uint32_t), wait(uint32_t);
#include "../../package/power/Tb321fuScreenRest.h"
using namespace screen_rest;

static std::map<uint32_t, uint32_t> reg;
static uint32_t gcc[64], page[16];
static std::vector<std::string> sent;
static unsigned illegal;
static uint64_t us;
static uint32_t stuckAt;                 // this register's states no longer follow
static bool on(uint32_t branch) { return reg[kCc + branch] & 1; }
static bool power() { return !(reg[kCc + 0x9000] & 1); }
// What Linux reads of this chip's MDP (dpu_10_0_sm8650.h, dpu_kms_mdp_snapshot; +0x1000 as there): a word outside stops the real one.
static bool published(uint32_t at)
{
    static const uint32_t range[][2] = {{0x0, 0x380}, {0x3a8, 0x494}, {0x16000, 0x17000}, {0x4000, 0x4344}, {0x4a00, 0x4aa0}, {0x5a00, 0x5b00}, {0x6000, 0x6344}, {0x6a00, 0x6aa0},
        {0x7a00, 0x7b00}, {0x44000, 0x44400}, {0x45000, 0x45400}, {0x690e0, 0x69100}, {0x6a0e0, 0x6a100}, {0x4e000, 0x4e008}, {0x80000, 0x80008}, {0x80100, 0x8019c}, {0x80200, 0x8029c},
        {0x80f00, 0x80f10}, {0x80f80, 0x80f90}, {0x35000, 0x35300}, {0x36000, 0x36300}, {0x15000, 0x16000}, {0x54000, 0x55800}, {0x56000, 0x57800}};
    if (at < kMdp || (at >= 0x94000 && at < 0x98000) || (at >= kVbif && at < kVbif + 0x1074)) return true;
    for (const auto &r : range) if (at - kMdp >= r[0] && at - kMdp < r[1]) return true;
    return false;
}
static void legal(uint32_t at, char how)
{
    if (at >= kCc) return;
    if (!published(at) && illegal++ < 5) printf("  not published %c %05x in %s\n", how, at, gStep);
    const bool ok = power() && on(0x80a4) && (on(0x800c) || (at >= 0x94000 && at < 0x98000) || at < 0x1000 || (at >= kVbif && at < kVbif + 0x2000));
    if (!ok && illegal++ < 5) printf("  illegal %c %05x in %s\n", how, at, gStep);
}
static bool isBranch(uint32_t o) { return (o >= 0x8004 && o <= 0x80a4) || (o >= 0xa004 && o <= 0xa020) || (o >= 0xc004 && o <= 0xc00c) || o == 0xe054 || o == 0xe074; }
static bool isSource(uint32_t o) { for (uint32_t s : {0x80a8, 0x80c0, 0x80d8, 0x80f0, 0x8108, 0x8124, 0x8140, 0x8158, 0x82e8}) if (o == s) return true; return false; }
static uint32_t rd(uint32_t at)
{
    legal(at, 'r');
    uint32_t v = reg[at];
    const uint32_t o = at - kCc;
    if (stuckAt == at) return v ^ (at >= kCc && isBranch(o) ? kStopped : 0);
    if (at >= kCc) {
        if (o == 0xa020 && reg[kCc + 0xb000] & 1) return v | kStopped;      // on, but its domain is off: it never runs
        if (isBranch(o)) return v & 1 ? v & ~kStopped : v | kStopped;
        if (isSource(o)) return v & 2 ? v & ~kStopped : v;
        if (o == 0x9004 || o == 0xb004) return reg[at - 4] & 1 ? 1u << 15 : 1u << 16;
        if (o == 0 || o == 0x1000) return reg[at + 4] & 1 ? v | kLocked : v & ~kLocked;
        return v;
    }
    for (int i = 0; i < 2; ++i) {
        if (at == kPhy[i] + 0x140) return reg[kPhy[i] + 0x1ac] & 1;
        if (at == kPhy[i] + kPll + 0x1b0) return reg[kPhy[i] + 0x3c] & 1;
        if (at == kIntf[i] + 0x26c) return reg[kIntf[i]] & 1;
        if (at == kDsi[i] + kInterrupts && (reg[kDsi[i] + kControlWord] & 3) == 3) return v | kFrameDone;
    }
    if (at == kVbif + 0x20c) return reg[kVbif + 0x208] & 1;
    return v;
}
static void wr(uint32_t at, uint32_t v)
{
    legal(at, 'w');
    const uint32_t o = at - kCc;
    if (at >= kCc) {
        if (isSource(o)) v &= ~1u;
        if ((o == 0x9000) && (v & 1) && !(reg[at] & 1)) for (auto &r : reg) if (r.first < kCc) r.second = r.first == kDsi[0] + kInterrupts || r.first == kDsi[1] + kInterrupts ? kMasks : 0;
        reg[at] = v;
        return;
    }
    for (int i = 0; i < 2; ++i) {
        if (at == kDsi[i] + kInterrupts) { reg[at] = (v & kMasks) | (reg[at] & ~kMasks & ~v); return; }
        if (at == kDsi[i] + kGo) {
            const uint32_t c = reg[kDsi[i] + kControlWord], n = reg[kDsi[i] + kDmaBytes];
            const bool lane = on(0x8038 + 4 * i) && on(0x8028 + 8 * i) && (reg[kPhy[i] + 0x24] & 0x7f) == 0x7f;
            if ((c & 5) == 5 && lane && reg[kDsi[i] + kDmaAt] == gPacketAt && (reg[kDsi[i] + kDmaControl] >> 26 & 5) == 5) {
                char t[64]; snprintf(t, sizeof t, "%d %s %08x %08x", i, c & 2 ? "video" : "quiet", page[0], n > 4 ? page[1] : 0);
                sent.push_back(t); reg[kDsi[i] + kInterrupts] |= kDone;
            }
            return;
        }
    }
    if (at == kCtl + 0x18 || at == kCtl + 0x100 || at == kCtl + 0x104 || at == kCtl + 0x110) return;      // taken by the hardware
    reg[at] = v;
}
static uint32_t gccRd(uint32_t at) { return gcc[at / 4]; }
static void gccWr(uint32_t at, uint32_t v) { gcc[at / 4] = v; }
static void wait(uint32_t n) { us += n; }

static void fresh(unsigned seed)
{
    std::mt19937 any(seed);
    reg.clear(); sent.clear(); illegal = 0; us = 0; stuckAt = 0;
    for (const Block &b : kBlocks) for (uint32_t i = 0; i < b.words; ++i) reg[b.at + 4 * i] = b.kind == kLink ? any() & 0xff : any();
    for (auto &r : reg) if (r.first >= kCc && isBranch(r.first - kCc)) r.second = 0;
    for (uint32_t b : {0x8004, 0x8008, 0x800c, 0x8024, 0x8028, 0x802c, 0x8030, 0x8034, 0x8038, 0x803c, 0x80a4, 0xa020, 0xc004, 0xc008, 0xc00c, 0xe054, 0xe074}) reg[kCc + b] = 1;
    for (uint32_t s : {0x80a8, 0x80c0, 0x80d8, 0x80f0, 0x8108, 0x8124, 0x8140, 0x8158, 0x82e8}) { reg[kCc + s] = 0; reg[kCc + s + 4] = 0x105; }
    reg[kCc + 0x9000] = kStopped | 1u << 11 | 2; reg[kCc + 0xb000] = 1;
    reg[kCc] = kNotReset | kOutput; reg[kCc + 4] = 1; reg[kCc + 0x18] = 7; reg[kCc + 0x1000] = kNotReset; reg[kCc + 0x1004] = 0;
    for (int i = 0; i < 2; ++i) {
        reg[kPhy[i] + 0x24] = 0x7f; reg[kPhy[i] + 0x1ac] = 1; reg[kPhy[i] + 0x3c] = i == 0; reg[kPhy[i] + 0x14] = i ? 0x34 : 0x31; reg[kPhy[i] + 0x1c] = 1; reg[kPhy[i] + 0x128] = 0;
        reg[kDsi[i] + kControlWord] = 0x1f7 & ~kCommands; reg[kDsi[i] + kHostClock] = 0x23f; reg[kDsi[i] + kInterrupts] = 0; reg[kDsi[i] + kReset] = 0; reg[kDsi[i] + 0x12c] = 0; reg[kDsi[i] + 0x15c] = 0;
        reg[kIntf[i]] = 1;
    }
    reg[kVbif + 0x208] = 0; reg[kCtl + 0xf4] = 6; reg[kCtl + 0xe8] = 3; reg[kCtl + 0xe4] = 0;
    gcc[3] = 1; memset(page, 0, sizeof page); gLevel = 0;
}
// The tablet's own words, from `screentest.sh look` ("block+offset: eight words", zero lines are left out).
static bool live(const char *file)
{
    FILE *f = fopen(file, "r");
    if (!f) return false;
    for (const Block &b : kBlocks) for (uint32_t i = 0; i < b.words; ++i) reg[b.at + 4 * i] = 0;
    char line[256], name[32];
    unsigned seen = 0, lines = 0;
    while (fgets(line, sizeof line, f)) {
        uint32_t at, v[8];
        if (sscanf(line, "%31[^+]+%x: %x %x %x %x %x %x %x %x", name, &at, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7) != 10) continue;
        ++lines;
        const bool second = !strcmp(name, "mdss") && seen++;
        unsigned nth = 0;
        for (const Block &b : kBlocks) if (!strcmp(b.name, name) && (strcmp(name, "mdss") || nth++ == unsigned(second)))
            for (unsigned k = 0; k < 8 && at / 4 + k < b.words; ++k) reg[b.at + at + 4 * k] = v[k];
    }
    fclose(f);
    return lines > 100;
}
int main(int argc, char **argv)
{
    static uint32_t words[kWords];
    gWas = words; gPacket = page; gPacketAt = 0xd7bff000;
    printf("%u words\n", kWords);
    int bad = 0;
    for (uint32_t keep = 16; keep < 128; keep += 16) {               // the search's variants of the last step
        fresh(keep);
        gKeep = keep;
        const bool d = down(3), off = !power(), u = up();
        printf("variant %u: down %d, power %s, up %d, illegal %u\n", keep, d, off ? "off" : "on", u, illegal);
        bad += !d || !u || illegal || off != !(keep & 16);
    }
    gKeep = 0;
    for (uint32_t level = 1; level <= 3; ++level) {
        fresh(level);
        const auto before = reg;
        const bool d = down(level);
        const uint64_t downUs = us;
        const bool off = !power();
        const uint32_t downStores = gStores;
        us = 0;
        const bool u = up();
        unsigned differ = 0;
        std::map<std::string, unsigned> where;
        for (const Block &b : kBlocks) for (uint32_t i = 0; i < b.words; ++i) if (reg[b.at + 4 * i] != before.at(b.at + 4 * i)) { ++differ; ++where[b.name]; if (b.kind == kClock || (level < 3 && b.kind == kHost)) printf("   %s+%x was %x is %x\n", b.name, 4 * i, before.at(b.at + 4 * i), reg[b.at + 4 * i]); }
        printf("level %u: down %d (%llu us, %u stores), power %s, up %d (%llu us), %s %s, %zu packets, illegal %u, %u words differ:", level, d, downUs, downStores, off ? "off" : "on", u, us, gFailed, gStep, sent.size(), illegal, differ);
        for (const auto &w : where) printf(" %s %u", w.first.c_str(), w.second);
        printf("\n");
        bad += !d || !u || illegal || off != (level == 3) || sent.size() != 48;
        if (level == 1) for (size_t i = 0; i < sent.size(); i += 2) printf("  %s\n", sent[i].c_str());
    }
    if (argc > 1) for (uint32_t level = 1; level <= 3; ++level) {
        fresh(1);
        if (!live(argv[1])) { printf("no words in %s\n", argv[1]); return 1; }
        gcc[3] = 0x00200001;
        const auto before = reg;
        const bool d = down(level), off = !power(), u = up();
        printf("the tablet's words, level %u: down %d, power %s, up %d, %s (%x = %x), illegal %u; not as before:\n", level, d, off ? "off" : "on", u, gFailed, gFailedAt, gFailedWord, illegal);
        bad += !d || !u || illegal || off != (level == 3);
        for (const Block &b : kBlocks) for (uint32_t i = 0; i < b.words; ++i) if (reg[b.at + 4 * i] != before.at(b.at + 4 * i)) printf("  %s+%x: %x, was %x\n", b.name, 4 * i, reg[b.at + 4 * i], before.at(b.at + 4 * i));
    }
    // One part that does not answer, on the way down or on the way up: nothing out of reach is touched, and an answer comes.
    const struct { const char *name; uint32_t at; } part[] = {{"mdp clock", kCc + 0x800c}, {"pixel clock", kCc + 0x8004}, {"mdp source", kCc + 0x80d8}, {"domain", kCc + 0x9004},
        {"display PLL", kCc}, {"reference", kPhy[1] + 0x140}, {"link PLL", kPhy[0] + kPll + 0x1b0}, {"feed", kIntf[1] + 0x26c}, {"bus clock", kCc + 0x80a4}};
    for (const auto &p : part) for (int late = 0; late < 2; ++late) {
        fresh(9);
        if (!late) stuckAt = p.at;
        const bool d = down(3);
        const unsigned level = gLevel;
        if (late) stuckAt = p.at;
        const bool u = !gLevel || up();
        printf("stuck %-12s %s: down %d level %u, up %d level %u, illegal %u, %s (%x = %x), feeds %u %u\n", p.name, late ? "up  " : "down", d, level, u, gLevel, illegal, gFailed, gFailedAt, gFailedWord, reg[kIntf[0]] & 1, reg[kIntf[1]] & 1);
        bad += illegal != 0;
    }
    return bad ? printf("FAIL\n"), 1 : (printf("PASS\n"), 0);
}
