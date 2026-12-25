// n.c - the measurements of speed.c for Android, without any C library (none is on this Mac): n FILE. Threads by clone with a shared page.
typedef unsigned long u64; typedef long i64; typedef unsigned u32; typedef unsigned char u8;
static inline i64 sc(i64 n,i64 a,i64 b,i64 c,i64 d,i64 e,i64 f){register i64 x8 __asm__("x8")=n;register i64 x0 __asm__("x0")=a;register i64 x1 __asm__("x1")=b;register i64 x2 __asm__("x2")=c;register i64 x3 __asm__("x3")=d;register i64 x4 __asm__("x4")=e;register i64 x5 __asm__("x5")=f;__asm__ volatile("svc #0":"+r"(x0):"r"(x8),"r"(x1),"r"(x2),"r"(x3),"r"(x4),"r"(x5):"memory","cc");return x0;}
void *memcpy(void*d,const void*s,u64 n){u8*a=d;const u8*b=s;for(;n>=64;n-=64,a+=64,b+=64)__asm__ volatile("ldp q0,q1,[%1]\n\tldp q2,q3,[%1,#32]\n\tstp q0,q1,[%0]\n\tstp q2,q3,[%0,#32]"::"r"(a),"r"(b):"v0","v1","v2","v3","memory");while(n--)*a++=*b++;return d;}
void *memset(void*d,int c,u64 n){u8*a=d;while(n--){*a++=c;__asm__ volatile("":::"memory");}return d;}
static double now(void){i64 t[2];sc(113,1,(i64)t,0,0,0,0);return t[0]+t[1]/1e9;}
static void out(const char*s){u64 n=0;while(s[n])n++;sc(64,1,(i64)s,n,0,0,0);}
static void num(double v,int dec){char b[32];int i=31;b[i]=0;u64 m=dec?100:1;u64 x=(u64)(v*m+0.5);if(dec){b[--i]='0'+x%10;x/=10;b[--i]='0'+x%10;x/=10;b[--i]='.';}do{b[--i]='0'+x%10;x/=10;}while(x);out(b+i);}
static void line(const char*n,double v,int dec,const char*u){out(n);num(v,dec);out(u);out("\n");}
static void*map(u64 n){return(void*)sc(222,0,n,3,0x22,-1,0);}
static const char*path;static volatile u64*shared;enum{BS=8<<20};static const u64 SIZE=1ul<<30;
static int op(int fl){return sc(56,-100,(i64)path,fl,0600,0,0);}
static void work_rnd(int i){int fd=op(0200000);u8*b=map(4096);u64 s=i*7919+88172645463325252ul,n=0;double t=now();while(now()-t<2){s^=s<<13;s^=s>>7;s^=s<<17;if(sc(67,fd,(i64)b,4096,(s%(SIZE/4096))*4096,0,0)!=4096)break;n++;}shared[i]=n/2;}
static void work_copy(int i){u64 n=64<<20;u8*a=map(n),*b=map(n);for(u64 k=0;k<n;k+=4096){a[k]=1;b[k]=2;}double t=now();u64 d=0;while(now()-t<1.5){memcpy(a,b,n);d+=n;}shared[i]=d/(now()-t)/1e6;}
static double run(int q,void(*f)(int)){i64 pid[32];for(int i=0;i<q;i++){shared[i]=0;pid[i]=sc(220,17,0,0,0,0,0);if(!pid[i]){f(i);sc(94,0,0,0,0,0,0);}}for(int i=0;i<q;i++)sc(260,pid[i],0,0,0,0,0);double s=0;for(int i=0;i<q;i++)s+=shared[i];return s;}
__attribute__((used))static void go(u64*sp){path=(const char*)sp[2];shared=(u64*)sc(222,0,4096,3,0x21,-1,0);u8*b=map(BS);u64 s=88172645463325252ul;for(u64 i=0;i<BS;i+=8){s^=s<<13;s^=s>>7;s^=s<<17;*(u64*)(b+i)=s;}
  int fd=op(0200000|0102|01000);if(fd<0){out("open failed\n");sc(94,1,0,0,0,0,0);}double t=now();for(u64 o=0;o<SIZE;o+=BS)if(sc(68,fd,(i64)b,BS,o,0,0)!=BS){out("write failed\n");sc(94,1,0,0,0,0,0);}sc(82,fd,0,0,0,0,0);line("storage write  ",SIZE/(now()-t)/1e6,0," MB/s");
  t=now();for(u64 o=0;o<SIZE;o+=BS)sc(67,fd,(i64)b,BS,o,0,0);line("storage read   ",SIZE/(now()-t)/1e6,0," MB/s");
  t=now();for(int k=0;k<100;k++){sc(68,fd,(i64)b,4096,k*4096,0,0);sc(82,fd,0,0,0,0,0);}line("fsync          ",(now()-t)*10,1," ms each");
  line("random 4K x1   ",run(1,work_rnd),0," reads/s");line("random 4K x4   ",run(4,work_rnd),0," reads/s");line("random 4K x16  ",run(16,work_rnd),0," reads/s");sc(35,-100,(i64)path,0,0,0,0);
  line("memory copy x1 ",run(1,work_copy)/1e3,1," GB/s");line("memory copy x8 ",run(8,work_copy)/1e3,1," GB/s");
  u32 N=1<<21;u32*w=map(N*64ul),*o=map(N*4ul);for(u32 i=0;i<N;i++)o[i]=i;for(u32 i=N-1;i;i--){s^=s<<13;s^=s>>7;s^=s<<17;u32 j=(s>>20)%i,x=o[i];o[i]=o[j];o[j]=x;}for(u32 i=0;i<N;i++)w[o[i]*16ul]=o[(i+1)%N];
  u32 x=0;t=now();for(int i=0;i<4000000;i++)x=w[x*16ul];shared[40]=x;line("memory delay   ",(now()-t)/4e6*1e9,0," ns");sc(94,0,0,0,0,0,0);}
__attribute__((naked,used))void _start(void){__asm__("mov x0,sp\n\tand sp,x0,#-16\n\tb go");}
