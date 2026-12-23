// LOCAL (ETM): app/system_info.cpp for Linux: the log's opening lines
#include <cpuid.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>

#include <cstring>
#include <ctime>
#include <fstream>
#include <string>
#include <thread>

#include "app/app.h"
#include "core/log.h"
#include "image_symbols.h"

namespace app {

namespace {

std::string OsVersion() {
    std::string name = "Linux";
    std::ifstream f("/etc/os-release");
    for (std::string line; std::getline(f, line);)
        if (line.starts_with("PRETTY_NAME=")) {
            name = line.substr(12);
            std::erase(name, '"');
        }
    utsname u{};
    if (uname(&u) == 0) name += std::string(", kernel ") + u.release;
    return name;
}

std::string CpuName() {
    unsigned r[4] = {};
    __cpuid(0x80000000u, r[0], r[1], r[2], r[3]);
    if (r[0] < 0x80000004u) return "unknown";
    char brand[49] = {};
    for (unsigned i = 0; i < 3; i++) {
        __cpuid(0x80000002u + i, r[0], r[1], r[2], r[3]);
        std::memcpy(brand + i * 16, r, 16);
    }
    std::string s = brand;
    s.erase(0, s.find_first_not_of(' '));
    s.erase(s.find_last_not_of(' ') + 1);
    return s;
}

}  // namespace

void LogSystem() {
    std::time_t now = std::time(nullptr);
    char date[32] = {};
    std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    LOGR("%ls (%s), %s", kGame.title, IMAGE_XBE, date);
    LOGR("Path: %s", ExeDir().c_str());
    LOGR("OS: %s", OsVersion().c_str());
    LOGR("CPU: %s (%u threads)", CpuName().c_str(), std::thread::hardware_concurrency());
    struct sysinfo mem{};
    sysinfo(&mem);
    LOGR("RAM: %.1f GB", double(mem.totalram) * mem.mem_unit / 1073741824.0);
    Mode desk = Desktop();
    LOGR("Desktop: %ux%u", desk.width, desk.height);
    LogSettings();
}

}  // namespace app
