#include "test_framework.h"

#include "InputLogic/SequenceTypes.h"

using namespace PluginLogic;

namespace {
    constexpr uint32_t kE = 18;   // teclado
    constexpr uint32_t kR = 19;
    constexpr uint32_t kPadA = kGamepadKeyOffset + 4096;

    SequenceConfig TapHold(uint32_t key) {
        SequenceConfig config;
        config.enabled = true;
        config.steps = { { key, kStepStateTap, 1 }, { key, kStepStateHold, 1 } };
        return config;
    }
}

TEST_CASE("ValidateSequence: [Tap E, Hold E] is accepted") {
    const auto result = ValidateSequence(TapHold(kE), false);
    CHECK(result.Ok());
    CHECK_EQ(result.stepIndex, -1);
}

TEST_CASE("ValidateSequence: 1 step and 9 steps are refused (kStepCount)") {
    SequenceConfig one;
    one.enabled = true;
    one.steps = { { kE, kStepStateTap, 1 } };
    CHECK(ValidateSequence(one, false).error == SequenceError::kStepCount);

    SequenceConfig nine;
    nine.enabled = true;
    nine.steps.assign(9, { kE, kStepStateTap, 1 });
    CHECK(ValidateSequence(nine, false).error == SequenceError::kStepCount);

    SequenceConfig eight;
    eight.enabled = true;
    eight.steps.assign(8, { kE, kStepStateTap, 1 });
    CHECK(ValidateSequence(eight, false).Ok());
}

TEST_CASE("ValidateSequence: states 3, 5 and 6 are refused (kInvalidState)") {
    for (const int state : { 0, 3, 5, 6 }) {
        auto config = TapHold(kE);
        config.steps[1].state = state;
        const auto result = ValidateSequence(config, false);
        CHECK(result.error == SequenceError::kInvalidState);
        CHECK_EQ(result.stepIndex, 1);
    }
}

TEST_CASE("ValidateSequence: key 0 is refused (kInvalidKey) with the step index") {
    auto config = TapHold(kE);
    config.steps[0].key = 0;
    const auto result = ValidateSequence(config, false);
    CHECK(result.error == SequenceError::kInvalidKey);
    CHECK_EQ(result.stepIndex, 0);
    CHECK(!result.message.empty());
}

TEST_CASE("ValidateSequence: keys from the wrong device are refused (kWrongDevice)") {
    auto pcWithPad = TapHold(kE);
    pcWithPad.steps[1].key = kPadA;
    const auto pcResult = ValidateSequence(pcWithPad, false);
    CHECK(pcResult.error == SequenceError::kWrongDevice);
    CHECK_EQ(pcResult.stepIndex, 1);

    const auto padWithPc = ValidateSequence(TapHold(kE), true);
    CHECK(padWithPc.error == SequenceError::kWrongDevice);
    CHECK_EQ(padWithPc.stepIndex, 0);

    CHECK(ValidateSequence(TapHold(kPadA), true).Ok());
}

TEST_CASE("ValidateSequence: Tap count 0 or 11 is refused (kInvalidCount)") {
    auto zero = TapHold(kE);
    zero.steps[0].count = 0;
    CHECK(ValidateSequence(zero, false).error == SequenceError::kInvalidCount);

    auto eleven = TapHold(kE);
    eleven.steps[0].count = 11;
    CHECK(ValidateSequence(eleven, false).error == SequenceError::kInvalidCount);

    auto ten = TapHold(kE);
    ten.steps[0].count = 10;
    CHECK(ValidateSequence(ten, false).Ok());
}

TEST_CASE("ValidateSequence: stepGap 0 accepted, 0.005 and 2.5 refused (kInvalidStepGap)") {
    auto config = TapHold(kE);
    config.stepGap = 0.0f;
    CHECK(ValidateSequence(config, false).Ok());
    config.stepGap = 0.005f;
    CHECK(ValidateSequence(config, false).error == SequenceError::kInvalidStepGap);
    config.stepGap = 2.5f;
    CHECK(ValidateSequence(config, false).error == SequenceError::kInvalidStepGap);
    config.stepGap = 2.0f;
    CHECK(ValidateSequence(config, false).Ok());
}

TEST_CASE("NormalizeSequence: truncates to 8 and forces count 1 on Hold/Press") {
    SequenceConfig config;
    config.steps.assign(10, { kR, kStepStateHold, 5 });
    config.steps[0] = { kE, kStepStateTap, 3 };
    NormalizeSequence(config);
    CHECK_EQ(config.steps.size(), static_cast<std::size_t>(8));
    CHECK_EQ(config.steps[0].count, 3);
    CHECK_EQ(config.steps[1].count, 1);
}
