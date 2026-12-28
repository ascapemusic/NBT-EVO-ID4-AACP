/* nbt_carplay host test: the car's Bluetooth address (cp_btaddr.c), as text and from a file like the NBT's bdaddr.txt,
 * and the start of nbt_btaudio on the iPhone's disableBluetooth (a stand-in script in the working directory), with the
 * signals it gets: USR1 when the iPhone plays with no CarPlay media stream, USR2 at the first media stream.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 *   cc -Wall -Wextra -I. test_btaddr_host.c cp_btaddr.c -lpthread -o /tmp/t && (cd "$(mktemp -d)" && /tmp/t)
 *   (run it in an empty directory: it writes ./nbt_btaudio and a few files there)
 */
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include "cp.h"

struct cp_options g_opt;

long long ms_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

void say(const char* fmt, ...)
{
    va_list ap;
    printf("     log: ");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

/* cp_btaddr.c needs only file_read from cp_util.c (which needs Mbed TLS): the same, here */
int file_read(const char* path, void* buf, unsigned size)
{
    FILE* f = fopen(path, "rb");
    size_t n;
    if (!f)
        return -1;
    n = fread(buf, 1, size, f);
    fclose(f);
    return (int)n;
}

static int failed;

static void expect(const char* what, int ok)
{
    printf("%s %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok)
        failed = 1;
}

static void good(const char* text, const char* want)
{
    unsigned char mac[6];
    char out[18], what[120];
    const int r = bt_address_parse(text, mac, out);
    snprintf(what, sizeof(what), "\"%s\" -> %s", text, want);
    expect(what, !r && !strcmp(out, want) && mac[0] == 0x02 && mac[5] == 0x64);
}

static void bad(const char* text)
{
    unsigned char mac[6] = {1, 2, 3, 4, 5, 6};
    char out[18] = "untouched", what[120];
    snprintf(what, sizeof(what), "\"%s\" refused, nothing changed", text);
    expect(what, bt_address_parse(text, mac, out) == -1 && mac[0] == 1 && !strcmp(out, "untouched"));
}

static void file(const char* content, int n, const char* want)
{
    static const char path[] = "test_btaddr_host.tmp";
    unsigned char mac[6];
    char out[18], what[160];
    FILE* f = fopen(path, "wb");
    int r;
    fwrite(content, 1, (size_t)n, f);
    fclose(f);
    r = bt_address_read(path, mac, out);
    snprintf(what, sizeof(what), "file of %d bytes -> %s", n, want ? want : "refused");
    expect(what, want ? !r && !strcmp(out, want) : r == -1);
    remove(path);
}

static void helper(const char* script)
{
    FILE* f = fopen("nbt_btaudio", "w");
    fputs(script, f);
    fclose(f);
    chmod("nbt_btaudio", 0700);
}

static void wait_file(const char* path)
{
    int k;
    for (k = 0; k < 100 && access(path, F_OK); ++k)
        usleep(20000);
    usleep(50000);
}

static void read_all(const char* path, char* out, unsigned size)
{
    FILE* f = fopen(path, "r");
    size_t n = 0;
    if (f) {
        n = fread(out, 1, size - 1, f);
        fclose(f);
    }
    out[n] = 0;
}

static void expect_started(const char* want)
{
    char got[300];
    read_all("started.txt", got, sizeof(got));
    printf("     started with: %s", got);
    expect("started once: address upper case, the car's library path", !strcmp(got, want));
}

static void expect_signals(const char* want, const char* what)
{
    char got[300];
    read_all("signals.txt", got, sizeof(got));
    expect(what, !strcmp(got, want));
}

static void cleanup(void)
{
    unlink("nbt_btaudio");
    unlink("started.txt");
    unlink("signals.txt");
    unlink("helper.pid");
}

static void* begin_slowly(void* r)
{
    *(int*)r = bt_call_begin(2500);
    return 0;
}

int main(void)
{
    unsigned char mac[6];
    char out[18], big[200];
    /* the NBT's own form (/var/opt/conn/bdaddr.txt) and the forms --bt-address takes */
    good("02ABCD000764", "02:AB:CD:00:07:64");
    good("02abcd000764\n", "02:AB:CD:00:07:64");
    good("  02ABCD000764\r\n", "02:AB:CD:00:07:64");
    good("02:AB:CD:00:07:64", "02:AB:CD:00:07:64");
    good("02-ab-cd-00-07-64", "02:AB:CD:00:07:64");
    bad("");
    bad("\n");
    bad("02ABCD0007");            /* too short */
    bad("02ABCD00076");
    bad("02ABCD0007645");         /* too long */
    bad("02ABCD000764 00");
    bad("02:AB:CD:00:07");
    bad("02:AB:CD:00:07:64:00");
    bad("02:ABCD000764");         /* gaps mixed */
    bad("02:AB-CD:00:07:64");
    bad("02AB:CD000764");
    bad("G2ABCD000764");          /* not hex */
    bad("02ABCD00076Z");
    bad("000000000000");          /* no address */
    bad("FFFFFFFFFFFF");
    bad("ff:ff:ff:ff:ff:ff");
    file("02ABCD000764", 12, "02:AB:CD:00:07:64");
    file("02ABCD000764\n", 13, "02:AB:CD:00:07:64");
    file("", 0, 0);
    file("02ABCD00\0" "0764", 13, 0);   /* a zero byte in the middle */
    memset(big, ' ', sizeof(big));
    memcpy(big, "02ABCD000764", 12);
    file(big, (int)sizeof(big), 0);     /* longer than an address file */
    expect("no file -> refused", bt_address_read("test_btaddr_host.missing", mac, out) == -1);

    /* disableBluetooth -> nbt_btaudio, once, with the address in the car's form and the car's library path; then the
     * signals it gets. Each case in its own process: cp_btaddr.c starts the helper only once per run. */
    {
        static const char quick[] = "#!/bin/sh\necho \"$@|$LD_LIBRARY_PATH\" >> started.txt\nexit 3\n";
        static const char stays[] = "#!/bin/sh\n"
                                    "trap 'echo USR1 >> signals.txt' USR1\n"
                                    "trap 'echo USR2 >> signals.txt; exit 0' USR2\n"
                                    "echo $$ > helper.pid\n"
                                    "echo \"$@|$LD_LIBRARY_PATH\" >> started.txt\n"
                                    "n=0; while [ $n -lt 100 ]; do sleep 0.05; n=$((n+1)); done\n"
                                    "echo timeout >> signals.txt\n";
        int status;
        pid_t child;
        fflush(stdout);
        child = fork();
        if (!child) {
            g_opt.bt_audio_drop = 1;
            expect("no helper -> -1", bt_audio_drop("02:ab:cd:00:05:a8") == -1);
            helper(quick);
            expect("no address -> -1", bt_audio_drop(0) == -1);
            expect("12 digits (not the iPhone's form) -> -1", bt_audio_drop("02abcd0005a8") == -1);
            expect("not an address -> -1", bt_audio_drop("02:ab:cd:00:05:zz") == -1);
            g_opt.bt_audio_drop = 0;
            expect("--keep-bt-audio -> 0, nothing started", bt_audio_drop("02:ab:cd:00:05:a8") == 0);
            g_opt.bt_audio_drop = 1;
            expect("the iPhone's address -> started", bt_audio_drop("02:ab:cd:00:05:a8") == 0);
            expect("a second disableBluetooth -> 0, nothing started", bt_audio_drop("02:ab:cd:00:05:a8") == 0);
            wait_file("started.txt");
            usleep(200000);   /* the waiting thread logs the exit status */
            /* the default: one close */
            expect_started("02:AB:CD:00:05:A8 --once|/lib:/usr/lib:/opt/sys/lib:/opt/conn/lib:/opt/mm/lib\n");
            /* the close missed, and the iPhone plays with no CarPlay media stream: closed once more, after 1.5 s */
            unlink("started.txt");
            bt_audio_poll(10000, 0, 0);
            bt_audio_poll(12000, 1, 1);
            bt_audio_poll(14000, 1, 0);
            bt_audio_poll(15400, 1, 0);
            usleep(200000);
            expect("not before 1.5 s", access("started.txt", F_OK));
            bt_audio_poll(15600, 1, 0);
            wait_file("started.txt");
            usleep(200000);
            expect_started("02:AB:CD:00:05:A8 --once|/lib:/usr/lib:/opt/sys/lib:/opt/conn/lib:/opt/mm/lib\n");
            unlink("started.txt");
            bt_audio_poll(16000, 1, 0);
            bt_audio_poll(18000, 1, 0);
            usleep(200000);
            expect("not twice within 5 s", access("started.txt", F_OK));
            bt_audio_poll(20700, 1, 0);
            wait_file("started.txt");
            usleep(200000);
            expect("again after 5 s", !access("started.txt", F_OK));
            unlink("started.txt");
            bt_audio_media();
            bt_audio_poll(30000, 1, 0);
            bt_audio_poll(32000, 1, 0);
            usleep(200000);
            expect("no close after a CarPlay media stream", access("started.txt", F_OK));
            expect("helper ended: nothing to signal, no crash", access("signals.txt", F_OK));
            cleanup();
            fflush(stdout);
            _exit(failed);
        }
        failed |= waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status);

        fflush(stdout);
        child = fork();
        if (!child) {   /* it stays: nudged once per play with no CarPlay media stream, ended by the media stream */
            g_opt.bt_audio_drop = 2;   /* --hold-bt-audio */
            helper(stays);
            bt_audio_poll(10000, 1, 0);   /* no helper yet: nothing to signal */
            bt_audio_poll(12000, 1, 0);
            expect("started", bt_audio_drop("02:ab:cd:00:05:a8") == 0);
            wait_file("started.txt");
            expect_started("02:AB:CD:00:05:A8|/lib:/usr/lib:/opt/sys/lib:/opt/conn/lib:/opt/mm/lib\n");
            bt_audio_poll(20000, 0, 0);
            bt_audio_poll(20200, 1, 0);
            bt_audio_poll(21000, 1, 0);
            bt_audio_poll(21600, 1, 1);   /* the media stream came in time */
            bt_audio_poll(22000, 1, 0);
            bt_audio_poll(23400, 1, 0);
            usleep(300000);
            expect("playing 1.4 s, or with a media stream: no signal", access("signals.txt", F_OK));
            bt_audio_poll(23600, 1, 0);   /* 1.6 s without one */
            bt_audio_poll(25000, 1, 0);
            bt_audio_poll(30000, 1, 0);
            usleep(300000);
            expect_signals("USR1\n", "playing 1.5 s with no CarPlay media stream: one USR1");
            bt_audio_poll(30200, 0, 0);   /* paused, then playing again */
            bt_audio_poll(31000, 1, 0);
            bt_audio_poll(32600, 1, 0);
            usleep(300000);
            expect_signals("USR1\nUSR1\n", "played again: a second USR1");
            bt_audio_media();
            bt_audio_media();
            usleep(400000);
            expect_signals("USR1\nUSR1\nUSR2\n", "the media stream: one USR2, and the helper ended");
            bt_audio_poll(40000, 1, 0);
            bt_audio_poll(42000, 1, 0);
            usleep(200000);
            expect_signals("USR1\nUSR1\nUSR2\n", "after the media stream: no more signals");
            cleanup();
            fflush(stdout);
            _exit(failed);
        }
        failed |= waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status);

        fflush(stdout);
        child = fork();
        if (!child) {   /* the media stream before disableBluetooth: one close (--once), no signals */
            g_opt.bt_audio_drop = 2;
            helper(stays);
            bt_audio_media();
            expect("started", bt_audio_drop("02:ab:cd:00:05:a8") == 0);
            wait_file("started.txt");
            expect_started("02:AB:CD:00:05:A8 --once|/lib:/usr/lib:/opt/sys/lib:/opt/conn/lib:/opt/mm/lib\n");
            bt_audio_poll(10000, 1, 0);
            bt_audio_poll(12000, 1, 0);
            bt_audio_media();
            usleep(300000);
            expect("--once: no signals", access("signals.txt", F_OK));
            {
                char pid[32];
                read_all("helper.pid", pid, sizeof(pid));
                if (atoi(pid) > 0)
                    kill(atoi(pid), SIGKILL);
            }
            cleanup();
            fflush(stdout);
            _exit(failed);
        }
        failed |= waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status);
        fflush(stdout);
        child = fork();
        if (!child) {   /* a call over CarPlay while the car's phone has it: --calls, waits for the flag, SIGTERM after */
            failed = 0;
            mkdir("/fs", 0777), mkdir("/fs/ram3", 0777);
            g_opt.bt_audio_drop = 0;
            expect("no address yet -> -1", bt_call_begin(100) == -1);
            g_opt.bt_audio_drop = 1;
            helper("#!/bin/sh\necho \"$*\" >> calls.txt\ncase \"$*\" in *--calls*) trap 'echo TERM >> calls.txt; rm -f /fs/ram3/nbt-aa-hfp-off; exit 0' TERM; sleep 0.2; touch /fs/ram3/nbt-aa-hfp-off; while :; do sleep 0.05; done;; esac\n");
            bt_audio_drop("02:ab:cd:00:05:a8");
            usleep(200000);
            unlink("calls.txt");
            expect("the phone link closed in time", bt_call_begin(1500) == 0);
            expect("a second stream of the same call: no second helper", bt_call_begin(1500) == 0);
            bt_call_poll(10000, 1);
            bt_call_poll(60000, 1);
            bt_call_poll(60200, 0);   /* between two streams of a call */
            bt_call_poll(61000, 1);
            bt_call_poll(62000, 0);
            bt_call_poll(63800, 0);
            usleep(200000);
            {
                char got[300];
                read_all("calls.txt", got, sizeof(got));
                expect("one helper, still running", !strcmp(got, "02:AB:CD:00:05:A8 --calls\n"));
                bt_call_poll(64100, 0);
                bt_call_poll(70000, 0);
                usleep(400000);
                read_all("calls.txt", got, sizeof(got));
                expect("2 s after the call: one SIGTERM", !strcmp(got, "02:AB:CD:00:05:A8 --calls\nTERM\n"));
            }
            /* the close takes longer than CALL_OVER_MS: no stream yet, but the call is not over */
            helper("#!/bin/sh\necho \"$*\" >> calls.txt\ntrap 'echo TERM >> calls.txt; rm -f /fs/ram3/nbt-aa-hfp-off; exit 0' TERM; sleep 1; touch /fs/ram3/nbt-aa-hfp-off; while :; do sleep 0.05; done\n");
            unlink("calls.txt");
            {
                pthread_t slow;
                int r = -2;
                char got[300];
                pthread_create(&slow, 0, begin_slowly, &r);
                usleep(400000);
                bt_call_poll(75000, 0);
                bt_call_poll(77100, 0);
                bt_call_poll(79300, 0);
                pthread_join(slow, 0);
                usleep(200000);
                read_all("calls.txt", got, sizeof(got));
                expect("a slow close: waited for, not taken for the end of the call", r == 0 && !strcmp(got, "02:AB:CD:00:05:A8 --calls\n"));
                bt_call_poll(79500, 0);
                bt_call_poll(81600, 0);
                usleep(300000);
                read_all("calls.txt", got, sizeof(got));
                expect("no stream 2 s after it: given back", !strcmp(got, "02:AB:CD:00:05:A8 --calls\nTERM\n"));
            }
            /* the next call while the helper still connects the link again (it ignores TERM here): a new one */
            helper("#!/bin/sh\necho \"$*\" >> calls.txt\ntrap 'rm -f /fs/ram3/nbt-aa-hfp-off; echo TERM >> calls.txt' TERM; n=0; touch /fs/ram3/nbt-aa-hfp-off; while [ $n -lt 60 ]; do sleep 0.05; n=$((n+1)); done\n");
            unlink("calls.txt");
            expect("the next call: a new helper", bt_call_begin(1500) == 0);
            bt_call_poll(80000, 0);
            bt_call_poll(82100, 0);
            usleep(300000);
            expect("a call while it ends: closed again", bt_call_begin(1500) == 0);
            unlink("calls.txt");
            bt_call_poll(90000, 1);
            bt_call_poll(90200, 0);
            bt_call_poll(92300, 0);
            usleep(400000);
            {
                char got[300];
                read_all("calls.txt", got, sizeof(got));
                expect("and given back after it", !strcmp(got, "TERM\n"));
            }
            unlink("calls.txt");
            cleanup();
            fflush(stdout);
            _exit(failed);
        }
        failed |= waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status);
    }
    puts(failed ? "== FAILED" : "== all OK");
    return failed;
}
