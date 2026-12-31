#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Host boundary tests for the actual clock/GPU wake producers and UFS pool.
Usage: python3 tests/extras/wake-coalescing-test.py --ufs-layout /path/to/ShengUfs/RootTransportLayout.h
The UFS header is materialized from the board's patch series, not rewritten.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CXX = os.environ.get("CXX", "clang++")
def function(text, signature):
    start = text.index(signature)
    opening = text.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]

def compile_run(folder, name, source):
    cpp = folder / (name + ".cpp")
    binary = folder / name
    cpp.write_text(source)
    subprocess.run([CXX, "-std=c++17", "-O1", "-g", "-pthread", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all", str(cpp), "-o", str(binary)], check=True)
    return subprocess.run([str(binary)]).returncode

clock = (ROOT / "package/power/Tb321fuClocks.cpp").read_text()
gpu = (ROOT / "package/gpu/Gpu.cpp").read_text()
prefix = r"""
#include <cassert>
#include <cstdint>
#include <thread>
#include <vector>
#include <atomic>
static volatile uint32_t gKick = 0;
static char gEvent, curveEvent;
struct State { volatile uint32_t armed = 0, kicked = 0; } curve;
static std::atomic<unsigned> cpuWakes{0}, gpuWakes{0};
static thread_local int held = 0;
void _disable_preemption() { ++held; }
void _enable_preemption() { assert(held-- == 1); }
void thread_wakeup(void *event) { assert(held == 1);  if(event == &gEvent) ++cpuWakes; else if(event == &curveEvent) ++gpuWakes; else assert(false); }
"""
cpu_main = r"""
int main() {
    for(unsigned round=0;round<64;round++) {
        std::vector<std::thread> writers;
        for(unsigned j=0;j<4;j++) writers.emplace_back([]{for(unsigned k=0;k<32;k++) kick();});
        for(auto &t:writers)t.join();
        assert(cpuWakes.load()==round+1 && __atomic_exchange_n(&gKick,0,__ATOMIC_SEQ_CST)==1);
        assert(!__atomic_load_n(&gKick,__ATOMIC_SEQ_CST));
    }
}
"""
gpu_main = r"""
int main() {
    for(unsigned round=0;round<64;round++) {
        __atomic_store_n(&curve.armed,0,__ATOMIC_SEQ_CST);
        curveWake(); assert(!__atomic_load_n(&curve.kicked,__ATOMIC_SEQ_CST));
        assert(gpuWakes.load()==round);
        __atomic_store_n(&curve.armed,1,__ATOMIC_SEQ_CST);
        std::vector<std::thread> writers;
        for(unsigned j=0;j<4;j++)writers.emplace_back([j]{for(unsigned k=0;k<32;k++) (j&1?curveWake:curveKick)();});
        for(auto &t:writers)t.join();
        assert(gpuWakes.load()==round+1 && __atomic_exchange_n(&curve.kicked,0,__ATOMIC_SEQ_CST)==1);
    }
    // An administrative kick must work while unarmed.
    __atomic_store_n(&curve.armed,0,__ATOMIC_SEQ_CST);
    curveKick(); assert(gpuWakes.load()==65 && __atomic_exchange_n(&curve.kicked,0,__ATOMIC_SEQ_CST)==1);
}
"""
ufs_main = r"""
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <atomic>
using IOReturn=uint32_t;
constexpr IOReturn kIOReturnSuccess=0,kIOReturnBadArgument=1,kIOReturnIOError=2,kIOReturnNotReady=3;
#include "RootTransportLayout.h"
static constexpr uint32_t kUfsFatalStatus=0x71880;
static void putBe32(uint8_t* p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(24-8*i));}
static uint32_t loadBe32(const uint8_t* p){return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];}
#include "UfsSlots.h"
struct Port{
    std::mutex pool; std::condition_variable_any event;
    std::atomic<unsigned> sleepers{0}, wakes{0};
    void lock(){pool.lock();} void unlock(){pool.unlock();}
    void sleep(){++sleepers; event.wait(pool); --sleepers;}
    void wakeAll(){++wakes;event.notify_all();}
    void failed(uint32_t,uint64_t,uint32_t,bool){}
    bool stop(){return true;}
    void wake(unsigned){}
};
int main(int argc,char** argv){
    UfsSlots<Port> u;
    if(argc!=2 || argv[1][0]=='i'){
        for(unsigned i=0;i<1024;++i){
            const int s=u.take(0,i,1,false,true);assert(s>=0);u.give(s);
        }
        assert(u.port.wakes.load()==0);
    }else{
        for(unsigned r=0;r<64;++r){
            const int s=u.take(0,100,8,true,true);assert(s>=0);
            std::atomic<int> got{-3};
            std::thread waiter([&]{got=u.take(0,100,1,false,true);});
            const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(2);
            while(!u.port.sleepers.load() && std::chrono::steady_clock::now()<end) std::this_thread::yield();
            assert(u.port.sleepers.load()==1);
            // A nonconflicting slot can be used while the overlap waiter sleeps.
            const auto t=u.take(0,200,1,false,false);assert(t>=0);u.give(t);
            u.give(s); waiter.join(); assert(got.load()>=0);
            u.give(static_cast<unsigned>(got.load()));
        }
        // Quarantine must wake blocked callers; the old stop-before-return semantics are preserved.
        const int a=u.take(0,100,8,true,true);assert(a>=0);
        std::atomic<int> q{-3};std::thread waiter([&]{q=u.take(0,100,1,false,true);});
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        while(!u.port.sleepers.load() && std::chrono::steady_clock::now()<end) std::this_thread::yield();
        assert(u.port.sleepers.load()==1);u.quarantine(kUfsWhyAnswer,a);waiter.join();assert(q.load()==-2);
    }
}
"""
def main():
    ap=argparse.ArgumentParser()
    ap.add_argument("--ufs-layout",type=Path,required=True,help="RootTransportLayout.h from the pinned ShengUfs revision")
    args=ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="wake-coalesce-") as tmp:
        folder=Path(tmp)
        codes=[]
        codes.append(compile_run(folder,"cpu",prefix+function(clock,"void kick()")+cpu_main))
        codes.append(compile_run(folder,"gpu",prefix+function(gpu,"static void curveKick(void)")+function(gpu,"static void curveWake(void)")+gpu_main))
        for line in (ROOT/"patches/ufs/series").read_text().splitlines():
            name=line.strip()
            if name and not name.startswith("#"):
                p=ROOT/"patches/ufs"/name
                if "diff --git a/UfsSlots.h b/UfsSlots.h" in p.read_text():
                    subprocess.run(["git","apply","--include=UfsSlots.h",str(p)],cwd=folder,check=True)
        (folder/"RootTransportLayout.h").write_bytes(args.ufs_layout.read_bytes())
        codes.append(compile_run(folder,"ufs",ufs_main))
        codes.append(subprocess.run([str(folder/"ufs"),"wait"]).returncode)
        print("CPU, GPU, UFS no-wait, UFS waiter/quarantine status:",codes)
        return 0 if codes==[0,0,0,0] else 1
if __name__=="__main__":
    raise SystemExit(main())
