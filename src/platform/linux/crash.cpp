#include "platform/crash.h"
#include "platform/log.h"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <exception>
#include <initializer_list>
#include <unistd.h>

namespace crash {
namespace {
void signal_handler(int signal)
{
    // Only async-signal-safe calls here. Restore the default disposition
    // and deliver the signal again so Linux can write its normal core dump.
    static constexpr char message[] = "gt3pc: fatal signal; inspect the system core dump\n";
    const auto ignored = ::write(STDERR_FILENO, message, sizeof(message) - 1);
    (void)ignored;
    raise(signal);
}
}
void install()
{
    struct sigaction action = {};
    action.sa_handler = signal_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESETHAND;
    for (int signal : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT})
        sigaction(signal, &action, nullptr);
    std::set_terminate([] {
        try {
            if (auto e = std::current_exception())
                std::rethrow_exception(e);
        } catch (const std::exception &e) {
            pclog::write("unhandled exception: %s", e.what());
        } catch (...) {
            pclog::write("unhandled non-standard exception");
        }
        std::abort();
    });
}
void describe_address(const void *address, char *out, unsigned size)
{
    Dl_info info = {};
    if (dladdr(address, &info) && info.dli_sname)
        snprintf(out, size, "%s+0x%zx", info.dli_sname,
                 (size_t)((const char *)address - (const char *)info.dli_saddr));
    else
        snprintf(out, size, "%p", address);
}
void log_stack(void *, const char *) {}
}
