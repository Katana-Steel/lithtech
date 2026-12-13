// LD_PRELOAD helper: on a fatal signal, print the stack of the faulting thread.
// Use it where gdb cannot attach, for example an amd64 container on an arm64 host.
// Set CRASHTRACE_MODULES=1 to print the load address of each module, for addr2line.
#define _GNU_SOURCE
#include <execinfo.h>
#include <link.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char s_altStack[1 << 16];

static int print_module(struct dl_phdr_info *info, size_t size, void *data)
{
    (void)size;
    (void)data;
    if (info->dlpi_name && info->dlpi_name[0])
        fprintf(stderr, "CRASHTRACE module %p %s\n", (void *)info->dlpi_addr, info->dlpi_name);
    return 0;
}

static void on_fatal_signal(int sig, siginfo_t *si, void *ctx)
{
    (void)ctx;
    void *frames[64];
    char line[128];
    int len = snprintf(line, sizeof(line), "CRASHTRACE signal %d at address %p\n", sig, si->si_addr);
    write(STDERR_FILENO, line, len);
    backtrace_symbols_fd(frames, backtrace(frames, 64), STDERR_FILENO);
    if (getenv("CRASHTRACE_MODULES"))
        dl_iterate_phdr(print_module, NULL);
    signal(sig, SIG_DFL);
    raise(sig);
}

__attribute__((constructor)) static void install_handlers(void)
{
    // The first call to backtrace() loads libgcc. Do it now, not inside the signal handler.
    void *warmup[1];
    backtrace(warmup, 1);

    stack_t ss;
    ss.ss_sp = s_altStack;
    ss.ss_size = sizeof(s_altStack);
    ss.ss_flags = 0;
    sigaltstack(&ss, NULL);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = on_fatal_signal;
    sa.sa_flags = SA_SIGINFO | SA_RESETHAND | SA_ONSTACK;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGABRT, &sa, NULL);
    sigaction(SIGFPE, &sa, NULL);
    sigaction(SIGILL, &sa, NULL);
}
