// ask.c - for the tablet: sends an empty question to the services of the two refused daemons and says what comes back within 3 s. Changes nothing.
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <xpc/xpc.h>
int main(int argc, char **argv) {
    const char *usual[] = {"com.apple.mobileactivationd", "com.apple.security.cryptexd"};
    const char **name = argc > 1 ? (const char **)argv + 1 : usual;
    int count = argc > 1 ? argc - 1 : 2, waiting = 0;
    for (int i = 0; i < count; i++) {
        xpc_connection_t c = xpc_connection_create_mach_service(name[i], NULL, 0);
        xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
        xpc_connection_activate(c);
        dispatch_semaphore_t s = dispatch_semaphore_create(0);
        __block const char *what = "a reply";
        uint64_t t = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        xpc_connection_send_message_with_reply(c, xpc_dictionary_create(NULL, NULL, 0), dispatch_get_global_queue(0, 0), ^(xpc_object_t r) {
            if (r == XPC_ERROR_CONNECTION_INVALID) what = "refused (invalid)";
            else if (r == XPC_ERROR_CONNECTION_INTERRUPTED) what = "refused (interrupted)";
            dispatch_semaphore_signal(s);
        });
        const long late = dispatch_semaphore_wait(s, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
        printf("%s: %s after %.1f ms\n", name[i], late ? "NO ANSWER" : what, (double)(clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - t) / 1e6);
        waiting += late != 0;
    }
    fflush(stdout);
    _exit(waiting);
}
