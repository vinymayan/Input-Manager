#include "test_framework.h"

#include "InputLogic/SequenceMatcher.h"

using namespace PluginLogic;
using Kind = SequenceOutcome::Kind;

namespace {
    using TimePoint = SequenceMatcher::TimePoint;

    constexpr uint32_t kE = 18;
    constexpr uint32_t kR = 19;
    constexpr uint32_t kF = 33;
    constexpr uint32_t kQ = 16;
    constexpr uint32_t kW = 17;   // tecla sem binding (não relevante)
    constexpr uint32_t kPadA = kGamepadKeyOffset + 4096;

    const TimePoint kBase = TimePoint{} + std::chrono::seconds(1000);

    TimePoint At(int ms) {
        return kBase + std::chrono::milliseconds(ms);
    }

    SequenceStep Tap(uint32_t key, int count = 1) { return { key, kStepStateTap, count }; }
    SequenceStep Hold(uint32_t key) { return { key, kStepStateHold, 1 }; }

    SequenceDef Def(std::string name, std::vector<SequenceStep> steps, bool isGamepad = false) {
        SequenceDef def;
        def.bindingName = std::move(name);
        def.isGamepad = isGamepad;
        def.steps = std::move(steps);
        def.stepGap = 0.35f;
        def.tapWindow = 0.35f;
        def.holdDuration = 0.3f;
        return def;
    }

    int Count(const std::vector<SequenceOutcome>& outcomes, Kind kind, const std::string& name) {
        int total = 0;
        for (const auto& outcome : outcomes) {
            if (outcome.kind == kind && outcome.bindingName == name) {
                ++total;
            }
        }
        return total;
    }

    // Acumula todas as saídas, para checar o total de um roteiro.
    struct Recorder {
        SequenceMatcher matcher;
        std::vector<SequenceOutcome> all;

        std::vector<SequenceOutcome> Key(uint32_t key, KeyEdge edge, int ms, bool pad = false) {
            auto outcomes = matcher.OnKey(key, edge, pad, At(ms));
            all.insert(all.end(), outcomes.begin(), outcomes.end());
            return outcomes;
        }
        std::vector<SequenceOutcome> TickAt(int ms) {
            auto outcomes = matcher.Tick(At(ms));
            all.insert(all.end(), outcomes.begin(), outcomes.end());
            return outcomes;
        }
        void Down(uint32_t key, int ms, bool pad = false) { Key(key, KeyEdge::kDown, ms, pad); }
        void Up(uint32_t key, int ms, bool pad = false) { Key(key, KeyEdge::kUp, ms, pad); }
        void Held(uint32_t key, int ms, bool pad = false) { Key(key, KeyEdge::kHeld, ms, pad); }
    };

    void SetTapHold(SequenceMatcher& matcher, std::vector<uint32_t> relevant = { kE, kQ }) {
        matcher.SetSequences({ Def("S_PC_SEQ", { Tap(kE), Hold(kE) }) }, std::move(relevant), {});
    }
}

TEST_CASE("Matcher (a): [Tap E, Hold E] fires when Hold completes and releases on up") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kE, 250);
    const auto fired = r.Key(kE, KeyEdge::kHeld, 600);
    CHECK_EQ(Count(fired, Kind::kFire, "S_PC_SEQ"), 1);
    CHECK_EQ(Count(r.all, Kind::kRelease, "S_PC_SEQ"), 0);
    const auto released = r.Key(kE, KeyEdge::kUp, 700);
    CHECK_EQ(Count(released, Kind::kRelease, "S_PC_SEQ"), 1);
    CHECK_EQ(Count(r.all, Kind::kFire, "S_PC_SEQ"), 1);
}

TEST_CASE("Matcher (b): second down after the step gap does not fire") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kE, 500);  // > 100 + 350
    r.Held(kE, 900);
    r.Up(kE, 950);
    CHECK_EQ(Count(r.all, Kind::kFire, "S_PC_SEQ"), 0);
}

TEST_CASE("Matcher (c): down of a relevant key between steps aborts") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kQ, 150);
    r.Up(kQ, 180);
    r.Down(kE, 250);
    r.Held(kE, 600);
    CHECK_EQ(Count(r.all, Kind::kFire, "S_PC_SEQ"), 0);
}

TEST_CASE("Matcher (d): down of a non-relevant key between steps does not abort") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kW, 150);
    r.Down(kE, 250);
    r.Held(kE, 600);
    CHECK_EQ(Count(r.all, Kind::kFire, "S_PC_SEQ"), 1);
}

TEST_CASE("Matcher (e): [Tap E, Tap R, Hold F] completes") {
    Recorder r;
    r.matcher.SetSequences({ Def("S", { Tap(kE), Tap(kR), Hold(kF) }) }, { kE, kR, kF }, {});
    r.Down(kE, 0);
    r.Up(kE, 80);
    r.Down(kR, 200);
    r.Up(kR, 260);
    r.Down(kF, 400);
    r.Held(kF, 710);
    CHECK_EQ(Count(r.all, Kind::kFire, "S"), 1);
}

TEST_CASE("Matcher (f): Hold released before holdDuration aborts") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kE, 250);
    r.Up(kE, 400);  // 150 ms < 300 ms
    r.TickAt(1000);
    CHECK_EQ(Count(r.all, Kind::kFire, "S_PC_SEQ"), 0);
}

TEST_CASE("Matcher (g): a Tap pressed for holdDuration or more does not count as Tap") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Held(kE, 300);
    r.Up(kE, 350);
    r.Down(kE, 400);
    r.Held(kE, 750);
    // O segundo down cria um cursor novo no passo 0 (Tap), que também passa
    // do tempo; nenhum passo Tap foi concluído, então nada dispara.
    CHECK_EQ(Count(r.all, Kind::kFire, "S_PC_SEQ"), 0);
}

TEST_CASE("Matcher (h): parked prefix fires when the sequence times out") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    CHECK(r.matcher.HasActiveCursorFrom({ kE, false, At(0) }));
    CHECK(r.matcher.TryPark("7_PC", { kE, false, At(0) }, false));
    CHECK(r.matcher.NextDeadline().has_value());
    const auto outcomes = r.TickAt(450);  // 100 + 350
    CHECK_EQ(Count(outcomes, Kind::kDeferredFire, "7_PC"), 1);
    CHECK_EQ(Count(r.all, Kind::kFire, "S_PC_SEQ"), 0);
    CHECK(!r.matcher.NextDeadline().has_value() || r.matcher.ActiveCursorCount() == 0);
}

TEST_CASE("Matcher (h2): TryPark without a live cursor returns false") {
    Recorder r;
    SetTapHold(r.matcher);
    CHECK(!r.matcher.TryPark("7_PC", { kE, false, At(0) }, false));
}

TEST_CASE("Matcher (i): parked prefix is dropped when the sequence completes") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    CHECK(r.matcher.TryPark("7_PC", { kE, false, At(0) }, false));
    r.Down(kE, 250);
    const auto outcomes = r.Key(kE, KeyEdge::kHeld, 600);
    CHECK_EQ(Count(outcomes, Kind::kFire, "S_PC_SEQ"), 1);
    CHECK_EQ(Count(outcomes, Kind::kDeferredDrop, "7_PC"), 1);
    CHECK_EQ(Count(r.all, Kind::kDeferredFire, "7_PC"), 0);
}

TEST_CASE("Matcher (i2): parked Hold released while parked fires and releases at once") {
    Recorder r;
    r.matcher.SetSequences({ Def("S", { Hold(kE), Tap(kR) }) }, { kE, kR }, {});
    r.Down(kE, 0);
    r.Held(kE, 310);  // Hold do passo 0 completa
    CHECK(r.matcher.TryPark("HoldE_PC", { kE, false, At(0) }, true));
    r.Up(kE, 400);
    const auto outcomes = r.TickAt(700);  // 310 + 350 venceu
    CHECK_EQ(Count(outcomes, Kind::kDeferredFire, "HoldE_PC"), 1);
    CHECK(!outcomes.empty() && outcomes.front().releaseImmediately);
}

TEST_CASE("Matcher (j): WasCompletedThisEvent marks the last step of the completed sequence") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kE, 250);
    CHECK(!r.matcher.WasCompletedThisEvent(kE, kStepStateHold, false));
    r.Held(kE, 600);
    CHECK(r.matcher.WasCompletedThisEvent(kE, kStepStateHold, false));
    CHECK(!r.matcher.WasCompletedThisEvent(kE, kStepStateTap, false));
    CHECK(!r.matcher.WasCompletedThisEvent(kE, kStepStateHold, true));
    r.Held(kE, 650);
    CHECK(!r.matcher.WasCompletedThisEvent(kE, kStepStateHold, false));
}

TEST_CASE("Matcher (k): Reset discards cursors and parked fires without emitting") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    CHECK(r.matcher.TryPark("7_PC", { kE, false, At(0) }, false));
    const auto outcomes = r.matcher.Reset();
    CHECK(outcomes.empty());
    CHECK_EQ(r.matcher.ActiveCursorCount(), static_cast<std::size_t>(0));
    const auto later = r.TickAt(2000);
    CHECK(later.empty());
}

TEST_CASE("Matcher (k2): Reset releases an active sequence exactly once (C1)") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kE, 250);
    r.Held(kE, 600);
    CHECK_EQ(Count(r.all, Kind::kFire, "S_PC_SEQ"), 1);
    const auto reset = r.matcher.Reset();
    CHECK_EQ(Count(reset, Kind::kRelease, "S_PC_SEQ"), 1);
    CHECK_EQ(reset.size(), static_cast<std::size_t>(1));
    const auto up = r.Key(kE, KeyEdge::kUp, 700);
    CHECK_EQ(Count(up, Kind::kRelease, "S_PC_SEQ"), 0);
}

TEST_CASE("Matcher (l1): short and long sequences coexist - short completes alone") {
    Recorder r;
    r.matcher.SetSequences(
        { Def("SHORT", { Tap(kE), Hold(kE) }), Def("LONG", { Tap(kE), Tap(kE), Hold(kE) }) },
        { kE },
        {});
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kE, 250);
    r.Held(kE, 550);
    CHECK_EQ(Count(r.all, Kind::kFire, "SHORT"), 1);
    CHECK_EQ(Count(r.all, Kind::kFire, "LONG"), 0);
}

TEST_CASE("Matcher (l2): executing the long sequence fires only the long one") {
    Recorder r;
    r.matcher.SetSequences(
        { Def("SHORT", { Tap(kE), Hold(kE) }), Def("LONG", { Tap(kE), Tap(kE), Hold(kE) }) },
        { kE },
        {});
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kE, 200);
    r.Up(kE, 300);
    r.Down(kE, 400);
    r.Held(kE, 700);
    r.Up(kE, 800);
    CHECK_EQ(Count(r.all, Kind::kFire, "LONG"), 1);
    CHECK_EQ(Count(r.all, Kind::kRelease, "LONG"), 1);
    CHECK_EQ(Count(r.all, Kind::kFire, "SHORT"), 0);
}

TEST_CASE("Matcher (l3): a shorter sequence is parked while a longer one can complete") {
    Recorder r;
    r.matcher.SetSequences(
        { Def("SHORT", { Tap(kE), Tap(kR) }), Def("LONG", { Tap(kE), Tap(kR), Hold(kF) }) },
        { kE, kR, kF },
        {});
    r.Down(kE, 0);
    r.Up(kE, 80);
    r.Down(kR, 200);
    const auto parked = r.Key(kR, KeyEdge::kUp, 260);
    CHECK_EQ(Count(parked, Kind::kFire, "SHORT"), 0);
    const auto timeout = r.TickAt(700);  // 260 + 350 venceu sem F
    CHECK_EQ(Count(timeout, Kind::kFire, "SHORT"), 1);
    CHECK_EQ(Count(r.all, Kind::kFire, "LONG"), 0);
}

TEST_CASE("Matcher (l4): a parked shorter sequence is dropped when the longer completes") {
    Recorder r;
    r.matcher.SetSequences(
        { Def("SHORT", { Tap(kE), Tap(kR) }), Def("LONG", { Tap(kE), Tap(kR), Hold(kF) }) },
        { kE, kR, kF },
        {});
    r.Down(kE, 0);
    r.Up(kE, 80);
    r.Down(kR, 200);
    r.Up(kR, 260);
    r.Down(kF, 400);
    r.Held(kF, 710);
    CHECK_EQ(Count(r.all, Kind::kFire, "LONG"), 1);
    CHECK_EQ(Count(r.all, Kind::kFire, "SHORT"), 0);
}

TEST_CASE("Matcher (m): IsConsumed is true for downs used by a completed sequence") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kE, 250);
    CHECK(!r.matcher.IsConsumed(kE, false, At(0)));
    r.Held(kE, 600);
    CHECK(r.matcher.IsConsumed(kE, false, At(0)));
    CHECK(r.matcher.IsConsumed(kE, false, At(250)));
    CHECK(!r.matcher.IsConsumed(kE, true, At(0)));
    CHECK(!r.matcher.IsConsumed(kE, false, At(100)));
}

TEST_CASE("Matcher (n1): gamepad events do not advance or abort a PC cursor") {
    Recorder r;
    r.matcher.SetSequences(
        { Def("PC_SEQ", { Tap(kE), Hold(kE) }), Def("PAD_SEQ", { Tap(kPadA), Hold(kPadA) }, true) },
        { kE },
        { kPadA, kE });
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kPadA, 150, true);  // relevante no gamepad
    r.Up(kPadA, 170, true);
    r.Down(kE, 200, true);     // mesmo código, outro dispositivo
    r.Up(kE, 220, true);
    r.Down(kE, 250);
    r.Held(kE, 600);
    CHECK_EQ(Count(r.all, Kind::kFire, "PC_SEQ"), 1);
    CHECK_EQ(Count(r.all, Kind::kFire, "PAD_SEQ"), 0);
}

TEST_CASE("Matcher (n2): PC events do not advance or abort a gamepad cursor") {
    Recorder r;
    r.matcher.SetSequences(
        { Def("PC_SEQ", { Tap(kE), Hold(kE) }), Def("PAD_SEQ", { Tap(kPadA), Hold(kPadA) }, true) },
        { kE, kQ },
        { kPadA });
    r.Down(kPadA, 0, true);
    r.Up(kPadA, 100, true);
    r.Down(kQ, 150);           // relevante no PC
    r.Down(kPadA, 250, true);
    r.Held(kPadA, 600, true);
    CHECK_EQ(Count(r.all, Kind::kFire, "PAD_SEQ"), 1);
    CHECK_EQ(Count(r.all, Kind::kFire, "PC_SEQ"), 0);
}

TEST_CASE("Matcher (n3): a gamepad down never creates a PC cursor") {
    Recorder r;
    r.matcher.SetSequences({ Def("PC_SEQ", { Tap(kE), Hold(kE) }) }, { kE }, {});
    r.Down(kE, 0, true);
    CHECK_EQ(r.matcher.ActiveCursorCount(), static_cast<std::size_t>(0));
    CHECK(!r.matcher.HasActiveCursorFrom({ kE, true, At(0) }));
    r.Down(kE, 10);
    CHECK_EQ(r.matcher.ActiveCursorCount(), static_cast<std::size_t>(1));
}

TEST_CASE("Matcher: Hold completed on the up event fires and releases together") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kE, 250);
    const auto up = r.Key(kE, KeyEdge::kUp, 560);  // 310 ms segurado, sem evento Held
    CHECK_EQ(Count(up, Kind::kFire, "S_PC_SEQ"), 1);
    CHECK_EQ(Count(up, Kind::kRelease, "S_PC_SEQ"), 1);
}

TEST_CASE("Matcher: Tap x2 step needs both taps inside the tap window") {
    Recorder r;
    r.matcher.SetSequences({ Def("S", { Tap(kE, 2), Hold(kR) }) }, { kE, kR }, {});
    r.Down(kE, 0);
    r.Up(kE, 50);
    r.Down(kE, 150);
    r.Up(kE, 200);
    r.Down(kR, 300);
    r.Held(kR, 610);
    CHECK_EQ(Count(r.all, Kind::kFire, "S"), 1);

    Recorder slow;
    slow.matcher.SetSequences({ Def("S", { Tap(kE, 2), Hold(kR) }) }, { kE, kR }, {});
    slow.Down(kE, 0);
    slow.Up(kE, 50);
    slow.Down(kE, 350);
    slow.Up(kE, 420);  // 420 - 50 > 350
    slow.Down(kR, 500);
    slow.Held(kR, 810);
    CHECK_EQ(Count(slow.all, Kind::kFire, "S"), 0);
}

TEST_CASE("Matcher diagnostics: abort reason is recorded only when enabled") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 100);
    r.Down(kQ, 150);  // tecla relevante entre os passos: aborta
    CHECK(r.matcher.TakeDiagnostics().empty());

    Recorder d;
    SetTapHold(d.matcher);
    d.matcher.SetDiagnosticsEnabled(true);
    d.Down(kE, 0);
    d.Up(kE, 100);
    d.Down(kQ, 150);
    const auto messages = d.matcher.TakeDiagnostics();
    CHECK_EQ(messages.size(), static_cast<std::size_t>(1));
    CHECK(!messages.empty() &&
          messages.front().find("'S_PC_SEQ' aborted at step 2") != std::string::npos);
    CHECK(d.matcher.TakeDiagnostics().empty());
}

TEST_CASE("Matcher (002): one-frame Tap as first step of [Tap E, Hold E] completes") {
    Recorder r;
    SetTapHold(r.matcher);
    r.Down(kE, 0);
    r.Up(kE, 34);  // soltura de 1 frame, agora entregue ao reconhecedor
    r.Down(kE, 100);
    const auto fired = r.Key(kE, KeyEdge::kHeld, 450);
    CHECK_EQ(Count(fired, Kind::kFire, "S_PC_SEQ"), 1);
    const auto released = r.Key(kE, KeyEdge::kUp, 500);
    CHECK_EQ(Count(released, Kind::kRelease, "S_PC_SEQ"), 1);
}

TEST_CASE("Matcher (002): one-frame Press as last step fires once and releases once (FR-005)") {
    Recorder r;
    r.matcher.SetSequences(
        { Def("S_PC_SEQ", { Tap(kE), SequenceStep{ kR, kStepStatePress, 1 } }) },
        { kE, kR },
        {});
    r.Down(kE, 0);
    r.Up(kE, 80);
    r.Down(kR, 150);
    r.Up(kR, 184);  // Press de 1 frame
    CHECK_EQ(Count(r.all, Kind::kFire, "S_PC_SEQ"), 1);
    CHECK_EQ(Count(r.all, Kind::kRelease, "S_PC_SEQ"), 1);
}
