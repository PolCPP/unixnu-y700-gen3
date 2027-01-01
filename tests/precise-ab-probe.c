// SPDX-License-Identifier: BSD-2-Clause-Patent
/* PR11 diagnostic: identical binary on both accounting kernel builds.
 * No configuration writes. All times use the same monotonic tick source.
 * CPU load ticks are system-wide, process rusage is only this process.
 */
#include <errno.h>
#include <inttypes.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/host_info.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

enum { BATCHES=15, CALLS=100000, WARMUP=5000 };
static mach_port_t host;
static mach_timebase_info_data_t tb;

static void fail(const char *stage) {
    fprintf(stderr, "%s: %s\n", stage, strerror(errno));
    exit(1);
}
static void snapshot(host_cpu_load_info_data_t *cpu, struct rusage *ru) {
    mach_msg_type_number_t count=HOST_CPU_LOAD_INFO_COUNT;
    kern_return_t k=host_statistics(host, HOST_CPU_LOAD_INFO, (host_info_t)cpu, &count);
    if (k != KERN_SUCCESS || count != HOST_CPU_LOAD_INFO_COUNT) {
        fprintf(stderr, "HOST_CPU_LOAD_INFO ret=%d count=%u\n", (int)k, count);
        exit(1);
    }
    if (getrusage(RUSAGE_SELF,ru) != 0) fail("getrusage");
}
static int64_t us(struct timeval t) { return (int64_t)t.tv_sec*1000000+t.tv_usec; }
static uint32_t delta(uint32_t a,uint32_t b) { return b-a; }
static void report(const char *kind,int idx,uint64_t dt,
                   const host_cpu_load_info_data_t *a,const host_cpu_load_info_data_t *b,
                   const struct rusage *ra,const struct rusage *rb) {
    printf("%s,%d,%.3Lf,%.3Lf,"
           "%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ","
           "%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ","
           "%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 ","
           "%" PRId64 ",%" PRId64 "\n", kind,idx,
           (long double)dt*tb.numer/tb.denom,
           (long double)dt*tb.numer/tb.denom/(strcmp(kind,"batch")==0?CALLS:BATCHES*CALLS),
           a->cpu_ticks[CPU_STATE_USER],a->cpu_ticks[CPU_STATE_SYSTEM],a->cpu_ticks[CPU_STATE_IDLE],a->cpu_ticks[CPU_STATE_NICE],
           b->cpu_ticks[CPU_STATE_USER],b->cpu_ticks[CPU_STATE_SYSTEM],b->cpu_ticks[CPU_STATE_IDLE],b->cpu_ticks[CPU_STATE_NICE],
           delta(a->cpu_ticks[CPU_STATE_USER],b->cpu_ticks[CPU_STATE_USER]),
           delta(a->cpu_ticks[CPU_STATE_SYSTEM],b->cpu_ticks[CPU_STATE_SYSTEM]),
           delta(a->cpu_ticks[CPU_STATE_IDLE],b->cpu_ticks[CPU_STATE_IDLE]),
           delta(a->cpu_ticks[CPU_STATE_NICE],b->cpu_ticks[CPU_STATE_NICE]),
           us(rb->ru_utime)-us(ra->ru_utime),us(rb->ru_stime)-us(ra->ru_stime));
}
static void real_calls(unsigned n, pid_t expect) {
    for (unsigned i=0;i<n;i++) {
        /* Force entry through the syscall() stub rather than libc getpid's path. */
        long result=syscall(SYS_getpid);
        if (result != (long)expect) { fprintf(stderr,"getpid syscall mismatch: %ld != %d\n",result,expect); exit(1); }
    }
}
int main(void) {
    int precise=-1;size_t n=sizeof(precise);
    if (sysctlbyname("kern.precise_user_kernel_time",&precise,&n,NULL,0)!=0 || n!=sizeof(precise)) fail("precise sysctl");
    struct timeval boot; n=sizeof(boot);
    if (sysctlbyname("kern.boottime",&boot,&n,NULL,0)!=0 || n!=sizeof(boot)) fail("boottime");
    host=mach_host_self();
    if (mach_timebase_info(&tb)!=KERN_SUCCESS || !tb.numer || !tb.denom) { fputs("invalid mach timebase\n",stderr);return 1; }
    pid_t expect=getpid();
    printf("# precise=%d boot_seconds=%lld boot_usec=%d batches=%d calls=%d warmup=%d timebase=%u/%u pause_ns=80000000\n",
           precise,(long long)boot.tv_sec,(int)boot.tv_usec,BATCHES,CALLS,WARMUP,tb.numer,tb.denom);
    puts("kind,index,elapsed_active_ns,active_ns_per_call,user_before,system_before,idle_before,nice_before,user_after,system_after,idle_after,nice_after,user_delta,system_delta,idle_delta,nice_delta,process_user_us,process_system_us");
    real_calls(WARMUP,expect);
    host_cpu_load_info_data_t overall_a,overall_b,a,b;
    struct rusage overall_ra,overall_rb,ra,rb;
    uint64_t all=0;
    snapshot(&overall_a,&overall_ra);
    for(int i=0;i<BATCHES;i++){
        snapshot(&a,&ra);
        uint64_t start=mach_absolute_time();
        real_calls(CALLS,expect);
        uint64_t end=mach_absolute_time();
        if (end<start) { fputs("clock went backwards\n",stderr);return 1; }
        snapshot(&b,&rb); all+=end-start;
        report("batch",i,end-start,&a,&b,&ra,&rb);
        fflush(stdout);
        if(i+1<BATCHES) {
            struct timespec pause={0,80000000};
            while(nanosleep(&pause,&pause)!=0){if(errno!=EINTR)fail("nanosleep");}
        }
    }
    snapshot(&overall_b,&overall_rb);
    /* Overall tick and rusage deltas include inter-batch pauses and snapshot/printing overhead;
       overall elapsed/active ns counts only the sum of the 15 call loops. */
    report("overall",-1,all,&overall_a,&overall_b,&overall_ra,&overall_rb);
    mach_port_deallocate(mach_task_self(),host);
    return 0;
}
