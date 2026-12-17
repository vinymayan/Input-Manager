#include "test_framework.h"

#include "InputLogic/EdgeCounter.h"

using PluginLogic::EdgeCounter;
using namespace std::chrono_literals;

namespace {
    const EdgeCounter::TimePoint kBase = EdgeCounter::TimePoint{} + 1000s;

    EdgeCounter::TimePoint At(int ms) {
        return kBase + std::chrono::milliseconds(ms);
    }
}

TEST_CASE("EdgeCounter: Down x2 with second event inside the window fires") {
    EdgeCounter counter;
    CHECK(!counter.Register(At(0), 2, 0.35f));
    CHECK(counter.Register(At(200), 2, 0.35f));
}

TEST_CASE("EdgeCounter: event outside the window starts a new group (US1-2)") {
    EdgeCounter counter;
    CHECK(!counter.Register(At(0), 2, 0.35f));
    CHECK(!counter.Register(At(500), 2, 0.35f));
    CHECK(counter.Register(At(600), 2, 0.35f));
}

TEST_CASE("EdgeCounter: third event after firing does not fire again (US1-4)") {
    EdgeCounter counter;
    CHECK(!counter.Register(At(0), 2, 0.35f));
    CHECK(counter.Register(At(100), 2, 0.35f));
    CHECK(!counter.Register(At(200), 2, 0.35f));
}

TEST_CASE("EdgeCounter: required = 1 fires on every event") {
    EdgeCounter counter;
    CHECK(counter.Register(At(0), 1, 0.35f));
    CHECK(counter.Register(At(50), 1, 0.35f));
    CHECK(counter.Register(At(5000), 1, 0.35f));
}

TEST_CASE("EdgeCounter: required below 1 is treated as 1") {
    EdgeCounter counter;
    CHECK(counter.Register(At(0), 0, 0.35f));
    CHECK(counter.Register(At(10), -3, 0.35f));
}

TEST_CASE("EdgeCounter: Reset clears the count") {
    EdgeCounter counter;
    CHECK(!counter.Register(At(0), 2, 0.35f));
    counter.Reset();
    CHECK_EQ(counter.count, 0);
    CHECK(!counter.Register(At(100), 2, 0.35f));
    CHECK(counter.Register(At(150), 2, 0.35f));
}

TEST_CASE("EdgeCounter: missing modifier resets the group (US1, R2)") {
    EdgeCounter counter;
    CHECK(!counter.Register(At(0), 2, 0.35f));
    counter.Reset();  // modificador não satisfeito neste evento
    CHECK(!counter.Register(At(100), 2, 0.35f));  // conta 1, não 2
}

TEST_CASE("EdgeCounter: Up x2 with 0.5s window and second release at 0.4s fires (US2-1)") {
    EdgeCounter counter;
    CHECK(!counter.Register(At(100), 2, 0.5f));
    CHECK(counter.Register(At(500), 2, 0.5f));
}
