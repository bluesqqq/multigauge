#include <multigauge/Runtime.h>
#include "MemoryFileSystem.h"

#include <csignal>
#include <cstdlib>
#include <exception>
#include <string_view>
#include <type_traits>

namespace {
class Clock final : public mg::io::Time {
public:
    std::chrono::microseconds elapsed() const override { return {}; }
};

template<class Runtime>
bool access(Runtime& runtime, std::string_view name) {
    if (name == "packages") (void)runtime.packages();
    else if (name == "contexts") (void)runtime.contexts();
    else if (name == "navigation") (void)runtime.navigation();
    else if (name == "sensors") (void)runtime.sensors();
    else if (name == "settings") (void)runtime.settings();
    else if (name == "controls") (void)runtime.controls();
    else if (name == "recordings") (void)runtime.recordings();
#if MG_BUILD_EDITOR
    else if (name == "editors") (void)runtime.editors();
#endif
    else if (name == "values") (void)runtime.values();
    else if (name == "preferences") (void)runtime.unitPreferences();
    else if (name == "userColor") (void)runtime.userColor(0);
    else if (name == "setUserColor") {
        if constexpr (!std::is_const_v<Runtime>) (void)runtime.setUserColor(0, {});
        else return false;
    } else return false;
    return true;
}
}

int main(int argc, char** argv) {
    if (argc != 4) return 2;
    mg::test::MemoryFileSystem fs;
    Clock clock;
    mg::Runtime runtime(fs, clock);
    if (std::string_view(argv[1]) == "shutdown") {
        if (!runtime.init()) return 2;
        runtime.shutdown();
    }
    if (runtime.initialized()) return 2;

    // Both the debug assertion and the release terminate path must fail fast.
    // Install the handlers only after successful fixture construction.
#ifdef _MSC_VER
    _set_error_mode(_OUT_TO_STDERR);
#endif
    std::signal(SIGABRT, [](int) { std::_Exit(73); });
    std::set_terminate([] { std::_Exit(73); });
    const bool recognized = std::string_view(argv[2]) == "const"
        ? access(static_cast<const mg::Runtime&>(runtime), argv[3])
        : access(runtime, argv[3]);
    return recognized ? 0 : 2;
}
