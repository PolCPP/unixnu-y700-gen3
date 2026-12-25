// speed.c - storage, memory and processor speed in about 20 s. Usage: speed FILE  (writes and deletes a 1 GiB test file)
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <pthread/qos.h>
static double now(void){return clock_gettime_nsec_np(CLOCK_UPTIME_RAW)/1e9;}
static const char *path; static uint64_t size=1ull<<30;
static void *rnd(void *a){int fd=open(path,O_RDONLY);fcntl(fd,F_NOCACHE,1);void*b=valloc(4096);unsigned s=(unsigned)(uintptr_t)a*7919+1;long n=0;double t=now();
  while(now()-t<2){pread(fd,b,4096,(off_t)(((uint64_t)rand_r(&s)<<8)%(size/4096))*4096);n++;}close(fd);return(void*)n;}
static void *spin(void *a){uint64_t x=(uintptr_t)a+88172645463325252ull,n=0;double t=now();while(now()-t<1.5){for(int i=0;i<200000;i++){x^=x<<13;x^=x>>7;x^=x<<17;}n+=200000;}
  volatile uint64_t k=x;(void)k;return(void*)(uintptr_t)(n/1500000);}
struct mc{char*a,*b;size_t n;double bw;};
static void *copy(void *v){struct mc*m=v;double t=now();uint64_t d=0;while(now()-t<1.5){memcpy(m->a,m->b,m->n);d+=m->n;}m->bw=d/(now()-t)/1e9;return 0;}
int main(int c,char**v){path=v[1];size_t bs=8<<20;char*b=valloc(bs);arc4random_buf(b,bs);
  int fd=open(path,O_RDWR|O_CREAT|O_TRUNC,0600);if(fd<0){perror("open");return 1;}fcntl(fd,F_NOCACHE,1);
  double t=now();for(uint64_t o=0;o<size;o+=bs)if(pwrite(fd,b,bs,o)!=(ssize_t)bs){perror("write");return 1;}fcntl(fd,F_FULLFSYNC);printf("storage write  %6.0f MB/s\n",size/(now()-t)/1e6);
  t=now();for(uint64_t o=0;o<size;o+=bs)pread(fd,b,bs,o);printf("storage read   %6.0f MB/s\n",size/(now()-t)/1e6);
  t=now();int k=0;for(;k<200&&now()-t<3;k++){pwrite(fd,b,4096,(off_t)k*4096);fsync(fd);}printf("small fsync    %6.2f ms each\n",(now()-t)/k*1e3);
  t=now();for(k=0;k<30;k++){pwrite(fd,b,4096,(off_t)k*4096);fcntl(fd,F_FULLFSYNC);}printf("full fsync     %6.2f ms each\n",(now()-t)/k*1e3);close(fd);
  for(int q=1;q<=16;q*=4){pthread_t p[16];long s=0;void*r;for(int i=0;i<q;i++)pthread_create(p+i,0,rnd,(void*)(uintptr_t)i);for(int i=0;i<q;i++){pthread_join(p[i],&r);s+=(long)r;}printf("random 4K x%-2d  %6ld reads/s\n",q,s/2);}
  unlink(path);
  int nc=(int)sysconf(_SC_NPROCESSORS_ONLN);
  for(int q=1;q<=nc;q=q==1?nc:nc+1){pthread_t p[32];struct mc m[32];for(int i=0;i<q;i++){m[i].n=64<<20;m[i].a=valloc(m[i].n);m[i].b=valloc(m[i].n);memset(m[i].a,1,m[i].n);memset(m[i].b,2,m[i].n);}
    for(int i=0;i<q;i++)pthread_create(p+i,0,copy,m+i);double s=0;for(int i=0;i<q;i++){pthread_join(p[i],0);s+=m[i].bw;free(m[i].a);free(m[i].b);}printf("memory copy x%d %6.1f GB/s\n",q,s);}
  for(int q=1;q<=nc;q=q==1?nc:nc+1){pthread_t p[32];void*r;uint64_t s=0;printf("processor x%d  ",q);for(int i=0;i<q;i++)pthread_create(p+i,0,spin,(void*)(uintptr_t)i);for(int i=0;i<q;i++){pthread_join(p[i],&r);s+=(uintptr_t)r;printf(" %lu",(unsigned long)(uintptr_t)r);}printf("  sum %llu\n",s);}
  enum{N=1<<21};uint32_t*w=malloc(N*64);uint32_t*o=malloc(N*4);for(uint32_t i=0;i<N;i++)o[i]=i;for(uint32_t i=N-1;i;i--){uint32_t j=arc4random_uniform(i),x=o[i];o[i]=o[j];o[j]=x;}
  for(uint32_t i=0;i<N;i++)w[o[i]*16ull]=o[(i+1)%N];uint32_t x=0;t=now();for(int i=0;i<4000000;i++)x=w[x*16ull];printf("memory delay   %6.0f ns (%u)\n",(now()-t)/4e6*1e9,x&1);return 0;}
