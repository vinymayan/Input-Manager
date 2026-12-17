#include "test_framework.h"

#include "InputLogic/ButtonEdge.h"
#include "InputLogic/EdgeCounter.h"

using PluginLogic::ButtonEdge;
using PluginLogic::ClassifyButtonEdge;
using PluginLogic::EdgeCounter;
using namespace std::chrono_literals;

namespace {
    const EdgeCounter::TimePoint kBase = EdgeCounter::TimePoint{} + 1000s;

    EdgeCounter::TimePoint At(int ms) {
        return kBase + std::chrono::milliseconds(ms);
    }

    // Simula o KeyState.isDown do KeyManager com a regra nova.
    struct SimKey {
        bool isDown = false;

        ButtonEdge Feed(float value, float heldSeconds) {
            const ButtonEdge edge = ClassifyButtonEdge(value, heldSeconds, isDown);
            if (edge == ButtonEdge::kDown) {
                isDown = true;
            }
            else if (edge == ButtonEdge::kUp) {
                isDown = false;
            }
            return edge;
        }
    };

    // Regra antiga (IsDown/IsUp da CommonLib): a soltura exigia tempo
    // segurado > 0. Devolve true quando o evento é uma descida real.
    struct LegacyKey {
        bool isDown = false;

        bool FeedIsRealDown(float value, float heldSeconds) {
            const bool down = value > 0.0f && heldSeconds == 0.0f;
            const bool up = value == 0.0f && heldSeconds > 0.0f;
            const bool realDown = down && !isDown;
            if (down) {
                isDown = true;
            }
            else if (up) {
                isDown = false;
            }
            return realDown;
        }
    };
}

// --- Tabela da regra (research.md R2) ------------------------------------

TEST_CASE("ButtonEdge: pressed with zero held time is Down") {
    CHECK(ClassifyButtonEdge(1.0f, 0.0f, false) == ButtonEdge::kDown);
    CHECK(ClassifyButtonEdge(1.0f, 0.0f, true) == ButtonEdge::kDown);
}

TEST_CASE("ButtonEdge: pressed with held time is Held") {
    CHECK(ClassifyButtonEdge(1.0f, 0.5f, true) == ButtonEdge::kHeld);
    CHECK(ClassifyButtonEdge(1.0f, 0.5f, false) == ButtonEdge::kHeld);
}

TEST_CASE("ButtonEdge: zero value on a pressed key is Up, whatever the held time (FR-001)") {
    CHECK(ClassifyButtonEdge(0.0f, 0.5f, true) == ButtonEdge::kUp);
    CHECK(ClassifyButtonEdge(0.0f, 0.0f, true) == ButtonEdge::kUp);  // pressão de 1 frame
}

TEST_CASE("ButtonEdge: zero value on a released key is None (FR-004)") {
    CHECK(ClassifyButtonEdge(0.0f, 0.0f, false) == ButtonEdge::kNone);
    CHECK(ClassifyButtonEdge(0.0f, 0.5f, false) == ButtonEdge::kNone);
}

TEST_CASE("ButtonEdge: negative value counts as not pressed") {
    CHECK(ClassifyButtonEdge(-1.0f, 0.0f, true) == ButtonEdge::kUp);
    CHECK(ClassifyButtonEdge(-1.0f, 0.0f, false) == ButtonEdge::kNone);
}

TEST_CASE("ButtonEdge: pressed with negative held time is not an edge, like IsDown/IsHeld") {
    CHECK(ClassifyButtonEdge(1.0f, -0.1f, false) == ButtonEdge::kNone);
    CHECK(ClassifyButtonEdge(1.0f, -0.1f, true) == ButtonEdge::kNone);
}

TEST_CASE("ButtonEdge: partial analog trigger keeps Down/Held (FR-007)") {
    CHECK(ClassifyButtonEdge(0.3f, 0.0f, false) == ButtonEdge::kDown);
    CHECK(ClassifyButtonEdge(0.3f, 0.2f, true) == ButtonEdge::kHeld);
}

// --- Cenários de pressão de 1 frame (US1, 33 ms por frame) ----------------

TEST_CASE("ButtonEdge: normal press is unchanged (FR-009)") {
    SimKey key;
    CHECK(key.Feed(1.0f, 0.0f) == ButtonEdge::kDown);
    CHECK(key.Feed(1.0f, 0.033f) == ButtonEdge::kHeld);
    CHECK(key.Feed(0.0f, 0.066f) == ButtonEdge::kUp);
    CHECK(!key.isDown);
}

TEST_CASE("ButtonEdge: one-frame press releases the key (SC-002)") {
    SimKey key;
    CHECK(key.Feed(1.0f, 0.0f) == ButtonEdge::kDown);
    CHECK(key.Feed(0.0f, 0.0f) == ButtonEdge::kUp);
    CHECK(!key.isDown);
    // O aperto seguinte é uma nova descida.
    const bool wasDown = key.isDown;
    CHECK(key.Feed(1.0f, 0.0f) == ButtonEdge::kDown);
    CHECK(!wasDown);
}

TEST_CASE("ButtonEdge: Down x2 fires when the first press lasts one frame (SC-001)") {
    SimKey key;
    EdgeCounter counter;
    bool fired = false;

    auto feed = [&](int ms, float value, float held) {
        const bool wasDown = key.isDown;
        const ButtonEdge edge = key.Feed(value, held);
        if (edge == ButtonEdge::kDown && !wasDown) {
            fired = counter.Register(At(ms), 2, 0.35f);
        }
    };

    feed(0, 1.0f, 0.0f);
    CHECK(!fired);
    feed(33, 0.0f, 0.0f);   // soltura de 1 frame
    CHECK(!fired);
    feed(100, 1.0f, 0.0f);  // segundo aperto
    CHECK(fired);

    // Com a regra antiga, a soltura de 1 frame se perdia e o segundo aperto
    // não era uma descida real: o Down x2 não disparava.
    LegacyKey legacy;
    EdgeCounter legacyCounter;
    bool legacyFired = false;
    if (legacy.FeedIsRealDown(1.0f, 0.0f)) {
        legacyFired = legacyCounter.Register(At(0), 2, 0.35f);
    }
    legacy.FeedIsRealDown(0.0f, 0.0f);
    if (legacy.FeedIsRealDown(1.0f, 0.0f)) {
        legacyFired = legacyCounter.Register(At(100), 2, 0.35f);
    }
    CHECK(!legacyFired);
    CHECK(legacy.isDown);  // tecla "presa"
}

TEST_CASE("ButtonEdge: Down x3 with one-frame presses fires on the third down") {
    SimKey key;
    EdgeCounter counter;
    int fires = 0;
    int firedAtDown = 0;
    int downs = 0;

    const struct { int ms; float value; } events[] = {
        { 0, 1.0f }, { 33, 0.0f }, { 66, 1.0f }, { 99, 0.0f }, { 133, 1.0f }, { 166, 0.0f },
    };
    for (const auto& event : events) {
        const bool wasDown = key.isDown;
        const ButtonEdge edge = key.Feed(event.value, 0.0f);
        if (edge == ButtonEdge::kDown && !wasDown) {
            ++downs;
            if (counter.Register(At(event.ms), 3, 0.35f)) {
                ++fires;
                firedAtDown = downs;
            }
        }
    }
    CHECK_EQ(downs, 3);
    CHECK_EQ(fires, 1);
    CHECK_EQ(firedAtDown, 3);
}

TEST_CASE("ButtonEdge: Up x2 with one-frame presses fires on the second release") {
    SimKey key;
    EdgeCounter counter;
    int fires = 0;
    int firedAtUp = 0;
    int ups = 0;

    const struct { int ms; float value; } events[] = {
        { 0, 1.0f }, { 33, 0.0f }, { 66, 1.0f }, { 99, 0.0f },
    };
    for (const auto& event : events) {
        if (key.Feed(event.value, 0.0f) == ButtonEdge::kUp) {
            ++ups;
            if (counter.Register(At(event.ms), 2, 0.35f)) {
                ++fires;
                firedAtUp = ups;
            }
        }
    }
    CHECK_EQ(ups, 2);
    CHECK_EQ(fires, 1);
    CHECK_EQ(firedAtUp, 2);
}

TEST_CASE("ButtonEdge: repeated zero-value event after a release is None (FR-004)") {
    SimKey key;
    EdgeCounter counter;
    CHECK(key.Feed(1.0f, 0.0f) == ButtonEdge::kDown);
    CHECK(key.Feed(0.0f, 0.0f) == ButtonEdge::kUp);
    CHECK(!counter.Register(At(33), 2, 0.35f));  // primeira soltura conta 1

    CHECK(key.Feed(0.0f, 0.0f) == ButtonEdge::kNone);  // repetido: não conta
    CHECK_EQ(counter.count, 1);
    CHECK(!key.isDown);
}

TEST_CASE("ButtonEdge: analog trigger back to zero next frame is released (FR-007)") {
    SimKey key;
    CHECK(key.Feed(0.4f, 0.0f) == ButtonEdge::kDown);
    CHECK(key.Feed(0.0f, 0.0f) == ButtonEdge::kUp);
    CHECK(!key.isDown);
}
