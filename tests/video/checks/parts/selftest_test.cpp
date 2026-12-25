// SPDX-License-Identifier: BSD-2-Clause-Patent
// The driver's level 4 against a decoder that is made up here but gives the real pictures (ffmpeg's, from the clips' files), in the
// layouts the VPU uses: does it say "right" for right pictures, and never for wrong, missing, swapped or flagged ones?
#include "../../package/video/Tb321fuVideoTest.cpp"
#include <cassert>
#include <deque>
#include <string>
#include <thread>
#include <mutex>
#include <vector>
task_t kernel_task;
int tb321fu_video_codecs, tb321fu_video_verbose;

enum Fault { None, OneByte, LastRow, Chroma, Missing, Swapped, Flagged, FirstIsLate, Hidden, Silent, Dies, NoOpen, Depth };
static Fault gFault;
static unsigned gFaultClip;
static std::vector<std::vector<uint8_t>> gPictures;   // of each clip, one after another

struct Fake {
    std::mutex mu;
    uint32_t id = 0;
    unsigned clip = 0;
    bool open = false, input = false, output = false;
    void (*tap)(void *, const uint8_t *, uint32_t) = nullptr;
    std::deque<V4l2Buffer> in, out;
    std::vector<IOMemoryDescriptor *> outMemory = std::vector<IOMemoryDescriptor *>(64);
    unsigned given = 0, units = 0, held = 0;
    bool stop = false, announced = false, ended = false, hiddenSent = false;
    uint32_t stride = 0, rows = 0;
} gFake;
static unsigned gOpens, gCloses;

static void event(uint32_t kind, const void *payload, uint32_t n) {
    uint8_t e[8 + sizeof(V4l2Buffer)];
    memcpy(e, &kind, 4); memcpy(e + 4, &gFake.id, 4); memcpy(e + 8, payload, n);
    gFake.tap(nullptr, e, 8 + n);
}
static void run() {   // the lock held
    Fake &f = gFake;
    const Tb321fuVideoClip &c = kTb321fuVideoClips[f.clip];
    const Fault fault = f.clip == gFaultClip ? gFault : None;
    if (!f.input) return;
    if (!f.announced && !f.in.empty()) { f.announced = true; const uint32_t change = SourceChange; event(KindEvent, &change, 4); }
    if (!f.output || fault == Silent) return;
    if (fault == Dies && f.given == 5) { event(KindError, &f.id, 4); return; }
    while (!f.in.empty()) { event(KindBuffer, &f.in.front(), sizeof(V4l2Buffer)); f.in.pop_front(); ++f.units; }
    while (!f.out.empty()) {
        V4l2Buffer b = f.out.front();
        const unsigned total = c.pictures - (fault == Missing);
        if (fault == Hidden && !f.hiddenSent && f.units > 2) {   // a picture not shown: empty, no error
            f.hiddenSent = true; f.out.pop_front(); b.plane.bytesused = 0; b.flags = 0; event(KindBuffer, &b, sizeof b); continue;
        }
        const bool can = f.given < total && (f.given + 2 < f.units || f.units == c.units);
        if (!can && !(f.given == total && f.stop && !f.ended)) return;
        f.out.pop_front();
        b.plane.bytesused = 0; b.flags = 0;
        if (f.given == total) { f.ended = true; b.flags = FlagLast; event(KindBuffer, &b, sizeof b); const uint32_t eos = Eos; event(KindEvent, &eos, 4); return; }
        unsigned which = f.given++;
        if (fault == Swapped && (which == 7 || which == 8)) which = 15 - which;
        uint8_t *to = f.outMemory[b.index]->backing;
        const uint32_t row = c.width * (1 + c.tenBit);
        const uint8_t *from = gPictures[f.clip].data() + size_t(which) * row * c.height * 3 / 2;
        memset(to, 0xee, b.plane.length);   // whatever lies outside the picture must not count
        for (uint32_t y = 0; y < c.height; ++y) memcpy(to + size_t(y) * f.stride, from + size_t(y) * row, row);
        for (uint32_t y = 0; y < c.height / 2; ++y) memcpy(to + size_t(f.rows + y) * f.stride, from + size_t(c.height + y) * row, row);
        if (which == 9 && fault == OneByte) to[f.stride * 100 + 33] ^= 1;
        if (which == 9 && fault == LastRow) to[f.stride * (c.height - 1) + row - 1] ^= 1;
        if (which == 9 && fault == Chroma) to[f.stride * (f.rows + c.height / 2 - 1) + row - 1] ^= 1;
        b.plane.bytesused = f.stride * f.rows * 3 / 2;
        if (which == 9 && fault == Flagged) b.flags = FlagError;
        event(KindBuffer, &b, sizeof b);
    }
}
int iris_media_open(unsigned, uint32_t *session) {
    std::lock_guard<std::mutex> lock(gFake.mu);
    static unsigned serial;
    assert(!gFake.open);
    const unsigned clip = serial++ % Clips;
    if (gFault == NoOpen && clip == gFaultClip) return 5;
    gFake.~Fake(); new (&gFake) Fake();
    gFake.mu.lock();
    gFake.id = 1000 + serial; gFake.open = true; gFake.clip = clip; ++gOpens;
    *session = gFake.id;
    return 0;
}
int iris_media_close(unsigned, uint32_t session) { std::lock_guard<std::mutex> lock(gFake.mu); assert(session == gFake.id); gFake.open = false; ++gCloses; return 0; }
void iris_media_tap(unsigned, uint32_t session, void (*sink)(void *, const uint8_t *, uint32_t), void *) { assert(session == gFake.id); gFake.tap = sink; }
int iris_media_ioctl(unsigned, uint32_t session, uint32_t code, void *payload, uint32_t, uint32_t) {
    std::lock_guard<std::mutex> lock(gFake.mu);
    Fake &f = gFake;
    const Tb321fuVideoClip &c = kTb321fuVideoClips[f.clip];
    assert(session == f.id && f.open);
    uint32_t *word = static_cast<uint32_t *>(payload);
    switch (code) {
    case SFmt: { auto *v = static_cast<V4l2Format *>(payload); assert(v->type == Output && v->pixelformat == c.fourcc && v->width == c.width); return 0; }
    case GFmt: {
        auto *v = static_cast<V4l2Format *>(payload);
        const bool ten = c.tenBit != (gFault == Depth && f.clip == gFaultClip);
        f.stride = (c.width * (1 + ten) + 255) & ~255u; f.rows = (c.height + 31) & ~31u;
        v->pixelformat = ten ? 0x30313050 : 0x3231564e; v->width = c.width; v->height = f.rows;
        v->planes[0].bytesperline = f.stride; v->planes[0].sizeimage = (f.stride * f.rows * 3 / 2 + 4095) & ~4095u;
        return 0; }
    case Reqbufs: return 0;
    case Querybuf: { auto *b = static_cast<V4l2Buffer *>(payload); b->plane.length = b->type == Output ? 65536 : (f.stride * f.rows * 3 / 2 + 4095) & ~4095u; return 0; }
    case Streamon: (*word == Output ? f.input : f.output) = true; run(); return 0;
    case Streamoff: (*word == Output ? f.input : f.output) = false; return 0;
    case GCtrl: word[1] = 6; return 0;
    case DecoderCmd: f.stop = true; run(); return 0;
    }
    return 22;
}
int iris_media_qbuf(unsigned, uint32_t session, void *payload, IOMemoryDescriptor *memory) {
    std::lock_guard<std::mutex> lock(gFake.mu);
    Fake &f = gFake;
    const Tb321fuVideoClip &c = kTb321fuVideoClips[f.clip];
    V4l2Buffer b;
    memcpy(&b, payload, sizeof b);
    assert(session == f.id && b.index < 64);
    if (b.type == Output) {
        const unsigned unit = unsigned(b.sec) - 1;
        uint32_t at = 0;
        for (unsigned i = 0; i < unit; ++i) at += c.sizes[i];
        assert(unit < c.units && b.plane.bytesused == c.sizes[unit] && !memcmp(memory->backing, c.bytes + at, c.sizes[unit]));   // all of it, in order
        f.in.push_back(b);
    } else { f.outMemory[b.index] = memory; f.out.push_back(b); }
    run();
    return 0;
}

int main(int, char **argv) {
    for (const auto &c : kTb321fuVideoClips) {
        FILE *f = fopen((std::string(argv[1]) + "/" + c.name + ".raw").c_str(), "rb");
        assert(f);
        std::vector<uint8_t> all(size_t(c.width) * c.height * 3 / 2 * (1 + c.tenBit) * c.pictures);
        assert(fread(all.data(), 1, all.size(), f) == all.size());
        fclose(f);
        gPictures.push_back(std::move(all));
    }
    char text[256], report[512];
    assert(!tb321fu_video_selftest(text, sizeof text) && tb321fu_video_passed == 15);
    tb321fu_video_selftest_report(report, sizeof report);
    assert(!strstr(report, "WRONG"));
    fputs(report, stdout);
    const auto codecOf = [](unsigned i) { return int(kTb321fuVideoClips[i].codec); };
    unsigned tried = 0;
    for (int fault = OneByte; fault <= Depth; ++fault) for (gFaultClip = 0; gFaultClip < Clips; gFaultClip += fault >= Silent ? 4 : 1) {
        if (fault == Hidden && codecOf(gFaultClip) < 4) continue;
        gFault = Fault(fault);
        const int wrong = tb321fu_video_selftest(text, sizeof text), codec = codecOf(gFaultClip);
        ++tried;
        if (fault == Hidden || fault == FirstIsLate) { assert(!wrong && tb321fu_video_passed == 15); continue; }
        if (wrong != (codec < 4) || tb321fu_video_passed != (15 & ~codec)) { printf("fault %d clip %u: %d %d %s\n", fault, gFaultClip, wrong, tb321fu_video_passed, text); return 1; }
    }
    assert(gOpens == gCloses);
    printf("selftest: right pictures pass, %u ways of wrong ones do not, everything closed again: ok\n", tried);
}
