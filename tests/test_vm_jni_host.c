#define _DARWIN_C_SOURCE
#include "vm/vm.h"
#include "henge/henge.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static atomic_int passed;
static char trace[4096]; /* written by the host thread, read after vm_host_stop */
static void log_line(int priority, const char *tag, const char *message, void *user)
{
    (void)priority; (void)tag; (void)user;
    puts(message);
    strlcat(trace, message, sizeof trace);
    strlcat(trace, "\n", sizeof trace);
    if (!strcmp(message, "PASS: Java Activity through JNI")) passed = 1;
}
int main(int argc, char **argv)
{
    assert(argc == 3);
    henge_set_library_path(argv[2]);
    char err[512];
    struct vm_host_opts opts = {.apk_path = argv[1], .width = 640, .height = 480, .log = log_line};
    vm_host *host = vm_host_start(&opts, err, sizeof err);
    if (!host) fprintf(stderr, "%s\n", err);
    assert(host);
    vm_host_resize(host, 800, 600);
    static const unsigned touches[][2] = {{0, 50}, {2, 50}, {0, 200}, {2, 200}}; /* the child takes only the first gesture */
    for (int i = 0; i < 4; i++) vm_host_touch(host, (int)touches[i][0], i / 2, (float)touches[i][1], 5);
    vm_host_key(host, henge_key_code(0xe1), 1); /* Shift + 2 */
    vm_host_key(host, henge_key_code(0x1f), 1);
    vm_host_key(host, henge_key_code(0x1f), 0);
    vm_host_key(host, henge_key_code(0xe1), 0);
    vm_host_key(host, HENGE_KEY_BACK, 0);        /* a release alone does nothing */
    vm_host_key(host, henge_key_code(0x29), 1);  /* unhandled Escape is Back */
    vm_host_key(host, henge_key_code(0x29), 0);
    vm_host_key(host, HENGE_KEY_BACK, 1);
    vm_host_key(host, HENGE_KEY_BACK, 0);
    for (unsigned i = 0; i < 5000 && vm_host_running(host); i++) nanosleep(&(struct timespec){0, 1000000}, NULL);
    assert(!vm_host_running(host) && atomic_load(&passed));
    vm_host_stop(host);
    static const char want[] =
        "PASS: Java Activity through JNI\nbefore: -1 -1\ncreated true 640\nchanged 640x480 640\nchanged 800x600 800\n"
        "child touch 0 true\nchild touch 1 false\nactivity touch 1\nchild touch 0 false\nactivity touch 0\nactivity touch 1\n"
        "down 59 0 41\ndown 9 64 41\nup 9\nup 59\nup 4\n"
        "down 111 0 0\ndown 4 0 0\nup 111\nup 4\nback\ndown 4 0 0\nup 4\nback\n"
        "onPause\ndestroyed 800\nonStop -1\n";
    if (strcmp(trace, want)) { printf("FAIL  got:\n%swant:\n%s", trace, want); return 1; }
    assert(!vm_create()); /* JNI may retain JavaVM even after guest Stop. */
    puts("PASS: test_vm_jni_host (APK launcher -> Activity -> System.loadLibrary -> JNI -> Java callback -> SurfaceView, touches, keys and Back -> lifecycle Stop)");
    return 0;
}
