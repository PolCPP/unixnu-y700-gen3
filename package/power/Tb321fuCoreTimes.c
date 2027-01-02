// SPDX-License-Identifier: BSD-2-Clause-Patent
// What the clock drivers need from inside the scheduler, built with the kernel's own C record like Tasks.c.
#include <arm/cpu_data_internal.h>
#include <kern/processor.h>
#include <kern/recount.h>
#include <kern/sched_prim.h>
#include <kern/thread.h>
#include <machine/machine_routines.h>

uint64_t tb321fu_core_idle(int cpu);
int tb321fu_core_bind(int cpu);
uint32_t tb321fu_threads_wanting(void);

/* The time a core has rested so far (mach_absolute_time's unit), up to now also while it rests. */
uint64_t
tb321fu_core_idle(int cpu)
{
	processor_t processor = cpu >= 0 && cpu <= ml_get_max_cpu_number() ? cpu_to_processor(cpu) : PROCESSOR_NULL;
	if (processor == PROCESSOR_NULL) {
		return 0;
	}
	struct recount_usage usage = {};
	uint64_t idle = 0;
	recount_processor_usage(&processor->pr_recount, &usage, &idle);
	return idle;
}

/* How many threads run or want to, on all cores together. The storage's wait asks it (patches/ufs/0008). */
uint32_t
tb321fu_threads_wanting(void)
{
	return os_atomic_load(&sched_run_buckets[TH_BUCKET_RUN], relaxed);
}

/* Keeps the calling thread on one core, when that core runs. */
int
tb321fu_core_bind(int cpu)
{
	cpu_data_t *data = cpu >= 0 && cpu <= ml_get_max_cpu_number() ? cpu_datap(cpu) : NULL;
	if (data == NULL || !data->cpu_running) {
		return 0;
	}
	thread_bind(cpu_to_processor(cpu));
	thread_block(THREAD_CONTINUE_NULL);
	return 1;
}
