#include "logger.h"
#include "Events.h"
#include "Settings.h"
#include "InputManager.h"
#include "InputEventHandler.h"
#include "OverlayRenderer.h"
#include "Hooks.h"

extern "C" __declspec(dllexport) void* GetInputManagerAPI() {
    return static_cast<InputManagerAPI::IInputManager*>(
        InputManagerAPI::InputManagerAPI_Impl::GetSingleton());
}

extern "C" __declspec(dllexport) void* GetInputManagerAPIEx(
    uint32_t requestedVersion) {

    auto* api = InputManagerAPI::InputManagerAPI_Impl::GetSingleton();
    if (requestedVersion == InputManagerAPI::kAPIVersion1) {
        return static_cast<InputManagerAPI::IInputManager*>(api);
    }
    if (requestedVersion == InputManagerAPI::kAPIVersion2) {
        return static_cast<InputManagerAPI::IInputManagerV2*>(api);
    }
    if (requestedVersion == InputManagerAPI::kAPIVersion3) {
        return static_cast<InputManagerAPI::IInputManagerV3*>(api);
    }
    return nullptr;
}

namespace InputManagerAPI {

    InputManagerAPI_Impl* InputManagerAPI_Impl::GetSingleton() {
        static InputManagerAPI_Impl singleton;
        return &singleton;
    }

    namespace {

        bool IsValidActionID(int actionID) {
            return actionID >= 0 &&
                actionID < static_cast<int>(ActionMenuUI::actionList.size());
        }

        // Valores crus da ação (5/6 visíveis; sem projeção).
        ActionInfo BuildRawActionInfo(int actionID);

        // Projeção legada do estado principal (R14): Down → Press, Up → Tap.
        int ProjectMainAction(int state) {
            if (state == 5) return 4;
            if (state == 6) return 1;
            return state;
        }

        struct DeviceProjection {
            uint32_t mainKey = 0;
            int mainAction = 0;
            int mainTapCount = 1;
        };

        // Dispositivo em modo sequência: V1/V2 enxergam o último passo (R14).
        bool GetSequenceProjection(
            const ActionMenuUI::ActionEntry& entry,
            bool gamepad,
            DeviceProjection& out) {

            const auto& sequence = gamepad ? entry.gamepadSequence : entry.pcSequence;
            if (!sequence.enabled || sequence.steps.empty()) {
                return false;
            }
            const auto& last = sequence.steps.back();
            out.mainKey = last.key;
            out.mainAction = last.state;
            out.mainTapCount = last.state == PluginLogic::kStepStateTap ? last.count : 1;
            return true;
        }

        void ApplyLegacyProjection(
            const ActionMenuUI::ActionEntry& entry,
            bool gamepad,
            ActionInfo& info) {

            uint32_t& mainKey = gamepad ? info.gamepadMainKey : info.pcMainKey;
            int& mainAction = gamepad ? info.gamepadMainAction : info.pcMainAction;
            int& mainTapCount = gamepad ? info.gamepadMainTapCount : info.pcMainTapCount;
            uint32_t& modKey = gamepad ? info.gamepadModifierKey : info.pcModifierKey;
            int& modAction = gamepad ? info.gamepadModAction : info.pcModAction;
            int& modTapCount = gamepad ? info.gamepadModTapCount : info.pcModTapCount;

            DeviceProjection projection;
            if (GetSequenceProjection(entry, gamepad, projection)) {
                mainKey = projection.mainKey;
                mainAction = projection.mainAction;
                mainTapCount = projection.mainTapCount;
                modKey = 0;
                modAction = 0;
                modTapCount = 1;
                return;
            }
            mainAction = ProjectMainAction(mainAction);
        }

        // Estado efetivo do dispositivo numa escrita V1/V2 (R14, U2):
        // preservação campo a campo de Down/Up quando o mod antigo devolve a
        // projeção; qualquer outro valor é uma remapeação explícita.
        int ResolveLegacyMainAction(
            const ActionMenuUI::ActionEntry& current,
            const ActionInfo& incoming,
            bool gamepad) {

            const int stored = gamepad ? current.gamepadMainAction : current.pcMainAction;
            const int received = gamepad ? incoming.gamepadMainAction : incoming.pcMainAction;
            const int receivedMod = gamepad ? incoming.gamepadModAction : incoming.pcModAction;
            const int receivedCount = gamepad ? incoming.gamepadMainTapCount : incoming.pcMainTapCount;

            if (ActionMenuUI::IsTriggerState(stored) &&
                received == ProjectMainAction(stored) &&
                (receivedMod == 0 || receivedMod == 2 || receivedMod == 4) &&
                receivedCount >= 1 && receivedCount <= 10) {
                return stored;
            }
            return received;
        }

        // Verdadeiro quando tecla, estado, contagem e modificador recebidos do
        // dispositivo são TODOS iguais à projeção da sequência guardada.
        bool IsLegacySequenceProjection(
            const ActionMenuUI::ActionEntry& current,
            const ActionInfo& incoming,
            bool gamepad) {

            DeviceProjection projection;
            if (!GetSequenceProjection(current, gamepad, projection)) {
                return false;
            }
            const uint32_t mainKey = gamepad ? incoming.gamepadMainKey : incoming.pcMainKey;
            const int mainAction = gamepad ? incoming.gamepadMainAction : incoming.pcMainAction;
            const int mainTapCount = gamepad ? incoming.gamepadMainTapCount : incoming.pcMainTapCount;
            const uint32_t modKey = gamepad ? incoming.gamepadModifierKey : incoming.pcModifierKey;
            const int modAction = gamepad ? incoming.gamepadModAction : incoming.pcModAction;
            const int modTapCount = gamepad ? incoming.gamepadModTapCount : incoming.pcModTapCount;
            return mainKey == projection.mainKey &&
                mainAction == projection.mainAction &&
                mainTapCount == projection.mainTapCount &&
                modKey == 0 &&
                modAction == 0 &&
                modTapCount == 1;
        }

        // Copia para `info` os campos de combo guardados do dispositivo
        // (preservação de um dispositivo em modo sequência).
        void CopyStoredDeviceFields(
            const ActionMenuUI::ActionEntry& entry,
            bool gamepad,
            ActionInfo& info) {

            if (gamepad) {
                info.gamepadMainKey = entry.gamepadMainKey;
                info.gamepadMainAction = entry.gamepadMainAction;
                info.gamepadMainTapCount = entry.gamepadMainTapCount;
                info.gamepadModifierKey = entry.gamepadModAction == 3 ? entry.gestureIndex : entry.gamepadModifierKey;
                info.gamepadModAction = entry.gamepadModAction;
                info.gamepadModTapCount = entry.gamepadModTapCount;
            }
            else {
                info.pcMainKey = entry.pcMainKey;
                info.pcMainAction = entry.pcMainAction;
                info.pcMainTapCount = entry.pcMainTapCount;
                info.pcModifierKey = entry.pcModAction == 3 ? entry.gestureIndex : entry.pcModifierKey;
                info.pcModAction = entry.pcModAction;
                info.pcModTapCount = entry.pcModTapCount;
            }
        }
    }

    ActionInfo InputManagerAPI_Impl::GetActionInfo(int actionID) {
        ActionInfo info = BuildRawActionInfo(actionID);
        if (info.isValid) {
            const auto& entry = ActionMenuUI::actionList[actionID];
            ApplyLegacyProjection(entry, false, info);
            ApplyLegacyProjection(entry, true, info);
        }
        return info;
    }

    namespace {
    ActionInfo BuildRawActionInfo(int actionID) {
        ActionInfo info{};
        info.id = actionID;
        info.isValid = false;

        if (IsValidActionID(actionID)) {
            auto& entry = ActionMenuUI::actionList[actionID];
            info.name = entry.name;

            info.pcMainKey = entry.pcMainKey;
            info.pcMainAction = entry.pcMainAction;
            info.pcMainTapCount = entry.pcMainTapCount;

            info.pcModAction = entry.pcModAction;
            info.pcModTapCount = entry.pcModTapCount;

            info.gamepadMainKey = entry.gamepadMainKey;
            info.gamepadMainAction = entry.gamepadMainAction;
            info.gamepadMainTapCount = entry.gamepadMainTapCount;

            info.gamepadModAction = entry.gamepadModAction;
            info.gamepadModTapCount = entry.gamepadModTapCount;

            // Se for gesto, o ModifierKey transporta o index do gesto. Se não, transporta a tecla normal.
            info.pcModifierKey = (entry.pcModAction == 3) ? entry.gestureIndex : entry.pcModifierKey;
            info.gamepadModifierKey = (entry.gamepadModAction == 3) ? entry.gestureIndex : entry.gamepadModifierKey;

            info.gamepadGestureStick = entry.gamepadGestureStick;

            // Timings
            info.useCustomTimings = entry.useCustomTimings;
            info.holdDuration = entry.holdDuration;
            info.tapWindow = entry.tapWindow;

            info.isValid = true;
        }
        return info;
    }

        template <class... Args>
        ActionUpdateResultV2 MakeActionUpdateResult(
            ActionUpdateCode code,
            int requestedActionID,
            int conflictingActionID,
            const char* messageFormat,
            Args... args) {

            ActionUpdateResultV2 result;
            result.success = code == ActionUpdateCode::kSuccess;
            result.code = code;
            result.requestedActionID = requestedActionID;
            result.conflictingActionID = conflictingActionID;
            snprintf(
                result.message,
                sizeof(result.message),
                messageFormat,
                args...);
            result.message[sizeof(result.message) - 1] = '\0';
            return result;
        }

        // Estados em que a contagem diferencia mapeamentos: Tap, Down, Up.
        bool UsesCount(int state) {
            return state == 1 || state == 5 || state == 6;
        }

        bool CheckActionComboConflict(
            int aMKey, int aMAct, int aMTap,
            int aModKey, int aModAct, int aModTap,
            int aGest, int aTapHoldOrder,
            int bMKey, int bMAct, int bMTap,
            int bModKey, int bModAct, int bModTap,
            int bGest, int bTapHoldOrder) {

            if (aMKey == 0 || bMKey == 0) {
                return false;
            }
            if (ActionMenuUI::IsTapHoldPair(aMAct, aModAct) &&
                ActionMenuUI::IsTapHoldPair(bMAct, bModAct) &&
                aTapHoldOrder != bTapHoldOrder) {
                return false;
            }

            if (aModAct == 0 || aModAct == 3) {
                aModKey = 0;
            }
            if (bModAct == 0 || bModAct == 3) {
                bModKey = 0;
            }

            const int normAMAct =
                (!ActionMenuUI::advancedMode && aMAct == 4) ? 2 : aMAct;
            const int normBMAct =
                (!ActionMenuUI::advancedMode && bMAct == 4) ? 2 : bMAct;
            const int normAModAct =
                (!ActionMenuUI::advancedMode && aModAct == 4) ? 2 : aModAct;
            const int normBModAct =
                (!ActionMenuUI::advancedMode && bModAct == 4) ? 2 : bModAct;

            if (aModAct == 3 || bModAct == 3) {
                return aMKey == bMKey &&
                    normAMAct == normBMAct &&
                    aModAct == bModAct &&
                    aGest == bGest;
            }

            const bool sameKeysDirect =
                aMKey == bMKey && aModKey == bModKey;
            const bool sameKeysReversed =
                aMKey == bModKey && aModKey == bMKey;
            if (!sameKeysDirect && !sameKeysReversed) {
                return false;
            }

            int aKey1State = normAMAct;
            int aKey1Tap = aMTap;
            int aKey2State = normAModAct;
            int aKey2Tap = aModTap;
            int bKey1State = 0;
            int bKey1Tap = 1;
            int bKey2State = 0;
            int bKey2Tap = 1;

            if (sameKeysDirect) {
                bKey1State = normBMAct;
                bKey1Tap = bMTap;
                bKey2State = normBModAct;
                bKey2Tap = bModTap;
            }
            else {
                bKey1State = normBModAct;
                bKey1Tap = bModTap;
                bKey2State = normBMAct;
                bKey2Tap = bMTap;
            }

            const bool matchDirect =
                aKey1State == bKey1State &&
                (!UsesCount(aKey1State) || aKey1Tap == bKey1Tap) &&
                aKey2State == bKey2State &&
                (!UsesCount(aKey2State) || aKey2Tap == bKey2Tap);
            const bool matchCross =
                aKey1State == bKey2State &&
                (!UsesCount(aKey1State) || aKey1Tap == bKey2Tap) &&
                aKey2State == bKey1State &&
                (!UsesCount(aKey2State) || aKey2Tap == bKey1Tap);
            return matchDirect || matchCross;
        }

        // Ação (≠ ignoreActionID) cuja sequência ativa deste dispositivo tem
        // os mesmos passos (tecla, estado, contagem). -1 se nenhuma (FR-018).
        int FindSequenceConflict(
            const PluginLogic::SequenceConfig& sequence,
            bool isGamepad,
            int ignoreActionID) {

            for (std::size_t i = 0; i < ActionMenuUI::actionList.size(); ++i) {
                if (static_cast<int>(i) == ignoreActionID) {
                    continue;
                }
                const auto& other = isGamepad ?
                    ActionMenuUI::actionList[i].gamepadSequence :
                    ActionMenuUI::actionList[i].pcSequence;
                if (other.enabled && other.steps == sequence.steps) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        }

        // Sequência que ficará ativa em cada dispositivo depois da escrita.
        // Um dispositivo em modo sequência não tem combo ativo (F2).
        struct SequenceModes {
            const PluginLogic::SequenceConfig* pc = nullptr;
            const PluginLogic::SequenceConfig* pad = nullptr;
        };

        // Etapas comuns 2–3: ID e regras de gesto.
        ActionUpdateResultV2 ValidateActionBasics(
            int actionID,
            const ActionInfo& newMapping) {

            if (!IsValidActionID(actionID)) {
                return MakeActionUpdateResult(
                    ActionUpdateCode::kInvalidActionID,
                    actionID,
                    -1,
                    "Action ID %d does not exist.",
                    actionID);
            }
            if (newMapping.pcModAction == 3 &&
                newMapping.pcMainAction != 2 &&
                newMapping.pcMainAction != 4) {
                return MakeActionUpdateResult(
                    ActionUpdateCode::kInvalidPCGesture,
                    actionID,
                    -1,
                    "PC Gesture requires the Main state to be Hold or Press.");
            }
            if (newMapping.gamepadModAction == 3 &&
                newMapping.gamepadMainAction != 2 &&
                newMapping.gamepadMainAction != 4) {
                return MakeActionUpdateResult(
                    ActionUpdateCode::kInvalidGamepadGesture,
                    actionID,
                    -1,
                    "Gamepad Gesture requires the Main state to be Hold or Press.");
            }
            return MakeActionUpdateResult(
                ActionUpdateCode::kSuccess,
                actionID,
                -1,
                "Action %d updated successfully.",
                actionID);
        }

        // Etapas comuns 6–7: nome e conflitos.
        ActionUpdateResultV2 ValidateActionNameAndConflicts(
            int actionID,
            const ActionInfo& newMapping,
            const SequenceModes& modes) {

            const int newPcGestIndex =
                newMapping.pcModAction == 3 ?
                static_cast<int>(newMapping.pcModifierKey) : -1;
            const int newPcModKey =
                newMapping.pcModAction == 3 ?
                0 : static_cast<int>(newMapping.pcModifierKey);
            const int newPadGestIndex =
                newMapping.gamepadModAction == 3 ?
                static_cast<int>(newMapping.gamepadModifierKey) : -1;
            const int newPadModKey =
                newMapping.gamepadModAction == 3 ?
                0 : static_cast<int>(newMapping.gamepadModifierKey);

            if (newMapping.name && newMapping.name[0] != '\0') {
                const std::string sanitizedName =
                    ActionMenuUI::SanitizeFileName(newMapping.name);
                for (std::size_t i = 0;
                     i < ActionMenuUI::actionList.size();
                     ++i) {
                    if (static_cast<int>(i) == actionID) {
                        continue;
                    }
                    const auto& existing =
                        ActionMenuUI::actionList[i];
                    if (ActionMenuUI::SanitizeFileName(existing.name) ==
                        sanitizedName) {
                        return MakeActionUpdateResult(
                            ActionUpdateCode::kNameConflict,
                            actionID,
                            static_cast<int>(i),
                            "The name is already used by action %d ('%s').",
                            static_cast<int>(i),
                            existing.name);
                    }
                }
            }

            const auto& current =
                ActionMenuUI::actionList[actionID];

            // Sequências (FR-018): passos iguais aos de outra ação ativa.
            if (modes.pc) {
                const int conflict = FindSequenceConflict(*modes.pc, false, actionID);
                if (conflict >= 0) {
                    return MakeActionUpdateResult(
                        ActionUpdateCode::kPCMappingConflict,
                        actionID,
                        conflict,
                        "The PC sequence is already used by action %d ('%s').",
                        conflict,
                        ActionMenuUI::actionList[conflict].name);
                }
            }
            if (modes.pad) {
                const int conflict = FindSequenceConflict(*modes.pad, true, actionID);
                if (conflict >= 0) {
                    return MakeActionUpdateResult(
                        ActionUpdateCode::kGamepadMappingConflict,
                        actionID,
                        conflict,
                        "The Gamepad sequence is already used by action %d ('%s').",
                        conflict,
                        ActionMenuUI::actionList[conflict].name);
                }
            }

            for (std::size_t i = 0;
                 i < ActionMenuUI::actionList.size();
                 ++i) {
                if (static_cast<int>(i) == actionID) {
                    continue;
                }
                const auto& existing =
                    ActionMenuUI::actionList[i];
                // Combos de dispositivos em modo sequência estão inativos (F2).
                if (!modes.pc && !existing.pcSequence.enabled &&
                    CheckActionComboConflict(
                        static_cast<int>(newMapping.pcMainKey),
                        newMapping.pcMainAction,
                        newMapping.pcMainTapCount,
                        newPcModKey,
                        newMapping.pcModAction,
                        newMapping.pcModTapCount,
                        newPcGestIndex,
                        current.pcTapHoldOrder,
                        existing.pcMainKey,
                        existing.pcMainAction,
                        existing.pcMainTapCount,
                        existing.pcModifierKey,
                        existing.pcModAction,
                        existing.pcModTapCount,
                        existing.gestureIndex,
                        existing.pcTapHoldOrder)) {
                    return MakeActionUpdateResult(
                        ActionUpdateCode::kPCMappingConflict,
                        actionID,
                        static_cast<int>(i),
                        "The PC mapping is already used by action %d ('%s').",
                        static_cast<int>(i),
                        existing.name);
                }
                if (!modes.pad && !existing.gamepadSequence.enabled &&
                    CheckActionComboConflict(
                        static_cast<int>(newMapping.gamepadMainKey),
                        newMapping.gamepadMainAction,
                        newMapping.gamepadMainTapCount,
                        newPadModKey,
                        newMapping.gamepadModAction,
                        newMapping.gamepadModTapCount,
                        newPadGestIndex,
                        current.gamepadTapHoldOrder,
                        existing.gamepadMainKey,
                        existing.gamepadMainAction,
                        existing.gamepadMainTapCount,
                        existing.gamepadModifierKey,
                        existing.gamepadModAction,
                        existing.gamepadModTapCount,
                        existing.gestureIndex,
                        existing.gamepadTapHoldOrder)) {
                    return MakeActionUpdateResult(
                        ActionUpdateCode::kGamepadMappingConflict,
                        actionID,
                        static_cast<int>(i),
                        "The Gamepad mapping is already used by action %d ('%s').",
                        static_cast<int>(i),
                        existing.name);
                }
            }

            return MakeActionUpdateResult(
                ActionUpdateCode::kSuccess,
                actionID,
                -1,
                "Action %d updated successfully.",
                actionID);
        }

        // Validação comum de V1/V2/V3. A recusa de 5/6 vive só na entrada
        // V1/V2 (T021), nunca aqui.
        ActionUpdateResultV2 ValidateActionUpdate(
            int actionID,
            const ActionInfo& newMapping,
            const SequenceModes& modes) {

            auto result = ValidateActionBasics(actionID, newMapping);
            if (!result.success) {
                return result;
            }
            return ValidateActionNameAndConflicts(actionID, newMapping, modes);
        }

        // Grava em `entry` os campos de mapeamento (combo, gesto, tempos, nome).
        void ApplyMappingToEntry(
            ActionMenuUI::ActionEntry& entry,
            const ActionInfo& mapping) {

            const int newPcGestIndex =
                mapping.pcModAction == 3 ?
                static_cast<int>(mapping.pcModifierKey) : -1;
            const int newPcModKey =
                mapping.pcModAction == 3 ?
                0 : static_cast<int>(mapping.pcModifierKey);
            const int newPadGestIndex =
                mapping.gamepadModAction == 3 ?
                static_cast<int>(mapping.gamepadModifierKey) : -1;
            const int newPadModKey =
                mapping.gamepadModAction == 3 ?
                0 : static_cast<int>(mapping.gamepadModifierKey);
            const int finalGestureIndex =
                newPcGestIndex != -1 ?
                newPcGestIndex : newPadGestIndex;

            if (mapping.name && mapping.name[0] != '\0') {
                strncpy_s(
                    entry.name,
                    mapping.name,
                    sizeof(entry.name) - 1);
                entry.name[sizeof(entry.name) - 1] = '\0';
            }

            entry.pcMainKey = mapping.pcMainKey;
            entry.pcMainAction = mapping.pcMainAction;
            entry.pcMainTapCount = mapping.pcMainTapCount;
            entry.pcModifierKey = newPcModKey;
            entry.pcModAction = mapping.pcModAction;
            entry.pcModTapCount = mapping.pcModTapCount;

            entry.gamepadMainKey = mapping.gamepadMainKey;
            entry.gamepadMainAction = mapping.gamepadMainAction;
            entry.gamepadMainTapCount = mapping.gamepadMainTapCount;
            entry.gamepadModifierKey = newPadModKey;
            entry.gamepadModAction = mapping.gamepadModAction;
            entry.gamepadModTapCount = mapping.gamepadModTapCount;

            entry.gestureIndex = finalGestureIndex;
            entry.gamepadGestureStick = mapping.gamepadGestureStick;
            entry.useCustomTimings = mapping.useCustomTimings;
            entry.holdDuration = mapping.holdDuration;
            entry.tapWindow = mapping.tapWindow;
        }

        ActionUpdateResultV2 PersistActionUpdate(
            int actionID,
            const ActionMenuUI::ActionEntry& previousEntry,
            const ActionUpdateResultV2& success) {

            if (!ActionMenuUI::SaveActionsToJson()) {
                ActionMenuUI::actionList[actionID] = previousEntry;
                ActionMenuUI::SyncActionsWithEngine();
                return MakeActionUpdateResult(
                    ActionUpdateCode::kPersistenceFailure,
                    actionID,
                    -1,
                    "Action %d could not be saved. The previous mapping was restored.",
                    actionID);
            }
            return success;
        }

        void FillSequenceInfo(
            const PluginLogic::SequenceConfig& config,
            SequenceInfo& out) {

            out = {};
            out.enabled = config.enabled ? 1u : 0u;
            out.stepCount = static_cast<uint32_t>(
                std::min<std::size_t>(config.steps.size(), kMaxSequenceSteps));
            out.stepGap = config.stepGap;
            for (uint32_t i = 0; i < out.stepCount; ++i) {
                out.steps[i].key = config.steps[i].key;
                out.steps[i].state = config.steps[i].state;
                out.steps[i].count = config.steps[i].count;
            }
        }

        PluginLogic::SequenceConfig ToSequenceConfig(const SequenceInfo& info) {
            PluginLogic::SequenceConfig config;
            config.enabled = info.enabled != 0;
            config.stepGap = info.stepGap;
            const uint32_t count = std::min<uint32_t>(info.stepCount, kMaxSequenceSteps);
            for (uint32_t i = 0; i < count; ++i) {
                PluginLogic::SequenceStep step;
                step.key = info.steps[i].key;
                step.state = info.steps[i].state;
                step.count = info.steps[i].count;
                config.steps.push_back(step);
            }
            PluginLogic::NormalizeSequence(config);
            return config;
        }

        // Etapa 4 da V3: regras de Down/Up por dispositivo.
        ActionUpdateResultV2 ValidateTriggerDevice(
            int actionID,
            const char* device,
            int mainAction,
            int mainCount,
            int modAction) {

            if (ActionMenuUI::IsTriggerState(modAction)) {
                return MakeActionUpdateResult(
                    ActionUpdateCode::kInvalidTriggerModifier,
                    actionID,
                    -1,
                    "%s: Down/Up can only be used as the main state.",
                    device);
            }
            if (ActionMenuUI::IsTriggerState(mainAction)) {
                if (modAction == 1 || modAction == 3) {
                    return MakeActionUpdateResult(
                        ActionUpdateCode::kInvalidTriggerModifier,
                        actionID,
                        -1,
                        "%s: Down/Up accept only Ignore, Hold or Press as modifier.",
                        device);
                }
                if (mainCount < 1 || mainCount > 10) {
                    return MakeActionUpdateResult(
                        ActionUpdateCode::kInvalidTriggerCount,
                        actionID,
                        -1,
                        "%s: Down/Up count must be 1 to 10.",
                        device);
                }
            }
            return MakeActionUpdateResult(
                ActionUpdateCode::kSuccess,
                actionID,
                -1,
                "Action %d updated successfully.",
                actionID);
        }

        // Etapa 5 da V3: sequência ativa precisa ser válida.
        ActionUpdateResultV2 ValidateSequenceDevice(
            int actionID,
            const char* device,
            const SequenceInfo& info,
            const PluginLogic::SequenceConfig& config,
            bool isGamepad) {

            if (info.stepCount > static_cast<uint32_t>(kMaxSequenceSteps)) {
                return MakeActionUpdateResult(
                    ActionUpdateCode::kInvalidSequence,
                    actionID,
                    -1,
                    "%s sequence: at most %d steps.",
                    device,
                    kMaxSequenceSteps);
            }
            if (config.enabled) {
                const auto validation = PluginLogic::ValidateSequence(config, isGamepad);
                if (!validation.Ok()) {
                    if (validation.stepIndex >= 0) {
                        // A mensagem vem como "Step N: motivo".
                        const auto separator = validation.message.find(": ");
                        const std::string reason = separator == std::string::npos ?
                            validation.message : validation.message.substr(separator + 2);
                        return MakeActionUpdateResult(
                            ActionUpdateCode::kInvalidSequence,
                            actionID,
                            -1,
                            "%s sequence step %d: %s",
                            device,
                            validation.stepIndex + 1,
                            reason.c_str());
                    }
                    return MakeActionUpdateResult(
                        ActionUpdateCode::kInvalidSequence,
                        actionID,
                        -1,
                        "%s sequence: %s",
                        device,
                        validation.message.c_str());
                }
            }
            return MakeActionUpdateResult(
                ActionUpdateCode::kSuccess,
                actionID,
                -1,
                "Action %d updated successfully.",
                actionID);
        }
    }

    uint32_t InputManagerAPI_Impl::GetAPIVersion() const {
        return kAPIVersion3;
    }

    bool InputManagerAPI_Impl::UpdateActionMapping(
        int actionID,
        const ActionInfo& newMapping) {

        return UpdateActionMappingV2(actionID, newMapping).success;
    }

    ActionUpdateResultV2 InputManagerAPI_Impl::UpdateActionMappingV2(
        int actionID,
        const ActionInfo& newMapping) {

        // Recusa (C1): V1/V2 nunca gravam 5/6, nem se a ação já estiver em
        // Down/Up. Fica fora de ValidateActionUpdate, que a V3 reaproveita.
        if (ActionMenuUI::IsTriggerState(newMapping.pcMainAction) ||
            ActionMenuUI::IsTriggerState(newMapping.gamepadMainAction)) {
            return MakeActionUpdateResult(
                ActionUpdateCode::kInvalidMapping,
                actionID,
                -1,
                "Down/Up states require API V3.");
        }
        if (!IsValidActionID(actionID)) {
            return ValidateActionUpdate(actionID, newMapping, {});
        }

        const auto& current = ActionMenuUI::actionList[actionID];

        // Mapeamento efetivo (R14): preservação de sequência (projeção
        // idêntica) e de Down/Up campo a campo.
        ActionInfo effective = newMapping;
        const bool keepPcSequence = IsLegacySequenceProjection(current, newMapping, false);
        const bool keepPadSequence = IsLegacySequenceProjection(current, newMapping, true);
        if (keepPcSequence) {
            CopyStoredDeviceFields(current, false, effective);
        }
        else {
            effective.pcMainAction = ResolveLegacyMainAction(current, newMapping, false);
        }
        if (keepPadSequence) {
            CopyStoredDeviceFields(current, true, effective);
        }
        else {
            effective.gamepadMainAction = ResolveLegacyMainAction(current, newMapping, true);
        }

        SequenceModes modes;
        if (keepPcSequence) modes.pc = &current.pcSequence;
        if (keepPadSequence) modes.pad = &current.gamepadSequence;

        auto result = ValidateActionUpdate(actionID, effective, modes);
        if (!result.success) {
            return result;
        }

        auto& entry = ActionMenuUI::actionList[actionID];
        const auto previousEntry = entry;
        ApplyMappingToEntry(entry, effective);
        // Remapeação explícita: o dispositivo sai do modo sequência, mas os
        // passos ficam guardados.
        if (!keepPcSequence) entry.pcSequence.enabled = false;
        if (!keepPadSequence) entry.gamepadSequence.enabled = false;

        return PersistActionUpdate(actionID, previousEntry, result);
    }

    bool InputManagerAPI_Impl::GetActionInfoV3(int actionID, ActionInfoV3& out) {
        if (out.structSize < sizeof(ActionInfoV3)) {
            return false;
        }
        const ActionInfo raw = BuildRawActionInfo(actionID);
        if (!raw.isValid) {
            return false;
        }
        const auto& entry = ActionMenuUI::actionList[actionID];
        out.mapping = raw;
        FillSequenceInfo(entry.pcSequence, out.pcSequence);
        FillSequenceInfo(entry.gamepadSequence, out.gamepadSequence);
        return true;
    }

    ActionUpdateResultV2 InputManagerAPI_Impl::UpdateActionMappingV3(
        int actionID,
        const ActionInfoV3& newMapping) {

        // 1. structSize
        if (newMapping.structSize < sizeof(ActionInfoV3)) {
            return MakeActionUpdateResult(
                ActionUpdateCode::kInvalidStructSize,
                actionID,
                -1,
                "Unknown ActionInfoV3 structSize %u.",
                newMapping.structSize);
        }

        const ActionInfo& mapping = newMapping.mapping;

        // 2–3. ID e gesto
        auto result = ValidateActionBasics(actionID, mapping);
        if (!result.success) {
            return result;
        }

        // 4. Down/Up e tempos
        result = ValidateTriggerDevice(
            actionID, "PC", mapping.pcMainAction, mapping.pcMainTapCount, mapping.pcModAction);
        if (!result.success) {
            return result;
        }
        result = ValidateTriggerDevice(
            actionID, "Gamepad", mapping.gamepadMainAction, mapping.gamepadMainTapCount, mapping.gamepadModAction);
        if (!result.success) {
            return result;
        }
        if (mapping.useCustomTimings &&
            (mapping.tapWindow < 0.01f || mapping.holdDuration < 0.01f)) {
            return MakeActionUpdateResult(
                ActionUpdateCode::kInvalidTimings,
                actionID,
                -1,
                "Custom tap window and hold duration must be at least 0.01 s.");
        }

        // 5. Sequências
        const auto pcSequence = ToSequenceConfig(newMapping.pcSequence);
        const auto padSequence = ToSequenceConfig(newMapping.gamepadSequence);
        result = ValidateSequenceDevice(actionID, "PC", newMapping.pcSequence, pcSequence, false);
        if (!result.success) {
            return result;
        }
        result = ValidateSequenceDevice(actionID, "Gamepad", newMapping.gamepadSequence, padSequence, true);
        if (!result.success) {
            return result;
        }

        // 6–7. Nome e conflitos (valores crus, sem projeção)
        SequenceModes modes;
        if (pcSequence.enabled) modes.pc = &pcSequence;
        if (padSequence.enabled) modes.pad = &padSequence;
        result = ValidateActionNameAndConflicts(actionID, mapping, modes);
        if (!result.success) {
            return result;
        }

        // 8. Aplicar e persistir (atômico)
        auto& entry = ActionMenuUI::actionList[actionID];
        const auto previousEntry = entry;
        ApplyMappingToEntry(entry, mapping);
        entry.pcSequence = pcSequence;
        entry.gamepadSequence = padSequence;

        return PersistActionUpdate(actionID, previousEntry, result);
    }

    MotionInfo InputManagerAPI_Impl::GetMotionInfo(int motionID) {
        MotionInfo info{};
        info.isValid = false;
        if (motionID >= 0 && motionID < ActionMenuUI::motionList.size()) {
            auto& m = ActionMenuUI::motionList[motionID];
            info.id = motionID;
            info.name = m.name;
            info.timeWindow = m.timeWindow;

            info.pcSequenceLength = std::min(static_cast<int>(m.pcSequence.size()), 20);
            for (int i = 0; i < info.pcSequenceLength; ++i) info.pcSequence[i] = m.pcSequence[i];

            info.padSequenceLength = std::min(static_cast<int>(m.padSequence.size()), 20);
            for (int i = 0; i < info.padSequenceLength; ++i) info.padSequence[i] = m.padSequence[i];

            info.isValid = true;
        }
        return info;
    }

    bool InputManagerAPI_Impl::UpdateMotionMapping(int motionID, const MotionInfo& newMapping) {
        if (motionID < 0 || motionID >= ActionMenuUI::motionList.size()) return false;

        // VERIFICAÇÃO DE CONFLITOS VIA API (Nomes e Sequências Iguais)
        if (newMapping.name && strlen(newMapping.name) > 0) {
            std::string newSanitized = ActionMenuUI::SanitizeFileName(newMapping.name);
            for (size_t i = 0; i < ActionMenuUI::motionList.size(); ++i) {
                if (i == motionID) continue;

                if (ActionMenuUI::SanitizeFileName(ActionMenuUI::motionList[i].name) == newSanitized) return false;

                bool pcMatch = (newMapping.pcSequenceLength > 0 && newMapping.pcSequenceLength == ActionMenuUI::motionList[i].pcSequence.size());
                if (pcMatch) {
                    for (int j = 0; j < newMapping.pcSequenceLength; ++j) {
                        if (newMapping.pcSequence[j] != ActionMenuUI::motionList[i].pcSequence[j]) { pcMatch = false; break; }
                    }
                }

                bool padMatch = (newMapping.padSequenceLength > 0 && newMapping.padSequenceLength == ActionMenuUI::motionList[i].padSequence.size());
                if (padMatch) {
                    for (int j = 0; j < newMapping.padSequenceLength; ++j) {
                        if (newMapping.padSequence[j] != ActionMenuUI::motionList[i].padSequence[j]) { padMatch = false; break; }
                    }
                }

                if (pcMatch || padMatch) return false; // Bloqueia se a sequência já existir
            }
        }

        auto& m = ActionMenuUI::motionList[motionID];
        if (newMapping.name && strlen(newMapping.name) > 0) {
            strncpy_s(m.name, newMapping.name, sizeof(m.name) - 1);
            m.name[sizeof(m.name) - 1] = '\0';
        }
        m.timeWindow = newMapping.timeWindow;

        m.pcSequence.clear();
        for (int i = 0; i < newMapping.pcSequenceLength; ++i) m.pcSequence.push_back(newMapping.pcSequence[i]);

        m.padSequence.clear();
        for (int i = 0; i < newMapping.padSequenceLength; ++i) m.padSequence.push_back(newMapping.padSequence[i]);

        ActionMenuUI::SaveMotionsToJson();
        return true;
    }

    size_t InputManagerAPI_Impl::GetInputCount(int inputType) {
        if (inputType == 0) return ActionMenuUI::actionList.size();
        if (inputType == 1) return ActionMenuUI::motionList.size();
        if (inputType == 2) return ActionMenuUI::movementList.size();
        return 0;
    }

    const char* InputManagerAPI_Impl::GetInputName(int inputType, int inputID) {
        if (inputType == 0 && inputID >= 0 && inputID < ActionMenuUI::actionList.size()) return ActionMenuUI::actionList[inputID].name;
        if (inputType == 1 && inputID >= 0 && inputID < ActionMenuUI::motionList.size()) return ActionMenuUI::motionList[inputID].name;
        if (inputType == 2 && inputID >= 0 && inputID < ActionMenuUI::movementList.size()) return ActionMenuUI::movementList[inputID].name;
        return "Unknown";
    }

    int InputManagerAPI_Impl::CreateInput(int inputType, const char* inputName) {
        if (!inputName || strlen(inputName) == 0) return -1;
        std::string newSanitized = ActionMenuUI::SanitizeFileName(inputName);

        if (inputType == 0) {
            for (const auto& a : ActionMenuUI::actionList) {
                if (ActionMenuUI::SanitizeFileName(a.name) == newSanitized) return -1;
            }
            ActionMenuUI::ActionEntry newAction;
            strncpy_s(newAction.name, inputName, sizeof(newAction.name) - 1);
            newAction.name[sizeof(newAction.name) - 1] = '\0';
            ActionMenuUI::actionList.push_back(newAction);
            ActionMenuUI::SaveActionsToJson();
            ActionMenuUI::SyncActionsWithEngine();
            return static_cast<int>(ActionMenuUI::actionList.size() - 1);
        }
        else if (inputType == 1) {
            for (const auto& m : ActionMenuUI::motionList) {
                if (ActionMenuUI::SanitizeFileName(m.name) == newSanitized) return -1;
            }
            ActionMenuUI::MotionEntry newMotion;
            strncpy_s(newMotion.name, inputName, sizeof(newMotion.name) - 1);
            newMotion.name[sizeof(newMotion.name) - 1] = '\0';
            ActionMenuUI::motionList.push_back(newMotion);
            ActionMenuUI::SaveMotionsToJson();
            return static_cast<int>(ActionMenuUI::motionList.size() - 1);
        }
        return -1;
    }

    bool InputManagerAPI_Impl::DeleteInput(int inputType, int inputID) {
        // Lógica segura: Impede a deleção se > 1 Mod estiver a ouvir
        auto checkAndDelete = [](int id, auto& list, const auto& listeners, auto saveFunc) {
            if (id < 0 || id >= list.size()) return false;
            std::vector<std::string> uniqueMods;
            for (const auto& l : listeners) {
                if (l.actionID == id && std::find(uniqueMods.begin(), uniqueMods.end(), l.modName) == uniqueMods.end()) {
                    uniqueMods.push_back(l.modName);
                }
            }
            if (uniqueMods.size() <= 1) {
                list.erase(list.begin() + id);
                saveFunc();
                return true;
            }
            return false;
            };

        if (inputType == 0) {
            if (checkAndDelete(inputID, ActionMenuUI::actionList, PluginLogic::KeyManager::GetSingleton()->GetListeners(),
                []() { ActionMenuUI::SaveActionsToJson(); ActionMenuUI::SyncActionsWithEngine(); })) return true;
        }
        else if (inputType == 1) {
            if (checkAndDelete(inputID, ActionMenuUI::motionList, PluginLogic::KeyManager::GetSingleton()->GetMotionListeners(),
                []() { ActionMenuUI::SaveMotionsToJson(); })) return true;
        }
        return false;
    }

    void InputManagerAPI_Impl::UpdateListener(int inputType, int inputID, const char* modName, const char* purpose, bool isRegistering, const int* validMainActions, int mainCount, const int* validModActions, int modCount) {
        auto sanitizeArray = [](const int* arr, int count, std::vector<int>& out) {
            if (!arr || count <= 0) return;
            int zeroCount = 0;
            for (int i = 0; i < count; ++i) {
                if (arr[i] == 0) zeroCount++;
            }
            if (zeroCount <= 1) { 
                out.assign(arr, arr + count);
            }
            };
        std::vector<int> vMain;
        if (validMainActions && mainCount > 0) vMain.assign(validMainActions, validMainActions + mainCount);

        std::vector<int> vMod;
        if (validModActions && modCount > 0) vMod.assign(validModActions, validModActions + modCount);

        if (inputType == 0) PluginLogic::KeyManager::GetSingleton()->UpdateModListener(inputID, modName, purpose, isRegistering, vMain, vMod);
        else if (inputType == 1) PluginLogic::KeyManager::GetSingleton()->UpdateMotionModListener(inputID, modName, purpose, isRegistering);
    }

    size_t InputManagerAPI_Impl::GetListenerCount(int inputType, int inputID) {
        size_t count = 0;
        if (inputType == 0) {
            for (const auto& l : PluginLogic::KeyManager::GetSingleton()->GetListeners()) if (l.actionID == inputID) count++;
        }
        else if (inputType == 1) {
            for (const auto& l : PluginLogic::KeyManager::GetSingleton()->GetMotionListeners()) if (l.actionID == inputID) count++;
        }
        // inputType == 2 (Gestos) não têm listeners diretos, retorna 0 com segurança
        return count;
    }

    const char* InputManagerAPI_Impl::GetListenerModName(int inputType, int inputID, size_t index) {
        size_t current = 0;
        if (inputType == 0) {
            for (const auto& l : PluginLogic::KeyManager::GetSingleton()->GetListeners()) {
                if (l.actionID == inputID) { if (current == index) return l.modName.c_str(); current++; }
            }
        }
        else if (inputType == 1) {
            for (const auto& l : PluginLogic::KeyManager::GetSingleton()->GetMotionListeners()) {
                if (l.actionID == inputID) { if (current == index) return l.modName.c_str(); current++; }
            }
        }
        return "";
    }

    // Wrappers Papyrus

    int GetInputCount_Papyrus(RE::StaticFunctionTag*, int inputType) {
        return static_cast<int>(InputManagerAPI_Impl::GetSingleton()->GetInputCount(inputType));
    }
    RE::BSFixedString GetInputName_Papyrus(RE::StaticFunctionTag*, int inputType, int inputID) {
        return RE::BSFixedString(InputManagerAPI_Impl::GetSingleton()->GetInputName(inputType, inputID));
    }
    int CreateInput_Papyrus(RE::StaticFunctionTag*, int inputType, RE::BSFixedString inputName) {
        return InputManagerAPI_Impl::GetSingleton()->CreateInput(inputType, inputName.c_str());
    }
    bool DeleteInput_Papyrus(RE::StaticFunctionTag*, int inputType, int inputID) {
        return InputManagerAPI_Impl::GetSingleton()->DeleteInput(inputType, inputID);
    }
    void UpdateListener_Papyrus(RE::StaticFunctionTag*, int inputType, int inputID, RE::BSFixedString modName, RE::BSFixedString purpose, bool isRegistering, std::vector<int> validMainActions, std::vector<int> validModActions) {
        InputManagerAPI_Impl::GetSingleton()->UpdateListener(
            inputType, inputID, modName.c_str(), purpose.c_str(), isRegistering,
            validMainActions.data(), static_cast<int>(validMainActions.size()),
            validModActions.data(), static_cast<int>(validModActions.size())
        );
    }
    std::vector<RE::BSFixedString> GetListeners_Papyrus(RE::StaticFunctionTag*, int inputType, int inputID) {
        std::vector<RE::BSFixedString> result;
        if (inputType == 0) {
            for (const auto& l : PluginLogic::KeyManager::GetSingleton()->GetListeners()) {
                if (l.actionID == inputID) result.push_back(RE::BSFixedString(l.modName));
            }
        }
        else if (inputType == 1) {
            for (const auto& l : PluginLogic::KeyManager::GetSingleton()->GetMotionListeners()) {
                if (l.actionID == inputID) result.push_back(RE::BSFixedString(l.modName));
            }
        }
        return result;
    }

    std::vector<int> GetMotionSequence_Papyrus(RE::StaticFunctionTag*, int motionID, bool isGamepad) {
        std::vector<int> data;
        auto info = InputManagerAPI_Impl::GetSingleton()->GetMotionInfo(motionID);
        if (info.isValid) {
            if (isGamepad) {
                for (int i = 0; i < info.padSequenceLength; ++i) data.push_back(info.padSequence[i]);
            }
            else {
                for (int i = 0; i < info.pcSequenceLength; ++i) data.push_back(info.pcSequence[i]);
            }
        }
        return data;
    }

    float GetMotionTimeWindow_Papyrus(RE::StaticFunctionTag*, int motionID) {
        auto info = InputManagerAPI_Impl::GetSingleton()->GetMotionInfo(motionID);
        return info.isValid ? info.timeWindow : 0.0f;
    }

    bool UpdateMotionMapping_Papyrus(RE::StaticFunctionTag*, int motionID, std::vector<int> pcSeq, std::vector<int> padSeq, float timeWindow, RE::BSFixedString newName) {
        auto info = InputManagerAPI_Impl::GetSingleton()->GetMotionInfo(motionID);
        if (!info.isValid) return false;

        if (!newName.empty()) info.name = newName.c_str();
        info.timeWindow = timeWindow;

        info.pcSequenceLength = std::min(static_cast<int>(pcSeq.size()), 20);
        for (int i = 0; i < info.pcSequenceLength; ++i) info.pcSequence[i] = pcSeq[i];

        info.padSequenceLength = std::min(static_cast<int>(padSeq.size()), 20);
        for (int i = 0; i < info.padSequenceLength; ++i) info.padSequence[i] = padSeq[i];

        return InputManagerAPI_Impl::GetSingleton()->UpdateMotionMapping(motionID, info);
    }

    RE::BSFixedString GetActionName_Papyrus(RE::StaticFunctionTag*, int actionID) {
        auto info = InputManagerAPI_Impl::GetSingleton()->GetActionInfo(actionID);
        return info.isValid ? RE::BSFixedString(info.name) : RE::BSFixedString("");
    }

    std::vector<int> GetActionInfo_Papyrus(RE::StaticFunctionTag*, int actionID) {
        std::vector<int> data;
        auto info = InputManagerAPI_Impl::GetSingleton()->GetActionInfo(actionID);

        if (info.isValid) {
            data.push_back(info.pcMainKey);           // Index 0
            data.push_back(info.pcMainAction);        // Index 1
            data.push_back(info.pcMainTapCount);      // Index 2

            data.push_back(info.pcModifierKey);       // Index 3
            data.push_back(info.pcModAction);         // Index 4
            data.push_back(info.pcModTapCount);       // Index 5

            data.push_back(info.gamepadMainKey);      // Index 6
            data.push_back(info.gamepadMainAction);   // Index 7
            data.push_back(info.gamepadMainTapCount); // Index 8

            data.push_back(info.gamepadModifierKey);  // Index 9
            data.push_back(info.gamepadModAction);    // Index 10
            data.push_back(info.gamepadModTapCount);  // Index 11

            data.push_back(info.gamepadGestureStick); // Index 12
        }
        return data;
    }

    bool UpdateActionMapping_Papyrus(RE::StaticFunctionTag*, int actionID,
        int pcMainKey, int pcMainAction, int pcMainTap, int pcModifierKey, int pcModAction, int pcModTap,
        int gamepadMainKey, int gamepadMainAction, int padMainTap, int gamepadModifierKey, int gamepadModAction, int padModTap,
        int gamepadGestureStick, RE::BSFixedString newName)
    {
        ActionInfo info = InputManagerAPI_Impl::GetSingleton()->GetActionInfo(actionID);
        if (!info.isValid) return false;

        if (!newName.empty()) info.name = newName.c_str();

        info.pcMainKey = pcMainKey;
        info.pcMainAction = pcMainAction;
        info.pcMainTapCount = pcMainTap;

        info.pcModifierKey = pcModifierKey;
        info.pcModAction = pcModAction;
        info.pcModTapCount = pcModTap;

        info.gamepadMainKey = gamepadMainKey;
        info.gamepadMainAction = gamepadMainAction;
        info.gamepadMainTapCount = padMainTap;

        info.gamepadModifierKey = gamepadModifierKey;
        info.gamepadModAction = gamepadModAction;
        info.gamepadModTapCount = padModTap;

        info.gamepadGestureStick = gamepadGestureStick;

        return InputManagerAPI_Impl::GetSingleton()->UpdateActionMapping(actionID, info);
    }

    std::vector<float> GetActionTimings_Papyrus(RE::StaticFunctionTag*, int actionID) {
        std::vector<float> data;
        auto info = InputManagerAPI_Impl::GetSingleton()->GetActionInfo(actionID);
        if (info.isValid) {
            data.push_back(info.useCustomTimings ? 1.0f : 0.0f); // Index 0 (Boolean)
            data.push_back(info.tapWindow);                      // Index 1
            data.push_back(info.holdDuration);                   // Index 2
        }
        return data;
    }

    bool UpdateActionTimings_Papyrus(RE::StaticFunctionTag*, int actionID, bool useCustom, float tapWindow, float holdDuration) {
        ActionInfo info = InputManagerAPI_Impl::GetSingleton()->GetActionInfo(actionID);
        if (!info.isValid) return false;

        info.useCustomTimings = useCustom;
        info.tapWindow = tapWindow;
        info.holdDuration = holdDuration;

        return InputManagerAPI_Impl::GetSingleton()->UpdateActionMapping(actionID, info);
    }

    // ====================================================================
    // V3 (contracts/papyrus.md): estados crus e sequências
    // ====================================================================

    std::vector<int> GetActionKeyDataEx_Papyrus(RE::StaticFunctionTag*, int actionID) {
        std::vector<int> data;
        ActionInfoV3 info{};
        if (!InputManagerAPI_Impl::GetSingleton()->GetActionInfoV3(actionID, info)) {
            return data;
        }
        const auto& m = info.mapping;
        data = {
            static_cast<int>(m.pcMainKey), m.pcMainAction, m.pcMainTapCount,
            static_cast<int>(m.pcModifierKey), m.pcModAction, m.pcModTapCount,
            static_cast<int>(m.gamepadMainKey), m.gamepadMainAction, m.gamepadMainTapCount,
            static_cast<int>(m.gamepadModifierKey), m.gamepadModAction, m.gamepadModTapCount,
            m.gamepadGestureStick
        };
        return data;
    }

    bool UpdateActionMappingEx_Papyrus(RE::StaticFunctionTag*, int actionID,
        int pcMainKey, int pcMainAction, int pcMainTap, int pcModifierKey, int pcModAction, int pcModTap,
        int gamepadMainKey, int gamepadMainAction, int padMainTap, int gamepadModifierKey, int gamepadModAction, int padModTap,
        int gamepadGestureStick, RE::BSFixedString newName)
    {
        ActionInfoV3 info{};
        auto* api = InputManagerAPI_Impl::GetSingleton();
        if (!api->GetActionInfoV3(actionID, info)) return false;

        auto& m = info.mapping;
        if (!newName.empty()) m.name = newName.c_str();
        m.pcMainKey = static_cast<uint32_t>(pcMainKey);
        m.pcMainAction = pcMainAction;
        m.pcMainTapCount = pcMainTap;
        m.pcModifierKey = static_cast<uint32_t>(pcModifierKey);
        m.pcModAction = pcModAction;
        m.pcModTapCount = pcModTap;
        m.gamepadMainKey = static_cast<uint32_t>(gamepadMainKey);
        m.gamepadMainAction = gamepadMainAction;
        m.gamepadMainTapCount = padMainTap;
        m.gamepadModifierKey = static_cast<uint32_t>(gamepadModifierKey);
        m.gamepadModAction = gamepadModAction;
        m.gamepadModTapCount = padModTap;
        m.gamepadGestureStick = gamepadGestureStick;

        const auto result = api->UpdateActionMappingV3(actionID, info);
        if (!result.success) {
            logger::warn("[InputManager API] UpdateActionMappingEx refused for action {}: {}", actionID, result.message);
        }
        return result.success != 0;
    }

    std::vector<int> GetActionSequence_Papyrus(RE::StaticFunctionTag*, int actionID, bool isGamepad) {
        std::vector<int> data;
        ActionInfoV3 info{};
        if (!InputManagerAPI_Impl::GetSingleton()->GetActionInfoV3(actionID, info)) {
            return data;
        }
        const auto& sequence = isGamepad ? info.gamepadSequence : info.pcSequence;
        if (!sequence.enabled) {
            return data;
        }
        for (uint32_t i = 0; i < sequence.stepCount; ++i) {
            data.push_back(static_cast<int>(sequence.steps[i].key));
            data.push_back(sequence.steps[i].state);
            data.push_back(sequence.steps[i].count);
        }
        return data;
    }

    float GetActionSequenceStepGap_Papyrus(RE::StaticFunctionTag*, int actionID, bool isGamepad) {
        ActionInfoV3 info{};
        if (!InputManagerAPI_Impl::GetSingleton()->GetActionInfoV3(actionID, info)) {
            return -1.0f;
        }
        return isGamepad ? info.gamepadSequence.stepGap : info.pcSequence.stepGap;
    }

    bool SetActionSequence_Papyrus(RE::StaticFunctionTag*, int actionID, bool isGamepad, std::vector<int> steps, float stepGap) {
        const std::size_t minInts = static_cast<std::size_t>(kMinSequenceSteps) * 3;
        const std::size_t maxInts = static_cast<std::size_t>(kMaxSequenceSteps) * 3;
        if (steps.size() % 3 != 0 || steps.size() < minInts || steps.size() > maxInts) {
            logger::warn("[InputManager API] SetActionSequence: steps must be key/state/count triples (6 to 24 Ints).");
            return false;
        }
        ActionInfoV3 info{};
        auto* api = InputManagerAPI_Impl::GetSingleton();
        if (!api->GetActionInfoV3(actionID, info)) return false;

        auto& sequence = isGamepad ? info.gamepadSequence : info.pcSequence;
        sequence = {};
        sequence.enabled = 1;
        sequence.stepGap = stepGap;
        sequence.stepCount = static_cast<uint32_t>(steps.size() / 3);
        for (uint32_t i = 0; i < sequence.stepCount; ++i) {
            sequence.steps[i].key = static_cast<uint32_t>(std::max(steps[i * 3], 0));
            sequence.steps[i].state = steps[i * 3 + 1];
            sequence.steps[i].count = steps[i * 3 + 2];
        }

        const auto result = api->UpdateActionMappingV3(actionID, info);
        if (!result.success) {
            logger::warn("[InputManager API] SetActionSequence refused for action {}: {}", actionID, result.message);
        }
        return result.success != 0;
    }

    bool ClearActionSequence_Papyrus(RE::StaticFunctionTag*, int actionID, bool isGamepad) {
        ActionInfoV3 info{};
        auto* api = InputManagerAPI_Impl::GetSingleton();
        if (!api->GetActionInfoV3(actionID, info)) return false;

        auto& sequence = isGamepad ? info.gamepadSequence : info.pcSequence;
        sequence.enabled = 0;
        const auto result = api->UpdateActionMappingV3(actionID, info);
        if (!result.success) {
            logger::warn("[InputManager API] ClearActionSequence refused for action {}: {}", actionID, result.message);
        }
        return result.success != 0;
    }

    bool RegisterPapyrusFunctions(RE::BSScript::IVirtualMachine* vm) {
        // Funções Unificadas
        vm->RegisterFunction("GetInputCount", "InputManager", GetInputCount_Papyrus);
        vm->RegisterFunction("GetInputName", "InputManager", GetInputName_Papyrus);
        vm->RegisterFunction("CreateInput", "InputManager", CreateInput_Papyrus);
        vm->RegisterFunction("DeleteInput", "InputManager", DeleteInput_Papyrus);
        vm->RegisterFunction("UpdateListener", "InputManager", UpdateListener_Papyrus);
        vm->RegisterFunction("GetListeners", "InputManager", GetListeners_Papyrus);

        // Funções Específicas Action
        vm->RegisterFunction("GetActionKeyData", "InputManager", GetActionInfo_Papyrus);
        vm->RegisterFunction("UpdateActionMapping", "InputManager", UpdateActionMapping_Papyrus);
        vm->RegisterFunction("GetActionTimings", "InputManager", GetActionTimings_Papyrus);
        vm->RegisterFunction("UpdateActionTimings", "InputManager", UpdateActionTimings_Papyrus);

        // V3: Down/Up e sequências
        vm->RegisterFunction("GetActionKeyDataEx", "InputManager", GetActionKeyDataEx_Papyrus);
        vm->RegisterFunction("UpdateActionMappingEx", "InputManager", UpdateActionMappingEx_Papyrus);
        vm->RegisterFunction("GetActionSequence", "InputManager", GetActionSequence_Papyrus);
        vm->RegisterFunction("GetActionSequenceStepGap", "InputManager", GetActionSequenceStepGap_Papyrus);
        vm->RegisterFunction("SetActionSequence", "InputManager", SetActionSequence_Papyrus);
        vm->RegisterFunction("ClearActionSequence", "InputManager", ClearActionSequence_Papyrus);

        // Funções Específicas Motion
        vm->RegisterFunction("GetMotionSequence", "InputManager", GetMotionSequence_Papyrus);
        vm->RegisterFunction("GetMotionTimeWindow", "InputManager", GetMotionTimeWindow_Papyrus);
        vm->RegisterFunction("UpdateMotionMapping", "InputManager", UpdateMotionMapping_Papyrus);

        logger::info("[InputManager API] Papyrus APIs registradas com sucesso.");
        return true;
    }
}

struct ProcessInputQueueHook {
    static void thunk(RE::BSTEventSource<RE::InputEvent*>* a_dispatcher, RE::InputEvent* const* a_event) {
        a_event = InputEventHandler::Process(const_cast<RE::InputEvent**>(a_event));
        originalFunction(a_dispatcher, a_event);
    }
    static inline REL::Relocation<decltype(thunk)> originalFunction;

    static void install() {
        auto& trampoline = SKSE::GetTrampoline();
        // Hook na BSInputDeviceManager para capturar os inputs antes do jogo processar
        originalFunction = trampoline.write_call<5>(REL::RelocationID(67315, 68617, 67315).address() + REL::Relocate(0x7B, 0x7B, 0x81), thunk);
    }
};

// ==============================================================================
// 2. FUNÇÃO DE CALLBACK PARA O INPUT EVENT HANDLER
// ==============================================================================
// Criamos uma função estática com __stdcall para bater perfeitamente com o 
// typedef exigido no seu InputEventHandler.h e evitar erros de compilação.
bool __stdcall OnManagerInputReceived(RE::InputEvent* event) {
    return PluginLogic::KeyManager::GetSingleton()->ProcessInput(event);
}



void OnMessage(SKSE::MessagingInterface::Message* message) {
    if (message->type == SKSE::MessagingInterface::kDataLoaded) {
        ActionMenuUI::Register();
        SKSE::AllocTrampoline(14);
        ProcessInputQueueHook::install();
        InputEventHandler::Register(OnManagerInputReceived);
        OverlayRenderer::GetSingleton()->Install();
        PluginLogic::KeyManager::GetSingleton()->RegisterSink();
        //PluginLogic::GetMovementKeys();
        InstallWindowFocusHook();
    }
    else if (message->type == InputManagerAPI::kMessage_RequestAPI) {
        auto* api = static_cast<InputManagerAPI::IInputManager*>(
            InputManagerAPI::InputManagerAPI_Impl::GetSingleton());
        SKSE::GetMessagingInterface()->Dispatch(
            InputManagerAPI::kMessage_ProvideAPI,
            api,
            sizeof(api),
            message->sender
        );
        logger::info(
            "[InputManager API] V1 interface provided to mod: {}",
            message->sender);
    }
    else if (message->type == InputManagerAPI::kMessage_RequestAPIV2) {
        auto* api = static_cast<InputManagerAPI::IInputManagerV2*>(
            InputManagerAPI::InputManagerAPI_Impl::GetSingleton());
        SKSE::GetMessagingInterface()->Dispatch(
            InputManagerAPI::kMessage_ProvideAPIV2,
            api,
            sizeof(api),
            message->sender
        );
        logger::info(
            "[InputManager API] V2 interface provided to mod: {}",
            message->sender);
    }
    else if (message->type == InputManagerAPI::kMessage_RequestAPIV3) {
        auto* api = static_cast<InputManagerAPI::IInputManagerV3*>(
            InputManagerAPI::InputManagerAPI_Impl::GetSingleton());
        SKSE::GetMessagingInterface()->Dispatch(
            InputManagerAPI::kMessage_ProvideAPIV3,
            api,
            sizeof(api),
            message->sender
        );
        logger::info(
            "[InputManager API] V3 interface provided to mod: {}",
            message->sender);
    }
    else if (message->type == SKSE::MessagingInterface::kNewGame || message->type == SKSE::MessagingInterface::kPostLoadGame) {
        // FR-025: entradas anteriores ao carregamento não disparam nada.
        PluginLogic::KeyManager::GetSingleton()->ResetAllInputs();
    }
}

SKSEPluginLoad(const SKSE::LoadInterface *skse) {

    SetupLog();
    logger::info("Plugin loaded");
    SKSE::Init(skse);
    SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
    SKSE::GetPapyrusInterface()->Register(InputManagerAPI::RegisterPapyrusFunctions);
    return true;
}
