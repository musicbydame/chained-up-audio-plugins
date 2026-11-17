#include "TestHarness.h"

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    for (auto& t : qt::registry()) {
        if (filter && std::string(t.name).find(filter) == std::string::npos) continue;
        const int before = qt::failures();
        std::printf("[ RUN  ] %s\n", t.name);
        t.fn();
        std::printf("[ %s ] %s\n", qt::failures() == before ? " OK " : "FAIL", t.name);
        ++run;
    }
    std::printf("\n%d tests, %d failed checks\n", run, qt::failures());
    return qt::failures() == 0 ? 0 : 1;
}
