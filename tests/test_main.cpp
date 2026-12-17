#include "test_framework.h"

int main() {
    int failed = 0;
    const auto& tests = TestFramework::Registry();
    for (const auto& test : tests) {
        TestFramework::CurrentFailures().clear();
        test.body();
        const auto& failures = TestFramework::CurrentFailures();
        if (failures.empty()) {
            std::cout << "[PASS] " << test.name << "\n";
            continue;
        }
        ++failed;
        for (const auto& failure : failures) {
            std::cout << "[FAIL] " << test.name << " (" << failure << ")\n";
        }
    }
    std::cout << "\n" << (tests.size() - static_cast<std::size_t>(failed))
              << "/" << tests.size() << " tests passed\n";
    return failed == 0 ? 0 : 1;
}
