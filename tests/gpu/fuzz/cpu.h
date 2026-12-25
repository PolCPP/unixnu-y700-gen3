// cpu.h - enough of Metal's language to run gen.py's kernels on a processor, as the referee between two GPUs.
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>
#include <barrier>
#include <atomic>
#include <algorithm>
typedef unsigned uint; typedef unsigned short ushort; typedef unsigned char uchar; typedef _Float16 half;
#define V(t) typedef t t##2 __attribute__((ext_vector_type(2))); typedef t t##3 __attribute__((ext_vector_type(3))); typedef t t##4 __attribute__((ext_vector_type(4)));
V(int) V(uint) V(short) V(ushort) V(char) V(uchar) V(float) V(half)
typedef int bool2_ __attribute__((ext_vector_type(2)));
#define device
#define constant const
#define threadgroup
template<class T> struct TI { typedef T E; static constexpr int n = 1; };
#define W(t) template<> struct TI<t##2>{typedef t E;static constexpr int n=2;}; template<> struct TI<t##3>{typedef t E;static constexpr int n=3;}; template<> struct TI<t##4>{typedef t E;static constexpr int n=4;};
W(int) W(uint) W(short) W(ushort) W(char) W(uchar) W(float) W(half)
template<class T> using E_ = typename TI<T>::E;
template<class T> static E_<T> at(T v, int k) { if constexpr (TI<T>::n == 1) return v; else return v[k]; }
template<class T, class... A> static T mk(A... a) { T r; int k = 0; auto put = [&](auto x) { typedef decltype(x) X; if constexpr (TI<X>::n == 1) r[k++] = (E_<T>)x; else for (int j = 0; j < TI<X>::n; j++) r[k++] = (E_<T>)x[j]; };
  (put(a), ...); if (sizeof...(A) == 1 && k == 1) for (; k < TI<T>::n; k++) r[k] = r[0]; return r; }
template<class T, class F> static T each(F f) { T r; if constexpr (TI<T>::n == 1) r = (T)f(0); else for (int k = 0; k < TI<T>::n; k++) r[k] = (E_<T>)f(k); return r; }
#define BI (int)(8 * sizeof(E_<T>))
#define MASK (BI == 32 ? 0xffffffffu : (1u << (BI & 31)) - 1)
#define EL(v) ((uint)(at(v, k)) & MASK)
namespace m {
template<class T> static T min(T a, T b) { return each<T>([&](int k) { return at(b,k) < at(a,k) ? at(b,k) : at(a,k); }); }
template<class T> static T max(T a, T b) { return each<T>([&](int k) { return at(a,k) < at(b,k) ? at(b,k) : at(a,k); }); }
template<class T, class A, class B> static T clamp(T a, A b, B c) { return min(max(a, (T)b), (T)c); }
template<class T, class C> static T select(T a, T b, C c) { return each<T>([&](int k) { return at(c,k) ? at(b,k) : at(a,k); }); }
template<class T> static T popcount(T a) { return each<T>([&](int k) { return __builtin_popcount(EL(a)); }); }
template<class T> static T clz(T a) { return each<T>([&](int k) { uint x = EL(a); return x ? __builtin_clz(x) - (32 - BI) : BI; }); }
template<class T> static T ctz(T a) { return each<T>([&](int k) { uint x = EL(a); return x ? __builtin_ctz(x) : BI; }); }
template<class T> static T reverse_bits(T a) { return each<T>([&](int k) { return __builtin_bitreverse32(EL(a)) >> (32 - BI); }); }
template<class T> static T extract_bits(T a, uint o, uint n) { return each<T>([&](int k) { typedef E_<T> E; if (!n) return (E)0; uint x = EL(a) >> o << (32 - n); return (E)(E(-1) < E(0) ? (int)x >> (32 - n) : (int)(x >> (32 - n))); }); }
template<class T> static T rotate(T a, T b) { return each<T>([&](int k) { uint s = EL(b) % BI, x = EL(a); return s ? (x << s | x >> (BI - s)) : x; }); }
#define LL(f) return each<T>([&](int k) { long long x = at(a,k), y = at(b,k); long long lo = E_<T>(-1) < E_<T>(0) ? -(1ll << (BI - 1)) : 0, hi = lo ? -lo - 1 : (1ll << BI) - 1; (void)lo; (void)hi; return (E_<T>)(f); })
template<class T> static T addsat(T a, T b) { LL(std::clamp(x + y, lo, hi)); }
template<class T> static T subsat(T a, T b) { LL(std::clamp(x - y, lo, hi)); }
template<class T> struct UN { typedef T U; };
#define UU(a, b) template<> struct UN<a>{typedef b U;}; template<> struct UN<a##2>{typedef b##2 U;}; template<> struct UN<a##3>{typedef b##3 U;}; template<> struct UN<a##4>{typedef b##4 U;};
UU(int,uint) UU(short,ushort) UU(char,uchar)
template<class T> static T absdiff(T a, T b) { LL(x > y ? x - y : y - x); } // Metal returns the unsigned type: gen.py casts it back
template<class T> static T hadd(T a, T b) { LL((x + y) >> 1); }
template<class T> static T rhadd(T a, T b) { LL((x + y + 1) >> 1); }
template<class T> static T mulhi(T a, T b) { LL((lo ? (x * y) >> BI : (long long)(((unsigned long long)x * (unsigned long long)y) >> BI))); }
template<class T> static T abs(T a) { return each<T>([&](int k) { return at(a,k) < 0 ? -at(a,k) : at(a,k); }); }
template<class T> static T floor(T a) { return each<T>([&](int k) { return ::floorf(at(a,k)); }); }
template<class T> static T ceil(T a) { return each<T>([&](int k) { return ::ceilf(at(a,k)); }); }
template<class T> static T rint(T a) { return each<T>([&](int k) { return ::rintf(at(a,k)); }); }
template<class T> static T trunc(T a) { return each<T>([&](int k) { return ::truncf(at(a,k)); }); }
template<class T> static bool any(T a) { for (int k = 0; k < TI<T>::n; k++) if (at(a,k)) return true; return false; }
template<class T> static bool all(T a) { for (int k = 0; k < TI<T>::n; k++) if (!at(a,k)) return false; return true; }
template<class T, class A> static T as_type(A a) { T r; static_assert(sizeof r == sizeof a); memcpy(&r, &a, sizeof r); return r; }
}
template<class T, class A> static T cv(A a) { return (T)a; }
struct pu2 { uchar v[2]; operator uchar2() const { return mk<uchar2>(v[0], v[1]); } }; struct pu4 { uchar v[4]; operator uchar4() const { return mk<uchar4>(v[0], v[1], v[2], v[3]); } };
template<class T> static uint Qv(T x) { uint z = 0; if constexpr (TI<T>::n == 1) return (uint)(int)x; else for (int k = 0; k < TI<T>::n; k++) z = (z << 7 | z >> 25) ^ (uint)(int)x[k]; return z; }
enum { memory_order_relaxed }; typedef std::atomic<uint> atomic_uint;
static void atomic_fetch_add_explicit(atomic_uint *a, uint v, int) { *a += v; } static void atomic_fetch_xor_explicit(atomic_uint *a, uint v, int) { *a ^= v; }
static void atomic_fetch_max_explicit(atomic_uint *a, uint v, int) { uint o = *a; while (o < v && !a->compare_exchange_weak(o, v)); } static void atomic_fetch_min_explicit(atomic_uint *a, uint v, int) { uint o = *a; while (o > v && !a->compare_exchange_weak(o, v)); }
static thread_local std::barrier<> *BAR;
enum { N = 1024 };
#define ARGS uint *O, const uint *X, const short *H, const uchar *C, uchar *O8, ushort *O16, atomic_uint *A
template<class F> static void groups(bool bar, F f) { if (!bar) { for (int i = 0; i < N; i++) f(i, i & 63); return; }
  for (int g = 0; g < N / 64; g++) { std::barrier<> b(64); std::vector<std::thread> t; for (int l = 0; l < 64; l++) t.emplace_back([&, l] { BAR = &b; f(g * 64 + l, l); }); for (auto &x : t) x.join(); } }
typedef unsigned long ulong;
template<class T, class A, class B> static float fmaf_(T a, A b, B c) { return __builtin_fmaf(a, b, c); }
struct packed_uchar3 { uchar v[3]; packed_uchar3() {} packed_uchar3(uchar3 a) { v[0] = a.x; v[1] = a.y; v[2] = a.z; } };
static void atomic_store_explicit(atomic_uint *a, uint v, int) { *a = v; } static uint atomic_load_explicit(atomic_uint *a, int) { return *a; }
static uint fetch_add(atomic_uint *a, uint v) { return a->fetch_add(v); }
