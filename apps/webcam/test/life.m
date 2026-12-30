// SPDX-License-Identifier: BSD-2-Clause-Patent
// life - main.m without a tablet: the lock between the two cameras, what a killed program leaves behind, and the rear camera's program ending and
// coming back. The cameras are made up, no USB port is asked for, and a second lasts 20 ms.
#include <errno.h>
#include <unistd.h>
#define LOCK "life.lock"
#define WARM 0.3
#define sleep(n) usleep((n) * 20000)
#define main webcam
#include "../main.m"
#undef main
static int rescued = -1, bad;
static atomic_int offs;
const struct mode *camera_mode(int c) { static const struct mode m = {.name = "none"}; (void)c; return &m; }
static atomic_int starts, stops;
int camera_start(int c, const char *f, struct light l) { (void)c; (void)f; (void)l; ++starts; return 0; }
const uint8_t *camera_next(uint32_t *n, int ms) { (void)n; (void)ms; return NULL; }
void camera_light(struct light l) { (void)l; }
void camera_stop(void) { ++stops; }
int camera_off(void) { ++offs; return 0; }
void camera_say(void) {}
void camera_rescue(int c, const char *f) { (void)f; rescued = c; }
const struct lens *camera_lens(void) { return NULL; }
void camera_focus(int p) { (void)p; }
static void check(const char *what, bool ok) { printf("%-70s %s\n", what, ok ? "right" : "WRONG"); bad += !ok; }
static pid_t holder(void) { pid_t p = fork(); if (!p) { turnLock = -1; camera = 1; if (!take(1)) _exit(9); for (;;) pause(); } usleep(300000); return p; }
int main(int n, char **v)
{
    if (n > 1 && !strcmp(v[1], "--rear")) {                                      // the made-up child: says that it lives, ends with its parent
        FILE *f = fopen("life.log", "a"); fprintf(f, "%d\n", getpid()); fclose(f);
        const dispatch_queue_t any = dispatch_get_global_queue(0, 0);
        end(dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, any));
        signal(SIGTERM, SIG_IGN);
        end(dispatch_source_create(DISPATCH_SOURCE_TYPE_PROC, (uintptr_t)getppid(), DISPATCH_PROC_EXIT, any));
        for (;;) pause();
    }
    if (n > 1 && !strcmp(v[1], "parent")) {                                      // the made-up front program
        signal(SIGTERM, SIG_IGN); end(dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, dispatch_get_global_queue(0, 0)));
        plugged = true; second("life.txt");
        for (;;) pause();
    }
    unlink(LOCK); unlink("life.log");
    check("free lock is taken", take(1)); give();
    check("nothing to switch off after an orderly end", take(1) && rescued == -1); give();
    pid_t p = holder(); int st;
    check("a lock somebody else holds is refused", !take(4));
    rest(); check("while the other camera is on, its chip part is left alone", !offs);
    kill(p, SIGKILL); waitpid(p, &st, 0);
    check("after the holder was killed: taken, its camera switched off", take(4) && rescued == 1); give(); rescued = -1;
    check("and only once", take(1) && rescued == -1); give();
    rest(); check("else it goes off, and the lock is free again", offs == 1 && take(1)); give();
    FILE *f = fopen(LOCK, "w"); fputs("1 another-start-of-the-tablet", f); fclose(f);
    check("a note from before a restart is ignored", take(1) && rescued == -1); give();
    f = fopen("life.txt", "w"); fputs("[front]\n1 2 0\n[rear]\n1 2 0\n", f); fclose(f);
    for (int how = 0; how < 2; ++how) {
        unlink("life.log");
        const char *const words[] = {v[0], "parent", NULL}; extern char **environ; pid_t parent;
        posix_spawn(&parent, v[0], NULL, NULL, (char *const *)words, environ);
        int pids[8] = {0}, k = 0;
        #define READ() do { k = 0; f = fopen("life.log", "r"); while (f && k < 8 && fscanf(f, "%d", &pids[k]) == 1) ++k; if (f) fclose(f); } while (0)
        for (int i = 0; i < 60 && k < 1; ++i) { usleep(50000); READ(); }
        check("the front program starts the rear one", k == 1);
        kill(pids[0], SIGKILL);
        usleep(400000); READ(); check("killed: not at once again", k == 1);
        for (int i = 0; i < 60 && k < 2; ++i) { usleep(50000); READ(); }
        check("but after the pause, and no zombie is left", k == 2 && kill(pids[0], 0));
        usleep(300000);
        kill(parent, how ? SIGKILL : SIGTERM);
        for (int i = 0; i < 100 && !waitpid(parent, &st, WNOHANG); ++i) usleep(20000);
        for (int i = 0; i < 60 && !kill(pids[1], 0); ++i) usleep(50000);
        check(how ? "the front one is killed: the rear one ends too" : "the front one ends in order: the rear one too", kill(pids[1], 0) && errno == ESRCH);
    }
    // the painter: a camera that gives no pictures goes off, and a little later all of it; not if it is wanted again before, nor while the other one is on
    queue = dispatch_queue_create("life", NULL); want = dispatch_semaphore_create(0); rested = dispatch_semaphore_create(0); camera = 0;
    picture = malloc(OutBytes); offs = 0;
    pthread_t thread; pthread_create(&thread, NULL, painter, NULL);
    #define WANT() do { dispatch_sync(queue, ^{ lastAsked = now(); }); dispatch_semaphore_signal(want); } while (0)
    WANT(); usleep(150000); const bool once = starts == 1 && stops == 1 && !offs;
    WANT(); usleep(200000); const bool twice = starts == 2 && stops == 2 && !offs;
    check("used twice in a row: not off in between", once && twice);
    usleep(400000); check("then off, once", offs == 1); usleep(500000); check("and it stays so", offs == 1 && starts == 2);
    WANT(); usleep(100000); p = holder(); usleep(300000); check("the other camera came meanwhile: left to its program", offs == 1);
    kill(p, SIGKILL); waitpid(p, &st, 0);
    WANT(); usleep(100000); leaving = true; dispatch_semaphore_signal(want); dispatch_semaphore_wait(rested, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC));
    check("the program ends: off before that", offs >= 2); leaving = false;
    f = fopen("life.txt", "w"); fputs("[front]\n1 2 0\n", f); fclose(f);
    second("life.txt"); plugged = true; usleep(400000);
    check("without a [rear] part there is no second one", !child);
    unlink("life.txt"); unlink("life.log"); unlink(LOCK);
    return printf("%s\n", bad ? "WRONG" : "all right"), bad != 0;
}
