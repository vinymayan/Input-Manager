#pragma once
// Lógica pura: não incluir PCH.h, RE/*, SKSE/* nem Settings.h.
#include <cstdint>
#include <string>
#include <vector>

namespace PluginLogic {

    constexpr int kMinSequenceSteps = 2;
    constexpr int kMaxSequenceSteps = 8;
    constexpr int kMaxSequenceStepCount = 10;     // Tap: 1..10
    constexpr float kMinSequenceStepGap = 0.01f;  // stepGap > 0: 0,01..2,0
    constexpr float kMaxSequenceStepGap = 2.0f;
    constexpr uint32_t kGamepadKeyOffset = 266;   // códigos de gamepad >= 266

    // Estados aceitos num passo (valores persistidos).
    constexpr int kStepStateTap = 1;
    constexpr int kStepStateHold = 2;
    constexpr int kStepStatePress = 4;

    struct SequenceStep {
        uint32_t key = 0;
        int state = kStepStateTap;  // 1 Tap, 2 Hold, 4 Press
        int count = 1;              // Tap: 1..10; Hold/Press: sempre 1

        bool operator==(const SequenceStep&) const = default;
    };

    struct SequenceConfig {
        bool enabled = false;
        std::vector<SequenceStep> steps;
        float stepGap = 0.0f;  // 0 = usar a janela de toques da ação

        bool operator==(const SequenceConfig&) const = default;
    };

    enum class SequenceError {
        kNone,
        kStepCount,
        kInvalidKey,
        kWrongDevice,
        kInvalidState,
        kInvalidCount,
        kInvalidStepGap
    };

    struct SequenceValidation {
        SequenceError error = SequenceError::kNone;
        int stepIndex = -1;  // 0-based; -1 quando o erro não é de um passo
        std::string message;

        [[nodiscard]] bool Ok() const { return error == SequenceError::kNone; }
    };

    inline bool IsGamepadKey(uint32_t key) {
        return key >= kGamepadKeyOffset;
    }

    // Valida o conteúdo da sequência como se ela estivesse ativa (data-model §2).
    // Os chamadores só exigem uma sequência válida quando `enabled` é verdadeiro.
    inline SequenceValidation ValidateSequence(
        const SequenceConfig& config,
        bool isGamepad) {

        const int stepCount = static_cast<int>(config.steps.size());
        if (stepCount < kMinSequenceSteps || stepCount > kMaxSequenceSteps) {
            return {
                SequenceError::kStepCount,
                -1,
                "A sequence needs 2 to 8 steps."
            };
        }
        if (config.stepGap != 0.0f &&
            (config.stepGap < kMinSequenceStepGap ||
             config.stepGap > kMaxSequenceStepGap)) {
            return {
                SequenceError::kInvalidStepGap,
                -1,
                "Max time between steps must be 0 (tap window) or 0.01 to 2.0 seconds."
            };
        }

        for (int i = 0; i < stepCount; ++i) {
            const auto& step = config.steps[static_cast<std::size_t>(i)];
            const std::string prefix = "Step " + std::to_string(i + 1) + ": ";
            if (step.key == 0) {
                return { SequenceError::kInvalidKey, i, prefix + "no key selected." };
            }
            if (IsGamepadKey(step.key) != isGamepad) {
                return {
                    SequenceError::kWrongDevice,
                    i,
                    prefix + (isGamepad ?
                        "use a gamepad button in a gamepad sequence." :
                        "use a keyboard or mouse key in a PC sequence.")
                };
            }
            if (step.state != kStepStateTap &&
                step.state != kStepStateHold &&
                step.state != kStepStatePress) {
                return {
                    SequenceError::kInvalidState,
                    i,
                    prefix + "state must be Tap, Hold or Press."
                };
            }
            if (step.state == kStepStateTap &&
                (step.count < 1 || step.count > kMaxSequenceStepCount)) {
                return {
                    SequenceError::kInvalidCount,
                    i,
                    prefix + "tap count must be 1 to 10."
                };
            }
        }
        return {};
    }

    // Trunca em 8 passos e força count = 1 em Hold/Press.
    inline void NormalizeSequence(SequenceConfig& config) {
        if (config.steps.size() > static_cast<std::size_t>(kMaxSequenceSteps)) {
            config.steps.resize(static_cast<std::size_t>(kMaxSequenceSteps));
        }
        for (auto& step : config.steps) {
            if (step.state != kStepStateTap) {
                step.count = 1;
            }
        }
    }

    inline bool SequenceUsesTap(const SequenceConfig& config) {
        if (!config.enabled) {
            return false;
        }
        for (const auto& step : config.steps) {
            if (step.state == kStepStateTap) {
                return true;
            }
        }
        return false;
    }
}
