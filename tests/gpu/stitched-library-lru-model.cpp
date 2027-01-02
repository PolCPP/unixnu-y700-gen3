// SPDX-License-Identifier: GPL-2.0-or-later
// Host policy/lifetime model. Uses standard containers, not Foundation runtime.
#include <algorithm>
#include <cassert>
#include <atomic>
#include <list>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>
#include <iostream>
#include <cstdint>
static thread_local bool inside=false;
static std::atomic<unsigned> destroyedInLock{0};
struct Lib { int key; explicit Lib(int k):key(k){} ~Lib(){if(inside)destroyedInLock++;}};
struct Guard { std::unique_lock<std::mutex> m; explicit Guard(std::mutex& mu):m(mu){assert(!inside);inside=true;}~Guard(){inside=false;} };
struct Cache {
 std::mutex mu;
 std::unordered_map<int,std::shared_ptr<Lib>> dict;
 std::list<int> order;
 bool lru;
 explicit Cache(bool x):lru(x){}
 void touch(int k){order.remove(k);order.push_back(k);}
 std::shared_ptr<Lib> get(int k){Guard g(mu);auto i=dict.find(k);if(i==dict.end())return {};if(lru)touch(k);return i->second;}
 void publish(int k,std::shared_ptr<Lib> val) {
  // compiler failure cannot publish a nil result.
  if(!val)return;
  std::shared_ptr<Lib> drop;
  {Guard g(mu);
   if(!lru){if(dict.size()>=64)dict.clear();dict[k]=val;return;}
   auto existing=dict.find(k);
   if(existing!=dict.end()){drop=existing->second;}
   else if(dict.size()>=64){assert(!order.empty());int victim=order.front();auto it=dict.find(victim);assert(it!=dict.end());drop=it->second;dict.erase(it);order.pop_front();}
   dict[k]=val;touch(k);assert(dict.size()<=64 && dict.size()==order.size());}
  drop.reset(); // must not release resources under cache lock
 }
 void clear(){std::unordered_map<int,std::shared_ptr<Lib>> drop;{Guard g(mu);dict.swap(drop);order.clear();}}
 size_t size(){Guard g(mu);return dict.size();}
 void check(){Guard g(mu);if(lru){assert(dict.size()==order.size());assert(dict.size()<=64);for(auto k:order)assert(dict.count(k)==1);}}
};
int main(int argc,char**argv){
 bool lru=argc<2;
 // A replay of the old 64 keys after publishing key 64 at full capacity.
 // This counts logical hits/misses in the host model, not runtime GPU hits.
 { Cache replay(lru);
   for(int i=0;i<64;i++) replay.publish(i,std::make_shared<Lib>(i));
   assert(replay.get(0));
   replay.publish(64,std::make_shared<Lib>(64));
   unsigned hits=0;
   for(int i=0;i<64;i++) if(replay.get(i)) ++hits;
   std::cout<<"capacity replay: hits="<<hits<<" misses="<<(64-hits)<<std::endl;
   assert(hits==(lru?63u:0u));
 }
 destroyedInLock.store(0);
 Cache c(lru);
 for(int i=0;i<64;i++)c.publish(i,std::make_shared<Lib>(i));
 auto kept=c.get(0);assert(kept);auto weak=std::weak_ptr<Lib>(kept);
 c.publish(0,std::make_shared<Lib>(0)); // existing key at full: preserve unrelated
 if(c.size()!=64||!c.get(2)){std::cerr<<"full existing key cleared unrelated cached libraries\n";return 1;}
 c.publish(64,std::make_shared<Lib>(64)); // recency: 1 evicted, 0 remains
 assert(c.size()==64 && c.get(0) && c.get(2) && !c.get(1));
 assert(!weak.expired());kept.reset();assert(weak.expired()); // caller's retained old lib valid until release
 c.publish(100,nullptr);assert(!c.get(100)&&c.size()==64);
 c.clear();assert(c.size()==0);c.check(); // memory pressure
 for(int i=0;i<64;i++)c.publish(i,std::make_shared<Lib>(i));
 c.clear();assert(c.size()==0);c.check(); // explicit unload
 // Concurrent requests, hits, duplicate publication, occasional full resets.
 std::vector<std::thread> workers;
 for(unsigned w=0;w<8;w++)workers.emplace_back([&,w]{
  uint32_t rng=w+19;for(int j=0;j<20000;j++){rng=rng*1664525u+1013904223u;int k=(rng>>16)&127;
   if((rng&1023)==0)c.clear();else if(rng&1)c.publish(k,std::make_shared<Lib>(k));else {auto p=c.get(k);if(p)assert(p->key==k);}
   if((j&1023)==0)c.check();
  }
 });
 for(auto &w:workers)w.join();
 c.check();c.clear();assert(c.size()==0);assert(destroyedInLock.load()==0);
 std::cout<<"64-capacity, duplicate, recency, held-old lifetime, failure, pressure/unload and 160000 concurrent operations PASS; release-under-lock="<<destroyedInLock.load()<<"\n";
}
