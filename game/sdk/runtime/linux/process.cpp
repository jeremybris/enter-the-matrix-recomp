// LOCAL (ETM): executables handing over to each other, and what a crash leaves in the log
#include <dlfcn.h>
#include <execinfo.h>
#include <pthread.h>
#include <ucontext.h>
#include <unistd.h>

#include <csignal>
#include <cstring>

#include "app/app.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "linux/host.h"

namespace xnet {
void CloseSockets();  // xdk/xnet.cpp
}

namespace app {

std::filesystem::path ExeDir() {
    static const std::filesystem::path dir = [] {
        std::error_code ec;
        return std::filesystem::read_symlink("/proc/self/exe", ec).parent_path();
    }();
    return dir;
}

// the game's own restarts keep this process (kernel::Relaunch below), so no window has to bridge a gap
bool StartHandover() { return false; }
bool HandingOver() { return false; }
void FinishHandover() {}

namespace host {

void Become(const std::string& exe, const std::vector<std::string>& added) {
    const std::string path = (ExeDir() / exe).string();
    std::vector<std::string> args = g_arguments;
    if (args.empty()) args.emplace_back();
    args[0] = path;
    args.insert(args.end(), added.begin(), added.end());
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    logx::Flush();
    unsetenv("ETM_LAUNCHER_REG");  // app/launcher.cpp: this process's address, and its successor has the same id
    sigset_t none;
    sigemptyset(&none);
    pthread_sigmask(SIG_SETMASK, &none, nullptr);
    execv(path.c_str(), argv.data());
    LOGE("%s could not be started: %s", path.c_str(), std::strerror(errno));
}

namespace {

void LogCrash(int signal, siginfo_t* info, void* context) {
    static std::atomic<bool> once{false};
    std::signal(signal, SIG_DFL);
    if (once.exchange(true)) {
        for (;;) pause();  // another thread is writing its own
    }
    auto* uc = static_cast<ucontext_t*>(context);
    void* at = reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RIP]);
    LOGE("signal %d (%s) at %p", signal, strsignal(signal), at);
    if (signal == SIGSEGV || signal == SIGBUS) {
        const auto va = reinterpret_cast<uint64_t>(info->si_addr);
        LOGE("  %s %llX, guest %08llX", uc->uc_mcontext.gregs[REG_ERR] & 2 ? "write" : "read", static_cast<unsigned long long>(va),
             static_cast<unsigned long long>(va - reinterpret_cast<uint64_t>(kernel::g_base)));
    }
    void* frames[48];
    const int n = backtrace(frames, 48);
    for (int i = 0; i < n; i++) {
        Dl_info d{};
        dladdr(frames[i], &d);
        const char* file = d.dli_fname ? std::strrchr(d.dli_fname, '/') : nullptr;
        LOGE("  %s+0x%llX %s", file ? file + 1 : "?",
             static_cast<unsigned long long>(static_cast<char*>(frames[i]) - static_cast<char*>(d.dli_fbase)), d.dli_sname ? d.dli_sname : "");
    }
    if (kernel::Thread* t = kernel::Current(); t && t->ctx) {
        LOGE("on guest thread %X", t->id);
        kernel::LogGuestStack(*t->ctx, 256);
    }
    logx::Flush();
    raise(signal);  // to the system's own handling: a core dump where they are on
}

}  // namespace

void InstallCrashLog() {
    void* warm[1];
    backtrace(warm, 1);  // loads what it needs now, not in the handler
    struct sigaction a{};
    a.sa_sigaction = LogCrash;
    a.sa_flags = SA_SIGINFO | SA_NODEFER;
    for (int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP, SIGABRT}) sigaction(s, &a, nullptr);
    std::signal(SIGPIPE, SIG_IGN);  // a closed socket is an error code, as on Windows
}

}  // namespace host

}  // namespace app

namespace kernel {

void Relaunch(const char* exe) {
    app::host::RestoreDisplay();
    xnet::CloseSockets();
    std::vector<std::string> added;
    if (!app::host::HasArgument("--relaunched")) added.emplace_back("--relaunched");
    app::host::Become(exe, added);
    std::_Exit(1);
}

}  // namespace kernel
