#!/usr/bin/env python3
# mkcancel.py - makes vthost_cancel.cpp from tests/iris/vthost_host.cpp: a guest as macOS 27.3 is at an invalidate. One lock around every call into the
# driver, a queue of its own for what the driver asks (Dbuf, Demt), answers taken at once; the answer to a dinv ends the queue's use.
import pathlib
s = (pathlib.Path(__file__).parent / 'tests/iris/vthost_host.cpp').read_text()
def r(a, b):
    global s
    assert s.count(a) == 1, (s.count(a), a); s = s.replace(a, b)
r('struct GuestHarness {\n', '''#include <atomic>
#include <deque>
#include <set>
#include <thread>
static std::mutex gSend, gTarget, gQueueMu; static std::condition_variable gQueueCv; static std::deque<std::vector<uint8_t>> gQueue;
static std::set<int64_t> gOut; static bool gLive = false; static std::atomic<bool> gModel{false}; static std::atomic<int> gLate{0};
struct GuestHarness {
''')
r('        Header h;\n        CHECK(header(bytes, size, h));\n        GuestMsg gm;', '''        Header h;
        CHECK(header(bytes, size, h));
        if (gModel && !(h.flags & FlagReply)) {
            { std::lock_guard<std::mutex> lk(gQueueMu); gQueue.emplace_back(bytes, bytes + size); }
            gQueueCv.notify_one(); return true;
        }
        if (gModel && h.type == cc("dinv")) { std::lock_guard<std::mutex> lk(gTarget); gLive = false; }
        GuestMsg gm;''')
r('    GuestMsg waitReply(uint32_t type, uint64_t req) {', '''    void queueThread() {
        for (;;) {
            std::vector<uint8_t> m;
            { std::unique_lock<std::mutex> lk(gQueueMu); gQueueCv.wait(lk, [] { return !gQueue.empty(); }); m = std::move(gQueue.front()); gQueue.pop_front(); }
            if (m.empty()) return;
            usleep(3000);
            Header h; header(m.data(), uint32_t(m.size()), h);
            uint8_t b[160]; Writer w(b, sizeof b); uint32_t sid = 0;
            w.header(h.type, FlagGuestReply, h.uuid, h.request); w.s32(cc(",err"), 0);
            if (h.type == cc("Dbuf")) {
                { std::lock_guard<std::mutex> lk(mu); sid = nextPoolSurfaceId++; createSurface(sid, poolFormat, poolWidth, poolHeight, false); }
                uint8_t u[16] = {}; put32(u, sid); w.uuid(cc(",uui"), u);
            } else if (h.type == cc("Demt")) {
                Param p; CHECK(param(m.data(), uint32_t(m.size()), cc(",frm"), p)); int64_t f = 0; for (int i = 0; i < 8; ++i) f = f << 8 | p.value[i];
                std::lock_guard<std::mutex> lk(gTarget);
                if (gLive) CHECK(gOut.erase(f) == 1); else ++gLate;
            }
            std::lock_guard<std::mutex> lk(gSend);
            vt_host_message(host, b, w.size(), sid ? &sid : nullptr, sid ? 1u : 0u);
        }
    }

    GuestMsg waitReply(uint32_t type, uint64_t req) {''')
r('static struct qcom_iris_core gCore;\n', 'static struct qcom_iris_core gCore;\nstatic std::atomic<int> gTake{-1};   // pictures the chip still gives, -1 all\n')
r('            FwBuf ib = fw.pendingInputs.front();\n            fw.pendingInputs.erase(fw.pendingInputs.begin());\n            FwBuf ob = fw.freeOutputs.front();\n            fw.freeOutputs.erase(fw.freeOutputs.begin());\n            uint8_t *dst = iovaToCpu(ob.addr);\n            if (dst && ob.size >= 64) {',
  '            if (!gTake) break;\n            if (gTake > 0) --gTake;\n            FwBuf ib = fw.pendingInputs.front();\n            fw.pendingInputs.erase(fw.pendingInputs.begin());\n            FwBuf ob = fw.freeOutputs.front();\n            fw.freeOutputs.erase(fw.freeOutputs.begin());\n            uint8_t *dst = iovaToCpu(ob.addr);\n            if (dst && ob.size >= 64) {')
r('    /* dfin, dinv, -dec */\n    {\n        const uint64_t rFin', '''    static int round = 0;
    if (getenv("CANCEL")) {
        { std::lock_guard<std::mutex> lk(gTarget); gLive = true; gOut.clear(); }
        gLate = 0; gModel = true; gTake = round % 4; std::thread q([&] { g.queueThread(); });
        const int given = 1 + round % 6, pause = (round * 7) % 12; ++round;
        for (int i = 0; i < given; ++i) { { std::lock_guard<std::mutex> lk(gTarget); gOut.insert(10 + i); } std::lock_guard<std::mutex> lk(gSend); sendRaw(10 + i, frame2); }
        usleep(pause * 1000);
        const auto t = std::chrono::steady_clock::now(); uint64_t rInv;
        { std::lock_guard<std::mutex> lk(gSend); rInv = g.sendSimple(cc("dinv"), uuid); }
        g.waitReply(cc("dinv"), rInv);
        const int ms = int(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
        size_t left; { std::lock_guard<std::mutex> lk(gTarget); left = gOut.size(); }
        { std::lock_guard<std::mutex> lk(gSend); g.waitReply(cc("dfin"), g.sendSimple(cc("dfin"), uuid)); g.sendSimple(cc("-dec"), uuid); }
        { std::lock_guard<std::mutex> lk(gQueueMu); gQueue.emplace_back(); } gQueueCv.notify_one(); q.join(); gModel = false; gTake = -1;
        printf("cancel %2d: %d given, chip gave %d, dinv after %2d ms, answered in %3d ms, %zu waited for for ever, %d late\\n", round, given, (round - 1) % 4, pause, ms, left, gLate.load());
        fflush(stdout); CHECK(left == 0 && ms < 1000); destroyAllSurfaces(); return;
    }
    /* dfin, dinv, -dec */
    {
        const uint64_t rFin''')
r('    /* dfrm frame 1 & frame 2 (async) */\n    auto sendDfrm = [&](int64_t fid, const std::vector<uint8_t> &sdat) {', '''    auto sendRaw = [&](int64_t fid, const std::vector<uint8_t> &sdat) {
        auto sbuf = makeSampleBuf(sdat.data(), uint32_t(sdat.size())); std::vector<uint8_t> msg(48, 0); const uint64_t req = g.nextReq++;
        put32(msg.data(), 48); put32(msg.data() + 4, cc("vtpv")); put32(msg.data() + 8, cc("dfrm")); put32(msg.data() + 12, FlagRequest);
        memcpy(msg.data() + 16, uuid, 16); put64(msg.data() + 32, req); uint8_t fb[8]; put64(fb, uint64_t(fid)); uint8_t fl[4]; put32(fl, 1);
        appendRawPara(msg, cc(",frm"), cc("=s64"), fb, 8); appendRawPara(msg, cc(",dfl"), cc("=s32"), fl, 4);
        appendRawPara(msg, cc(",sbf"), cc("=sbf"), sbuf.data(), uint32_t(sbuf.size()));
        CHECK(vt_host_message(g.host, msg.data(), uint32_t(msg.size()), nullptr, 0) == 0);
    };
    /* dfrm frame 1 & frame 2 (async) */
    auto sendDfrm = [&](int64_t fid, const std::vector<uint8_t> &sdat) {''')
i = s.index('        testVtDecode(g, cc("avc1"), 1920, 1080, false, cc("avcC"), avcc, idr, nonIdr, false);')
s = s[:i] + '        if (getenv("CANCEL")) { for (int k = 0; k < 24; ++k) testVtDecode(g, cc("avc1"), 1920, 1080, false, cc("avcC"), avcc, idr, nonIdr, false); printf("cancel: ok\\n"); fflush(stdout); _exit(0); }\n' + s[i:]
(pathlib.Path(__file__).parent / 'vthost_cancel.cpp').write_text(s)
