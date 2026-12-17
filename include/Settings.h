#pragma once
#include "SKSEMCP/SKSEMenuFramework.hpp"
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <iterator> 
#include <map>    
#include <cctype> 

// RapidJSON headers
#include <rapidjson/document.h>
#include <rapidjson/istreamwrapper.h>
#include <rapidjson/ostreamwrapper.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/FileWriteStream.h>
#include <rapidjson/FileReadStream.h>

#include "InputManager.h"
#include "Manager.h"
#include "InputLogic/SequenceTypes.h"

namespace ActionMenuUI {
    namespace fs = std::filesystem;

    // =========================================================================
    // FOLDER STRUCTURE
    // =========================================================================
    const std::string BASE_DIR = "Data/Viny Mods/Input Manager/";
    const std::string SETTINGS_PATH = BASE_DIR + "Settings.json";
    const std::string INPUTS_DIR = BASE_DIR + "Inputs/";
    const std::string GESTURES_DIR = BASE_DIR + "Gestures/";
    const std::string MOTIONS_DIR = BASE_DIR + "Motion Inputs/";
    const std::string CACHE_PATH = BASE_DIR + "IDCache.json";
    const std::string LANG_PATH = BASE_DIR + "Language.json";

    const std::string LEGACY_BASE_DIR = "Data/SKSE/Plugins/Input Manager/";
    const std::string LEGACY_SETTINGS_PATH = LEGACY_BASE_DIR + "Settings.json";
    const std::string LEGACY_INPUTS_DIR = LEGACY_BASE_DIR + "Inputs/";
    const std::string LEGACY_GESTURES_DIR = LEGACY_BASE_DIR + "Gestures/";
    const std::string LEGACY_MOTIONS_DIR = LEGACY_BASE_DIR + "Motion Inputs/";
    const std::string LEGACY_CACHE_PATH = LEGACY_BASE_DIR + "IDCache.json";
    const std::string LEGACY_LANG_PATH = LEGACY_BASE_DIR + "Language.json";

    inline void CopyLegacyFileIfMissing(const fs::path& targetPath, const fs::path& legacyPath) {
        try {
            if (!fs::exists(targetPath) && fs::exists(legacyPath)) {
                fs::create_directories(targetPath.parent_path());
                std::error_code ec;
                fs::copy_file(legacyPath, targetPath, fs::copy_options::skip_existing, ec);
                if (ec) {
                    logger::warn("[Input Manager] Could not migrate legacy file {}: {}",
                        legacyPath.string(), ec.message());
                }
            }
        }
        catch (...) {}
    }

    inline void CopyLegacyDirectoryFilesIfMissing(const fs::path& targetDir, const fs::path& legacyDir) {
        try {
            if (!fs::exists(legacyDir)) {
                return;
            }

            fs::create_directories(targetDir);
            for (const auto& entry : fs::recursive_directory_iterator(legacyDir)) {
                if (!entry.is_regular_file()) {
                    continue;
                }

                std::error_code relEc;
                const auto relativePath = fs::relative(entry.path(), legacyDir, relEc);
                if (relEc) {
                    continue;
                }

                const auto targetPath = targetDir / relativePath;
                if (fs::exists(targetPath)) {
                    continue;
                }

                fs::create_directories(targetPath.parent_path());
                std::error_code copyEc;
                fs::copy_file(entry.path(), targetPath, fs::copy_options::skip_existing, copyEc);
                if (copyEc) {
                    logger::warn("[Input Manager] Could not migrate legacy file {}: {}",
                        entry.path().string(), copyEc.message());
                }
            }
        }
        catch (...) {}
    }

    inline fs::path ResolveLoadFilePath(const fs::path& targetPath, const fs::path& legacyPath) {
        if (fs::exists(targetPath)) {
            return targetPath;
        }
        if (fs::exists(legacyPath)) {
            return legacyPath;
        }
        return targetPath;
    }

    inline bool DirectoryHasJsonFiles(const fs::path& dir) {
        try {
            if (!fs::exists(dir)) {
                return false;
            }

            for (const auto& entry : fs::directory_iterator(dir)) {
                if (entry.is_regular_file() && entry.path().extension() == ".json") {
                    return true;
                }
            }
        }
        catch (...) {}
        return false;
    }

    inline fs::path ResolveLoadDirectory(const fs::path& targetDir, const fs::path& legacyDir) {
        if (DirectoryHasJsonFiles(targetDir)) {
            return targetDir;
        }
        if (DirectoryHasJsonFiles(legacyDir)) {
            return legacyDir;
        }
        return targetDir;
    }

    inline void MigrateLegacySettings() {
        CopyLegacyFileIfMissing(SETTINGS_PATH, LEGACY_SETTINGS_PATH);
        CopyLegacyFileIfMissing(CACHE_PATH, LEGACY_CACHE_PATH);
        CopyLegacyFileIfMissing(LANG_PATH, LEGACY_LANG_PATH);
        CopyLegacyDirectoryFilesIfMissing(INPUTS_DIR, LEGACY_INPUTS_DIR);
        CopyLegacyDirectoryFilesIfMissing(GESTURES_DIR, LEGACY_GESTURES_DIR);
        CopyLegacyDirectoryFilesIfMissing(MOTIONS_DIR, LEGACY_MOTIONS_DIR);
    }

    inline std::unordered_map<std::string, std::string> LangMap;

    inline void LoadLanguage() {
        LangMap.clear();
        CopyLegacyFileIfMissing(LANG_PATH, LEGACY_LANG_PATH);
        const auto langPath = ResolveLoadFilePath(LANG_PATH, LEGACY_LANG_PATH);
        std::ifstream file(langPath, std::ios::binary);
        if (!file.is_open()) {
            logger::warn("[Input Manager] Language.json not found. Using default texts.");
            return;
        }

        std::stringstream buffer;
        buffer << file.rdbuf();
        std::string jsonStr = buffer.str();
        file.close();

        if (jsonStr.size() >= 3 && (unsigned char)jsonStr[0] == 0xEF &&
            (unsigned char)jsonStr[1] == 0xBB && (unsigned char)jsonStr[2] == 0xBF) {
            jsonStr.erase(0, 3);
        }

        rapidjson::Document doc;
        doc.Parse(jsonStr.c_str());

        if (doc.HasParseError()) return;

        if (doc.IsObject()) {
            for (auto itr = doc.MemberBegin(); itr != doc.MemberEnd(); ++itr) {
                if (itr->value.IsObject()) {
                    std::string category = itr->name.GetString();
                    for (auto jtr = itr->value.MemberBegin(); jtr != itr->value.MemberEnd(); ++jtr) {
                        if (jtr->value.IsString()) {
                            LangMap[category + "." + jtr->name.GetString()] = jtr->value.GetString();
                        }
                    }
                }
                else if (itr->value.IsString()) {
                    LangMap[itr->name.GetString()] = itr->value.GetString();
                }
            }
        }
    }

    inline const char* GetLoc(const std::string& key, const char* defaultVal) {
        auto it = LangMap.find(key);
        if (it != LangMap.end()) return it->second.c_str();
        return defaultVal;
    }

    inline std::map<std::string, int> actionCache;
    inline std::map<std::string, int> gestureCache;
    inline std::map<std::string, int> motionCache;

    // --- VARIÁVEIS GLOBAIS / CONFIGURAÇÕES ---
    inline bool showGestureTrail = true;
    inline float globalTapWindow = 0.35f;
    inline float globalHoldDuration = 0.30f;
    inline bool advancedMode = false;
    inline bool defaultActionsGenerated = false;
    inline bool showDebugLogs = false;
    inline bool useHook = false;

    // Movimentação PC para Motions
    inline int motionPC_Up = 0;
    inline int motionPC_Down = 0;
    inline int motionPC_Left = 0;
    inline int motionPC_Right = 0;

    // Mapeamento Teclado -> Gamepad para gravação
    inline int mappingPad_A = 0;
    inline int mappingPad_B = 0;
    inline int mappingPad_X = 0;
    inline int mappingPad_Y = 0;
    inline int mappingPad_RB = 0;
    inline int mappingPad_RT = 0;
    inline int mappingPad_LB = 0;
    inline int mappingPad_LT = 0;
    inline int mappingPad_Up = 0;
    inline int mappingPad_Down = 0;
    inline int mappingPad_Left = 0;
    inline int mappingPad_Right = 0;


    inline std::string SanitizeFileName(const std::string& input) {
        std::string output = input;
        std::string invalidChars = "<>:\"/\\|?*";
        for (char c : invalidChars) {
            output.erase(std::remove(output.begin(), output.end(), c), output.end());
        }
        if (output.empty() || output.find_first_not_of(' ') == std::string::npos) {
            output = GetLoc("common.unnamed_file", "Unnamed_File");
        }
        return output + ".json";
    }

    struct MovementEntry {
        char name[64] = "New Gesture";

        std::vector<GestureMath::Point2D> rawPoints;
        std::vector<GestureMath::Point2D> normalizedPoints;
        float requiredAccuracy = 0.80f;
        int targetActionID = -1;
    };

    inline std::vector<MovementEntry> movementList;

    enum class TapHoldOrder : int {
        kHoldThenTap = 0,
        kTapThenHold = 1
    };

    struct ActionEntry {
        char name[64] = "New Action";

        int pcMainKey = 0;
        int pcMainAction = 1;
        int pcMainTapCount = 1;
        int pcModifierKey = 0;
        int pcModAction = 0;
        int pcModTapCount = 1;
        int pcTapHoldOrder = static_cast<int>(TapHoldOrder::kHoldThenTap);

        int gamepadMainKey = 0;
        int gamepadMainAction = 1;
        int gamepadMainTapCount = 1;
        int gamepadModifierKey = 0;
        int gamepadModAction = 0;
        int gamepadModTapCount = 1;
        int gamepadTapHoldOrder = static_cast<int>(TapHoldOrder::kHoldThenTap);

        int gamepadGestureStick = 0;

        bool useCustomTimings = false;
        float holdDuration = 0.3f;
        float tapWindow = 0.35f;
        int gestureIndex = -1;

        // Modo sequência por dispositivo (R5). Com enabled = true, os campos
        // de combo daquele dispositivo ficam guardados, mas inativos.
        PluginLogic::SequenceConfig pcSequence;
        PluginLogic::SequenceConfig gamepadSequence;

        uint64_t editorUID = 0;
    };

    inline bool IsTriggerState(int state) {
        return state == 5 || state == 6;
    }

    inline std::vector<ActionEntry> actionList;
    inline std::vector<ActionEntry> savedActionList;
    inline float savedGlobalTapWindow = globalTapWindow;
    inline float savedGlobalHoldDuration = globalHoldDuration;
    inline bool savedAdvancedMode = advancedMode;
    inline bool savedActionListReady = false;
    inline bool savedActionSettingsReady = false;
    inline uint64_t nextActionEditorUID = 1;

    inline void EnsureActionEditorUIDs() {
        for (auto& action : actionList) {
            if (action.editorUID == 0) {
                action.editorUID = nextActionEditorUID++;
            }
        }
    }

    inline bool AreActionsEqual(const ActionEntry& left, const ActionEntry& right) {
        return std::strcmp(left.name, right.name) == 0 &&
            left.pcMainKey == right.pcMainKey &&
            left.pcMainAction == right.pcMainAction &&
            left.pcMainTapCount == right.pcMainTapCount &&
            left.pcModifierKey == right.pcModifierKey &&
            left.pcModAction == right.pcModAction &&
            left.pcModTapCount == right.pcModTapCount &&
            left.pcTapHoldOrder == right.pcTapHoldOrder &&
            left.gamepadMainKey == right.gamepadMainKey &&
            left.gamepadMainAction == right.gamepadMainAction &&
            left.gamepadMainTapCount == right.gamepadMainTapCount &&
            left.gamepadModifierKey == right.gamepadModifierKey &&
            left.gamepadModAction == right.gamepadModAction &&
            left.gamepadModTapCount == right.gamepadModTapCount &&
            left.gamepadTapHoldOrder == right.gamepadTapHoldOrder &&
            left.gamepadGestureStick == right.gamepadGestureStick &&
            left.useCustomTimings == right.useCustomTimings &&
            left.holdDuration == right.holdDuration &&
            left.tapWindow == right.tapWindow &&
            left.gestureIndex == right.gestureIndex &&
            left.pcSequence == right.pcSequence &&
            left.gamepadSequence == right.gamepadSequence;
    }

    inline void CaptureSavedActionList() {
        EnsureActionEditorUIDs();
        savedActionList = actionList;
        savedActionListReady = true;
    }

    inline void CaptureSavedActionSettings() {
        savedGlobalTapWindow = globalTapWindow;
        savedGlobalHoldDuration = globalHoldDuration;
        savedAdvancedMode = advancedMode;
        savedActionSettingsReady = true;
    }

    inline bool HasUnsavedActionChanges() {
        if (!savedActionListReady || !savedActionSettingsReady) {
            return false;
        }
        if (globalTapWindow != savedGlobalTapWindow ||
            globalHoldDuration != savedGlobalHoldDuration ||
            advancedMode != savedAdvancedMode ||
            actionList.size() != savedActionList.size()) {
            return true;
        }
        for (std::size_t i = 0; i < actionList.size(); ++i) {
            if (!AreActionsEqual(actionList[i], savedActionList[i])) {
                return true;
            }
        }
        return false;
    }

    inline bool IsActionDirty(std::size_t actionIndex) {
        if (!savedActionListReady || actionIndex >= actionList.size()) {
            return false;
        }
        EnsureActionEditorUIDs();
        const auto& action = actionList[actionIndex];
        const auto savedIt = std::find_if(
            savedActionList.begin(),
            savedActionList.end(),
            [&](const ActionEntry& saved) {
                return saved.editorUID == action.editorUID;
            });
        if (savedIt == savedActionList.end()) {
            return true;
        }
        const auto savedIndex = static_cast<std::size_t>(
            std::distance(savedActionList.begin(), savedIt));
        return savedIndex != actionIndex ||
            !AreActionsEqual(action, *savedIt);
    }

    inline bool IsTapHoldPair(int mainAction, int modifierAction) {
        return (mainAction == 1 && modifierAction == 2) ||
            (mainAction == 2 && modifierAction == 1);
    }

    struct TapSignature {
        int tapKey = 0;
        int tapCount = 0;
        int anchorKey = 0;
        int anchorAction = 0;
        int anchorTapCount = 1;
        int tapHoldOrder = 0;
    };

    inline TapSignature GetTapSignature(
        const ActionEntry& action,
        bool gamepad) {

        const int mainKey = gamepad ?
            action.gamepadMainKey : action.pcMainKey;
        const int mainAction = gamepad ?
            action.gamepadMainAction : action.pcMainAction;
        const int mainTaps = gamepad ?
            action.gamepadMainTapCount : action.pcMainTapCount;
        const int modifierKey = gamepad ?
            action.gamepadModifierKey : action.pcModifierKey;
        const int modifierAction = gamepad ?
            action.gamepadModAction : action.pcModAction;
        const int modifierTaps = gamepad ?
            action.gamepadModTapCount : action.pcModTapCount;
        const int order = gamepad ?
            action.gamepadTapHoldOrder : action.pcTapHoldOrder;

        if (mainAction == 1) {
            return {
                mainKey,
                std::max(mainTaps, 1),
                modifierKey,
                modifierAction,
                std::max(modifierTaps, 1),
                order
            };
        }
        if (modifierAction == 1) {
            return {
                modifierKey,
                std::max(modifierTaps, 1),
                mainKey,
                mainAction,
                std::max(mainTaps, 1),
                order
            };
        }
        return {};
    }

    inline bool HasHigherTapAlternative(
        std::size_t actionIndex,
        bool gamepad) {

        if (actionIndex >= actionList.size()) {
            return false;
        }
        const auto signature =
            GetTapSignature(actionList[actionIndex], gamepad);
        if (signature.tapKey == 0) {
            return false;
        }

        for (std::size_t i = 0; i < actionList.size(); ++i) {
            if (i == actionIndex) {
                continue;
            }
            const auto other = GetTapSignature(actionList[i], gamepad);
            if (other.tapKey == signature.tapKey &&
                other.anchorKey == signature.anchorKey &&
                other.anchorAction == signature.anchorAction &&
                (signature.anchorAction != 1 ||
                 other.anchorTapCount == signature.anchorTapCount) &&
                (signature.anchorAction != 2 ||
                 other.tapHoldOrder == signature.tapHoldOrder) &&
                other.tapCount > signature.tapCount) {
                return true;
            }
        }
        return false;
    }

    inline void RenderTapHoldOrderSelector(
        int& order,
        const char* widgetID) {

        order = std::clamp(order, 0, 1);
        const char* preview = order ==
            static_cast<int>(TapHoldOrder::kTapThenHold) ?
            GetLoc("action.order_tap_hold", "Tap -> Hold") :
            GetLoc("action.order_hold_tap", "Hold -> Tap");
        ImGuiMCP::TextDisabled("%s", GetLoc(
            "action.execution_order", "Execution Order"));
        ImGuiMCP::SetNextItemWidth(180.0f);
        if (ImGuiMCP::BeginCombo(widgetID, preview)) {
            if (ImGuiMCP::Selectable(
                    GetLoc("action.order_hold_tap", "Hold -> Tap"),
                    order == static_cast<int>(
                        TapHoldOrder::kHoldThenTap))) {
                order = static_cast<int>(TapHoldOrder::kHoldThenTap);
            }
            if (ImGuiMCP::Selectable(
                    GetLoc("action.order_tap_hold", "Tap -> Hold"),
                    order == static_cast<int>(
                        TapHoldOrder::kTapThenHold))) {
                order = static_cast<int>(TapHoldOrder::kTapThenHold);
            }
            ImGuiMCP::EndCombo();
        }
    }

    inline const PluginLogic::SequenceConfig& GetSequence(
        const ActionEntry& action,
        bool gamepad) {
        return gamepad ? action.gamepadSequence : action.pcSequence;
    }

    inline PluginLogic::SequenceConfig& GetSequence(
        ActionEntry& action,
        bool gamepad) {
        return gamepad ? action.gamepadSequence : action.pcSequence;
    }

    // Regra do portão de adiamento (R9), igual à usada pelo motor em
    // KeyManager::ApplySequences: binding simples sem modificador, mesma tecla
    // e estado do passo 0; para Tap, contagem menor ou igual à do passo.
    inline bool IsSequencePrefixSignature(
        int mainKey,
        int mainAction,
        int mainTapCount,
        int modifierKey,
        int modifierAction,
        const PluginLogic::SequenceStep& firstStep) {

        if (mainKey == 0 || (modifierKey != 0 && modifierAction != 0)) {
            return false;
        }
        if (static_cast<uint32_t>(mainKey) != firstStep.key ||
            mainAction != firstStep.state) {
            return false;
        }
        return mainAction != PluginLogic::kStepStateTap ||
            std::max(mainTapCount, 1) <= firstStep.count;
    }

    // Supressão no último passo (R9): quando a sequência completa num passo
    // (tecla K, estado S), bindings simples de K com o estado S não disparam.
    inline bool IsSequenceSuppressedSignature(
        int mainKey,
        int mainAction,
        const PluginLogic::SequenceStep& lastStep) {
        return mainKey != 0 &&
            static_cast<uint32_t>(mainKey) == lastStep.key &&
            mainAction == lastStep.state;
    }

    inline void RenderInputBehaviorNotices(
        const ActionEntry& action,
        std::size_t actionIndex,
        bool gamepad) {

        // Em modo sequência os campos de combo estão inativos: nenhum aviso
        // de combo se aplica a este dispositivo.
        if (GetSequence(action, gamepad).enabled) {
            return;
        }

        const int mainAction = gamepad ?
            action.gamepadMainAction : action.pcMainAction;
        const int modifierAction = gamepad ?
            action.gamepadModAction : action.pcModAction;
        const int modifierKey = gamepad ?
            action.gamepadModifierKey : action.pcModifierKey;
        const int order = gamepad ?
            action.gamepadTapHoldOrder : action.pcTapHoldOrder;
        const float tapWindow = action.useCustomTimings ?
            action.tapWindow : globalTapWindow;
        const float holdDuration = action.useCustomTimings ?
            action.holdDuration : globalHoldDuration;

        std::vector<std::pair<bool, std::string>> notices;
        char buffer[512];
        if (modifierKey != 0 &&
            IsTapHoldPair(mainAction, modifierAction)) {
            if (order == static_cast<int>(
                    TapHoldOrder::kTapThenHold)) {
                snprintf(
                    buffer,
                    sizeof(buffer),
                    GetLoc(
                        "action.behavior_tap_hold",
                        "Tap -> Hold: complete the exact taps, start Hold within %.2fs, then keep it for %.2fs."),
                    tapWindow,
                    holdDuration);
            }
            else {
                snprintf(
                    buffer,
                    sizeof(buffer),
                    GetLoc(
                        "action.behavior_hold_tap",
                        "Hold -> Tap: keep Hold active for %.2fs before completing the exact taps. Release follows Hold."),
                    holdDuration);
            }
            notices.emplace_back(false, buffer);
        }
        else if (modifierKey != 0 &&
            ((mainAction == 1 && modifierAction == 4) ||
             (mainAction == 4 && modifierAction == 1))) {
            notices.emplace_back(
                false,
                GetLoc(
                    "action.behavior_tap_press",
                    "Tap + Press accepts either order within the tap window. Press controls the release."));
        }
        else if (modifierKey != 0 &&
            mainAction == 1 && modifierAction == 1) {
            notices.emplace_back(
                false,
                GetLoc(
                    "action.behavior_tap_tap",
                    "Tap + Tap accepts either order and requires the exact tap count on both keys."));
        }

        if (modifierAction == 3) {
            notices.emplace_back(
                false,
                gamepad ?
                    GetLoc(
                        "action.behavior_gesture_pad",
                        "Gesture: hold the main input and draw with the selected thumbstick.") :
                    GetLoc(
                        "action.behavior_gesture_pc",
                        "Gesture: hold the main input while drawing the configured movement."));
        }
        if (HasHigherTapAlternative(actionIndex, gamepad)) {
            notices.emplace_back(
                true,
                GetLoc(
                    "action.behavior_tap_wait",
                    "This tap waits only while a higher tap count can still complete."));
        }

        const int mainCount = gamepad ?
            action.gamepadMainTapCount : action.pcMainTapCount;
        if (mainAction == 5) {
            snprintf(
                buffer,
                sizeof(buffer),
                GetLoc(
                    "action.behavior_down",
                    "Down: fires on the press number %d within %.2fs, without waiting for release. Release follows the key."),
                std::max(mainCount, 1),
                tapWindow);
            notices.emplace_back(false, buffer);
        }
        else if (mainAction == 6) {
            snprintf(
                buffer,
                sizeof(buffer),
                GetLoc(
                    "action.behavior_up",
                    "Up: fires on the release number %d within %.2fs. No release event."),
                std::max(mainCount, 1),
                tapWindow);
            notices.emplace_back(false, buffer);
        }

        // Arbitragem com sequências de OUTRAS ações (R9, Princípio V).
        const int mainKey = gamepad ?
            action.gamepadMainKey : action.pcMainKey;
        std::string waitNames;
        std::string suppressNames;
        for (std::size_t other = 0; other < actionList.size(); ++other) {
            if (other == actionIndex) {
                continue;
            }
            const auto& sequence = GetSequence(actionList[other], gamepad);
            if (!sequence.enabled || sequence.steps.size() <
                    static_cast<std::size_t>(PluginLogic::kMinSequenceSteps)) {
                continue;
            }
            const std::string otherName = actionList[other].name;
            if (IsSequencePrefixSignature(
                    mainKey,
                    mainAction,
                    mainCount,
                    modifierKey,
                    modifierAction,
                    sequence.steps.front())) {
                waitNames += (waitNames.empty() ? "" : ", ") + otherName;
            }
            if (IsSequenceSuppressedSignature(
                    mainKey,
                    mainAction,
                    sequence.steps.back())) {
                suppressNames += (suppressNames.empty() ? "" : ", ") + otherName;
            }
        }
        if (!waitNames.empty()) {
            snprintf(
                buffer,
                sizeof(buffer),
                GetLoc(
                    "action.behavior_seq_wait",
                    "This input waits while sequence '%s' can still complete."),
                waitNames.c_str());
            notices.emplace_back(true, buffer);
        }
        if (!suppressNames.empty()) {
            snprintf(
                buffer,
                sizeof(buffer),
                GetLoc(
                    "action.behavior_seq_suppress",
                    "Does not fire when sequence '%s' completes on this input."),
                suppressNames.c_str());
            notices.emplace_back(true, buffer);
        }

        for (const auto& [warning, text] : notices) {
            ImGuiMCP::Spacing();
            if (warning) {
                ImGuiMCP::TextColored(
                    { 1.0f, 0.8f, 0.2f, 1.0f }, "%s", "!");
            }
            else {
                ImGuiMCP::TextColored(
                    { 0.45f, 0.75f, 1.0f, 1.0f }, "%s", "i");
            }
            ImGuiMCP::SameLine();
            ImGuiMCP::TextWrapped("%s", text.c_str());
        }
    }

    inline const char* GetStateName(int state) {
        switch (state) {
        case 0: return GetLoc("state.ignore", "Ignore");
        case 1: return GetLoc("state.tap", "Tap");
        case 2: return GetLoc("state.hold", "Hold");
        case 3: return GetLoc("state.gesture", "Gesture");
        case 4: return GetLoc("state.press", "Press");
        case 5: return GetLoc("state.down", "Down");
        case 6: return GetLoc("state.up", "Up");
        }
        return GetLoc("common.unknown", "Unknown");
    }

    constexpr uint32_t MOUSE_OFFSET = 256;
    constexpr uint32_t GAMEPAD_OFFSET = 266;

    struct MotionEntry {
        char name[64] = "New Motion";
        std::vector<uint32_t> pcSequence;
        std::vector<uint32_t> padSequence;
        float timeWindow = 2.0f;
    };
    inline std::vector<MotionEntry> motionList;
    inline std::vector<std::string> loadedMotionFiles;

    // --- KEY LISTS ---
    inline const char* pcKeyNames[] = {
        "None",
        "Mouse 1 (Left)", "Mouse 2 (Right)", "Mouse 3 (Middle)", "Mouse 4", "Mouse 5", "Mouse 6", "Mouse 7", "Mouse 8",
        "Mouse Wheel Up", "Mouse Wheel Down",
        "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
        "1", "2", "3", "4", "5", "6", "7", "8", "9", "0",
        "Minus ( - )", "Equals ( = )", "Bracket Left ( [ )", "Bracket Right ( ] )", "Semicolon ( ; )", "Apostrophe ( ' )", "Tilde ( ~ )", "Backslash ( \\ )", "Comma ( , )", "Period ( . )", "Slash ( / )",
        "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
        "Esc", "Tab", "Caps Lock", "Shift (Left)", "Shift (Right)", "Ctrl (Left)", "Ctrl (Right)", "Alt (Left)", "Alt (Right)",
        "Space", "Enter", "Backspace", "Print Screen", "Scroll Lock", "Pause", "Num Lock",
        "Up Arrow", "Down Arrow", "Left Arrow", "Right Arrow", "Insert", "Delete", "Home", "End", "Page Up", "Page Down",
        "Num 0", "Num 1", "Num 2", "Num 3", "Num 4", "Num 5", "Num 6", "Num 7", "Num 8", "Num 9",
        "Num +", "Num -", "Num *", "Num /", "Num Enter", "Num Dot"
    };

    inline const int pcKeyIDs[] = {
        0,
        RE::BSWin32MouseDevice::Keys::kLeftButton + MOUSE_OFFSET, RE::BSWin32MouseDevice::Keys::kRightButton + MOUSE_OFFSET,
        RE::BSWin32MouseDevice::Keys::kMiddleButton + MOUSE_OFFSET, RE::BSWin32MouseDevice::Keys::kButton3 + MOUSE_OFFSET,
        RE::BSWin32MouseDevice::Keys::kButton4 + MOUSE_OFFSET, RE::BSWin32MouseDevice::Keys::kButton5 + MOUSE_OFFSET,
        RE::BSWin32MouseDevice::Keys::kButton6 + MOUSE_OFFSET, RE::BSWin32MouseDevice::Keys::kButton7 + MOUSE_OFFSET,
        RE::BSWin32MouseDevice::Keys::kWheelUp + MOUSE_OFFSET, RE::BSWin32MouseDevice::Keys::kWheelDown + MOUSE_OFFSET,
        RE::BSKeyboardDevice::Keys::kA, RE::BSKeyboardDevice::Keys::kB, RE::BSKeyboardDevice::Keys::kC, RE::BSKeyboardDevice::Keys::kD,
        RE::BSKeyboardDevice::Keys::kE, RE::BSKeyboardDevice::Keys::kF, RE::BSKeyboardDevice::Keys::kG, RE::BSKeyboardDevice::Keys::kH,
        RE::BSKeyboardDevice::Keys::kI, RE::BSKeyboardDevice::Keys::kJ, RE::BSKeyboardDevice::Keys::kK, RE::BSKeyboardDevice::Keys::kL,
        RE::BSKeyboardDevice::Keys::kM, RE::BSKeyboardDevice::Keys::kN, RE::BSKeyboardDevice::Keys::kO, RE::BSKeyboardDevice::Keys::kP,
        RE::BSKeyboardDevice::Keys::kQ, RE::BSKeyboardDevice::Keys::kR, RE::BSKeyboardDevice::Keys::kS, RE::BSKeyboardDevice::Keys::kT,
        RE::BSKeyboardDevice::Keys::kU, RE::BSKeyboardDevice::Keys::kV, RE::BSKeyboardDevice::Keys::kW, RE::BSKeyboardDevice::Keys::kX,
        RE::BSKeyboardDevice::Keys::kY, RE::BSKeyboardDevice::Keys::kZ,
        RE::BSKeyboardDevice::Keys::kNum1, RE::BSKeyboardDevice::Keys::kNum2, RE::BSKeyboardDevice::Keys::kNum3, RE::BSKeyboardDevice::Keys::kNum4,
        RE::BSKeyboardDevice::Keys::kNum5, RE::BSKeyboardDevice::Keys::kNum6, RE::BSKeyboardDevice::Keys::kNum7, RE::BSKeyboardDevice::Keys::kNum8,
        RE::BSKeyboardDevice::Keys::kNum9, RE::BSKeyboardDevice::Keys::kNum0,
        RE::BSKeyboardDevice::Keys::kMinus, RE::BSKeyboardDevice::Keys::kEquals, RE::BSKeyboardDevice::Keys::kBracketLeft,
        RE::BSKeyboardDevice::Keys::kBracketRight, RE::BSKeyboardDevice::Keys::kSemicolon, RE::BSKeyboardDevice::Keys::kApostrophe,
        RE::BSKeyboardDevice::Keys::kTilde, RE::BSKeyboardDevice::Keys::kBackslash, RE::BSKeyboardDevice::Keys::kComma,
        RE::BSKeyboardDevice::Keys::kPeriod, RE::BSKeyboardDevice::Keys::kSlash,
        RE::BSKeyboardDevice::Keys::kF1, RE::BSKeyboardDevice::Keys::kF2, RE::BSKeyboardDevice::Keys::kF3, RE::BSKeyboardDevice::Keys::kF4,
        RE::BSKeyboardDevice::Keys::kF5, RE::BSKeyboardDevice::Keys::kF6, RE::BSKeyboardDevice::Keys::kF7, RE::BSKeyboardDevice::Keys::kF8,
        RE::BSKeyboardDevice::Keys::kF9, RE::BSKeyboardDevice::Keys::kF10, RE::BSKeyboardDevice::Keys::kF11, RE::BSKeyboardDevice::Keys::kF12,
        RE::BSKeyboardDevice::Keys::kEscape, RE::BSKeyboardDevice::Keys::kTab, RE::BSKeyboardDevice::Keys::kCapsLock,
        RE::BSKeyboardDevice::Keys::kLeftShift, RE::BSKeyboardDevice::Keys::kRightShift,
        RE::BSKeyboardDevice::Keys::kLeftControl, RE::BSKeyboardDevice::Keys::kRightControl,
        RE::BSKeyboardDevice::Keys::kLeftAlt, RE::BSKeyboardDevice::Keys::kRightAlt,
        RE::BSKeyboardDevice::Keys::kSpacebar, RE::BSKeyboardDevice::Keys::kEnter, RE::BSKeyboardDevice::Keys::kBackspace,
        RE::BSKeyboardDevice::Keys::kPrintScreen, RE::BSKeyboardDevice::Keys::kScrollLock, RE::BSKeyboardDevice::Keys::kPause,
        RE::BSKeyboardDevice::Keys::kNumLock,
        RE::BSKeyboardDevice::Keys::kUp, RE::BSKeyboardDevice::Keys::kDown, RE::BSKeyboardDevice::Keys::kLeft, RE::BSKeyboardDevice::Keys::kRight,
        RE::BSKeyboardDevice::Keys::kInsert, RE::BSKeyboardDevice::Keys::kDelete, RE::BSKeyboardDevice::Keys::kHome, RE::BSKeyboardDevice::Keys::kEnd,
        RE::BSKeyboardDevice::Keys::kPageUp, RE::BSKeyboardDevice::Keys::kPageDown,
        RE::BSKeyboardDevice::Keys::kKP_0, RE::BSKeyboardDevice::Keys::kKP_1, RE::BSKeyboardDevice::Keys::kKP_2, RE::BSKeyboardDevice::Keys::kKP_3,
        RE::BSKeyboardDevice::Keys::kKP_4, RE::BSKeyboardDevice::Keys::kKP_5, RE::BSKeyboardDevice::Keys::kKP_6, RE::BSKeyboardDevice::Keys::kKP_7,
        RE::BSKeyboardDevice::Keys::kKP_8, RE::BSKeyboardDevice::Keys::kKP_9,
        RE::BSKeyboardDevice::Keys::kKP_Plus, RE::BSKeyboardDevice::Keys::kKP_Subtract, RE::BSKeyboardDevice::Keys::kKP_Multiply,
        RE::BSKeyboardDevice::Keys::kKP_Divide, RE::BSKeyboardDevice::Keys::kKP_Enter, RE::BSKeyboardDevice::Keys::kKP_Decimal
    };

    inline const char* gamepadKeyNames[] = {
        "None",
        "D-Pad Up", "D-Pad Down", "D-Pad Left", "D-Pad Right",
        "Start / Options", "Back / Share / Select", "LS / L3 (Left Stick)", "RS / R3 (Right Stick)",
        "LB / L1 (Left Bumper)", "RB / R1 (Right Bumper)",
        "LT / L2 (Left Trigger)", "RT / R2 (Right Trigger)",
        "A / Cross", "B / Circle", "X / Square", "Y / Triangle"
    };

    inline const int gamepadKeyIDs[] = {
        0,
        RE::BSWin32GamepadDevice::Keys::kUp + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kDown + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kLeft + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kRight + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kStart + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kBack + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kLeftThumb + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kRightThumb + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kLeftShoulder + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kRightShoulder + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kLeftTrigger + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kRightTrigger + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kA + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kB + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kX + GAMEPAD_OFFSET,
        RE::BSWin32GamepadDevice::Keys::kY + GAMEPAD_OFFSET
    };

    inline int GetIndexFromID(int id, const int* idArray, int arraySize) {
        for (int i = 0; i < arraySize; i++) {
            if (idArray[i] == id) return i;
        }
        return 0;
    }

    inline void SyncActionsWithEngine() {
        auto keyManager = PluginLogic::KeyManager::GetSingleton();
        keyManager->ClearBindings();

        for (size_t i = 0; i < actionList.size(); ++i) {
            const auto& entry = actionList[i];
            const bool pcSequenceActive = entry.pcSequence.enabled &&
                PluginLogic::ValidateSequence(entry.pcSequence, false).Ok();
            const bool padSequenceActive = entry.gamepadSequence.enabled &&
                PluginLogic::ValidateSequence(entry.gamepadSequence, true).Ok();
            if (entry.pcMainKey == 0 && entry.gamepadMainKey == 0 &&
                !pcSequenceActive && !padSequenceActive) continue;

            const float effectiveHold = entry.useCustomTimings ? entry.holdDuration : globalHoldDuration;
            const float effectiveTap = entry.useCustomTimings ? entry.tapWindow : globalTapWindow;

            // Down/Up aceitam só Ignore/Hold/Press como modificador (R3).
            auto sanitizeModifier = [](int mainAction, int modAction) {
                if (IsTriggerState(mainAction) && (modAction == 1 || modAction == 3 || IsTriggerState(modAction))) {
                    return 0;
                }
                return modAction;
            };

            auto makeSequenceDef = [&](const PluginLogic::SequenceConfig& config, bool isGamepad) {
                PluginLogic::SequenceDef def;
                def.isGamepad = isGamepad;
                def.steps = config.steps;
                for (auto& step : def.steps) {
                    if (step.state != PluginLogic::kStepStateTap) step.count = 1;
                }
                def.stepGap = config.stepGap > 0.0f ? config.stepGap : effectiveTap;
                def.tapWindow = effectiveTap;
                def.holdDuration = effectiveHold;
                return def;
            };

            auto createCallback = [](int id, const std::string& name, const std::string& source) {
                return [id, name, source]() {
                    if (showDebugLogs) {
                        std::string mensagemDebug = std::string(GetLoc("debug.action_triggered", "Action triggered: ")) + name + " " + GetLoc("common.via", "via") + " " + source;
                        logger::info("[SUCCESS] {}", mensagemDebug);
                        RE::SendHUDMessage::ShowHUDMessage(mensagemDebug.c_str());
                    }
                    InputManagerAPI::SendActionTriggeredEvent(id, name);
                    };
                };

            auto createReleaseCallback = [](int id, const std::string& name, const std::string& source) {
                return [id, name, source]() {
                    if (showDebugLogs) {
                        std::string mensagemDebug = std::string(GetLoc("debug.action_released", "Action released: ")) + name + " " + GetLoc("common.via", "via") + " " + source;
                        logger::info("[SUCCESS] {}", mensagemDebug);
                        RE::SendHUDMessage::ShowHUDMessage(mensagemDebug.c_str());
                    }
                    InputManagerAPI::SendActionReleasedEvent(id, name);
                    };
                };

            if (pcSequenceActive) {
                keyManager->RegisterSequence(std::to_string(i) + "_PC_SEQ",
                    makeSequenceDef(entry.pcSequence, false),
                    createCallback(static_cast<int>(i), entry.name, "PC Sequence"),
                    createReleaseCallback(static_cast<int>(i), entry.name, "PC Sequence"));
            }
            else if (entry.pcMainKey != 0 && entry.pcMainAction != 0) {
                const int pcModAction = sanitizeModifier(entry.pcMainAction, entry.pcModAction);
                PluginLogic::ComboKey pcCombo;
                pcCombo.mainKey = entry.pcMainKey;
                pcCombo.mainActionType = static_cast<PluginLogic::ActionState>(entry.pcMainAction);
                pcCombo.mainTapCount = IsTriggerState(entry.pcMainAction) ?
                    std::clamp(entry.pcMainTapCount, 1, 10) : entry.pcMainTapCount;
                pcCombo.modifierKey = pcModAction == 0 && IsTriggerState(entry.pcMainAction) ? 0 : entry.pcModifierKey;
                pcCombo.modifierActionType = pcCombo.modifierKey != 0 || pcModAction == 3 ?
                    static_cast<PluginLogic::ActionState>(pcModAction) : PluginLogic::ActionState::kIgnored;
                pcCombo.modTapCount = entry.pcModTapCount;
                pcCombo.tapBeforeHold =
                    entry.pcTapHoldOrder ==
                    static_cast<int>(TapHoldOrder::kTapThenHold);

                pcCombo.useCustomTimings = entry.useCustomTimings;
                pcCombo.holdDuration = entry.useCustomTimings ? entry.holdDuration : globalHoldDuration;
                pcCombo.tapWindow = entry.useCustomTimings ? entry.tapWindow : globalTapWindow;
                pcCombo.gestureIndex = entry.gestureIndex;
                pcCombo.isGamepad = false;

                keyManager->RegisterAction(std::to_string(i) + "_PC", pcCombo,
                    createCallback(static_cast<int>(i), entry.name, "PC"),
                    createReleaseCallback(static_cast<int>(i), entry.name, "PC"));
            }

            if (padSequenceActive) {
                keyManager->RegisterSequence(std::to_string(i) + "_PAD_SEQ",
                    makeSequenceDef(entry.gamepadSequence, true),
                    createCallback(static_cast<int>(i), entry.name, "Gamepad Sequence"),
                    createReleaseCallback(static_cast<int>(i), entry.name, "Gamepad Sequence"));
            }
            else if (entry.gamepadMainKey != 0 && entry.gamepadMainAction != 0) {
                const int padModAction = sanitizeModifier(entry.gamepadMainAction, entry.gamepadModAction);
                PluginLogic::ComboKey padCombo;
                padCombo.mainKey = entry.gamepadMainKey;
                padCombo.mainActionType = static_cast<PluginLogic::ActionState>(entry.gamepadMainAction);
                padCombo.mainTapCount = IsTriggerState(entry.gamepadMainAction) ?
                    std::clamp(entry.gamepadMainTapCount, 1, 10) : entry.gamepadMainTapCount;
                padCombo.modifierKey = padModAction == 0 && IsTriggerState(entry.gamepadMainAction) ? 0 : entry.gamepadModifierKey;
                padCombo.modifierActionType = padCombo.modifierKey != 0 || padModAction == 3 ?
                    static_cast<PluginLogic::ActionState>(padModAction) : PluginLogic::ActionState::kIgnored;
                padCombo.modTapCount = entry.gamepadModTapCount;
                padCombo.tapBeforeHold =
                    entry.gamepadTapHoldOrder ==
                    static_cast<int>(TapHoldOrder::kTapThenHold);

                padCombo.useCustomTimings = entry.useCustomTimings;
                padCombo.holdDuration = entry.useCustomTimings ? entry.holdDuration : globalHoldDuration;
                padCombo.tapWindow = entry.useCustomTimings ? entry.tapWindow : globalTapWindow;
                padCombo.gestureIndex = entry.gestureIndex;
                padCombo.gamepadGestureStick = entry.gamepadGestureStick;
                padCombo.isGamepad = true;

                keyManager->RegisterAction(std::to_string(i) + "_PAD", padCombo,
                    createCallback(static_cast<int>(i), entry.name, "Gamepad"),
                    createReleaseCallback(static_cast<int>(i), entry.name, "Gamepad"));
            }
        }
        keyManager->SortBindings();
    }

    inline std::vector<std::string> loadedInputFiles;
    inline std::vector<std::string> loadedGestureFiles;

    inline void LoadSettingsFromJson() {
        CopyLegacyFileIfMissing(SETTINGS_PATH, LEGACY_SETTINGS_PATH);
        const auto targetPath = ResolveLoadFilePath(SETTINGS_PATH, LEGACY_SETTINGS_PATH);
        try {
            std::ifstream ifs(targetPath);
            if (!ifs.is_open()) return;
            rapidjson::IStreamWrapper isw(ifs);
            rapidjson::Document doc;
            doc.ParseStream(isw);
            ifs.close();
            if (doc.HasParseError() || !doc.IsObject()) return;

            if (doc.HasMember("showGestureTrail")) showGestureTrail = doc["showGestureTrail"].GetBool();
            if (doc.HasMember("globalTapWindow")) globalTapWindow = doc["globalTapWindow"].GetFloat();
            if (doc.HasMember("globalHoldDuration")) globalHoldDuration = doc["globalHoldDuration"].GetFloat();
            if (doc.HasMember("advancedMode")) advancedMode = doc["advancedMode"].GetBool();
            if (doc.HasMember("defaultActionsGenerated")) defaultActionsGenerated = doc["defaultActionsGenerated"].GetBool();
            if (doc.HasMember("showDebugLogs")) showDebugLogs = doc["showDebugLogs"].GetBool();

            if (doc.HasMember("useHook")) useHook = doc["useHook"].GetBool();

            if (doc.HasMember("motionPC_Up")) motionPC_Up = doc["motionPC_Up"].GetInt();
            if (doc.HasMember("motionPC_Down")) motionPC_Down = doc["motionPC_Down"].GetInt();
            if (doc.HasMember("motionPC_Left")) motionPC_Left = doc["motionPC_Left"].GetInt();
            if (doc.HasMember("motionPC_Right")) motionPC_Right = doc["motionPC_Right"].GetInt();

            if (doc.HasMember("mappingPad_A")) mappingPad_A = doc["mappingPad_A"].GetInt();
            if (doc.HasMember("mappingPad_B")) mappingPad_B = doc["mappingPad_B"].GetInt();
            if (doc.HasMember("mappingPad_X")) mappingPad_X = doc["mappingPad_X"].GetInt();
            if (doc.HasMember("mappingPad_Y")) mappingPad_Y = doc["mappingPad_Y"].GetInt();
            if (doc.HasMember("mappingPad_RB")) mappingPad_RB = doc["mappingPad_RB"].GetInt();
            if (doc.HasMember("mappingPad_RT")) mappingPad_RT = doc["mappingPad_RT"].GetInt();
            if (doc.HasMember("mappingPad_LB")) mappingPad_LB = doc["mappingPad_LB"].GetInt();
            if (doc.HasMember("mappingPad_LT")) mappingPad_LT = doc["mappingPad_LT"].GetInt();
            if (doc.HasMember("mappingPad_Up")) mappingPad_Up = doc["mappingPad_Up"].GetInt();
            if (doc.HasMember("mappingPad_Down")) mappingPad_Down = doc["mappingPad_Down"].GetInt();
            if (doc.HasMember("mappingPad_Left")) mappingPad_Left = doc["mappingPad_Left"].GetInt();
            if (doc.HasMember("mappingPad_Right")) mappingPad_Right = doc["mappingPad_Right"].GetInt();
            CaptureSavedActionSettings();
        }
        catch (...) {}
    }

    inline void SaveSettingsToJson() {
        try {
            fs::create_directories(BASE_DIR);
            rapidjson::Document doc;
            doc.SetObject();
            auto& allocator = doc.GetAllocator();

            doc.AddMember("showGestureTrail", showGestureTrail, allocator);
            doc.AddMember("globalTapWindow", globalTapWindow, allocator);
            doc.AddMember("globalHoldDuration", globalHoldDuration, allocator);
            doc.AddMember("advancedMode", advancedMode, allocator);
            doc.AddMember("defaultActionsGenerated", defaultActionsGenerated, allocator);
            doc.AddMember("showDebugLogs", showDebugLogs, allocator);

            doc.AddMember("useHook", useHook, allocator);

            doc.AddMember("motionPC_Up", motionPC_Up, allocator);
            doc.AddMember("motionPC_Down", motionPC_Down, allocator);
            doc.AddMember("motionPC_Left", motionPC_Left, allocator);
            doc.AddMember("motionPC_Right", motionPC_Right, allocator);

            doc.AddMember("mappingPad_A", mappingPad_A, allocator);
            doc.AddMember("mappingPad_B", mappingPad_B, allocator);
            doc.AddMember("mappingPad_X", mappingPad_X, allocator);
            doc.AddMember("mappingPad_Y", mappingPad_Y, allocator);
            doc.AddMember("mappingPad_RB", mappingPad_RB, allocator);
            doc.AddMember("mappingPad_RT", mappingPad_RT, allocator);
            doc.AddMember("mappingPad_LB", mappingPad_LB, allocator);
            doc.AddMember("mappingPad_LT", mappingPad_LT, allocator);
            doc.AddMember("mappingPad_Up", mappingPad_Up, allocator);
            doc.AddMember("mappingPad_Down", mappingPad_Down, allocator);
            doc.AddMember("mappingPad_Left", mappingPad_Left, allocator);
            doc.AddMember("mappingPad_Right", mappingPad_Right, allocator);

            std::ofstream ofs(SETTINGS_PATH);
            rapidjson::OStreamWrapper osw(ofs);
            rapidjson::PrettyWriter<rapidjson::OStreamWrapper> writer(osw);
            doc.Accept(writer);
            CaptureSavedActionSettings();
        }
        catch (...) {}
    }

    inline void LoadCacheFromJson() {
        actionCache.clear(); gestureCache.clear(); motionCache.clear();
        CopyLegacyFileIfMissing(CACHE_PATH, LEGACY_CACHE_PATH);
        try {
            const auto cachePath = ResolveLoadFilePath(CACHE_PATH, LEGACY_CACHE_PATH);
            std::ifstream ifs(cachePath);
            if (!ifs.is_open()) return;
            rapidjson::IStreamWrapper isw(ifs);
            rapidjson::Document doc;
            doc.ParseStream(isw);
            ifs.close();

            if (doc.IsObject()) {
                if (doc.HasMember("Actions") && doc["Actions"].IsObject()) {
                    for (auto& m : doc["Actions"].GetObj()) actionCache[m.name.GetString()] = m.value.GetInt();
                }
                if (doc.HasMember("Gestures") && doc["Gestures"].IsObject()) {
                    for (auto& m : doc["Gestures"].GetObj()) gestureCache[m.name.GetString()] = m.value.GetInt();
                }
                if (doc.HasMember("Motions") && doc["Motions"].IsObject()) {
                    for (auto& m : doc["Motions"].GetObj()) motionCache[m.name.GetString()] = m.value.GetInt();
                }
            }
        }
        catch (...) {}
    }

    inline void SaveCacheToJson() {
        try {
            fs::create_directories(BASE_DIR);
            rapidjson::Document doc;
            doc.SetObject();
            auto& alloc = doc.GetAllocator();

            rapidjson::Value actionsObj(rapidjson::kObjectType);
            for (size_t i = 0; i < actionList.size(); ++i) {
                actionsObj.AddMember(rapidjson::StringRef(actionList[i].name), static_cast<int>(i), alloc);
            }
            doc.AddMember("Actions", actionsObj, alloc);

            rapidjson::Value gesturesObj(rapidjson::kObjectType);
            for (size_t i = 0; i < movementList.size(); ++i) {
                gesturesObj.AddMember(rapidjson::StringRef(movementList[i].name), static_cast<int>(i), alloc);
            }
            doc.AddMember("Gestures", gesturesObj, alloc);

            rapidjson::Value motionsObj(rapidjson::kObjectType);
            for (size_t i = 0; i < motionList.size(); ++i) {
                motionsObj.AddMember(rapidjson::StringRef(motionList[i].name), static_cast<int>(i), alloc);
            }
            doc.AddMember("Motions", motionsObj, alloc);

            std::ofstream ofs(CACHE_PATH);
            rapidjson::OStreamWrapper osw(ofs);
            rapidjson::PrettyWriter<rapidjson::OStreamWrapper> writer(osw);
            doc.Accept(writer);
        }
        catch (...) {}
    }

    // contracts/actions-json.md: objeto opcional e carregamento tolerante.
    inline void ParseSequenceJson(
        const rapidjson::Value& item,
        const char* member,
        PluginLogic::SequenceConfig& out,
        const std::string& actionName,
        bool isGamepad) {

        out = {};
        if (!item.HasMember(member) || !item[member].IsObject()) {
            return;
        }
        const auto& obj = item[member];
        if (obj.HasMember("enabled") && obj["enabled"].IsBool()) {
            out.enabled = obj["enabled"].GetBool();
        }
        if (obj.HasMember("stepGap") && obj["stepGap"].IsNumber()) {
            out.stepGap = obj["stepGap"].GetFloat();
        }
        bool truncated = false;
        if (obj.HasMember("steps") && obj["steps"].IsArray()) {
            for (const auto& stepValue : obj["steps"].GetArray()) {
                if (!stepValue.IsObject() ||
                    !stepValue.HasMember("key") || !stepValue["key"].IsInt() ||
                    !stepValue.HasMember("state") || !stepValue["state"].IsInt()) {
                    continue;
                }
                PluginLogic::SequenceStep step;
                step.key = static_cast<uint32_t>(std::max(stepValue["key"].GetInt(), 0));
                step.state = stepValue["state"].GetInt();
                if (stepValue.HasMember("count") && stepValue["count"].IsInt()) {
                    step.count = stepValue["count"].GetInt();
                }
                out.steps.push_back(step);
            }
            truncated = out.steps.size() > static_cast<std::size_t>(PluginLogic::kMaxSequenceSteps);
        }
        PluginLogic::NormalizeSequence(out);

        const char* device = isGamepad ? "gamepad" : "pc";
        if (truncated) {
            logger::warn("[Input Manager] Invalid sequence in action '{}' ({}): {}",
                actionName, device, "more than 8 steps; truncated to 8.");
        }
        if (out.enabled) {
            const auto validation = PluginLogic::ValidateSequence(out, isGamepad);
            if (!validation.Ok()) {
                out.enabled = false;
                logger::warn("[Input Manager] Invalid sequence in action '{}' ({}): {}",
                    actionName, device, validation.message);
            }
        }
    }

    inline void WriteSequenceJson(
        rapidjson::Value& item,
        const char* member,
        const PluginLogic::SequenceConfig& config,
        rapidjson::Document::AllocatorType& allocator) {

        if (!config.enabled && config.steps.empty()) {
            return;
        }
        rapidjson::Value obj(rapidjson::kObjectType);
        obj.AddMember("enabled", config.enabled, allocator);
        obj.AddMember("stepGap", config.stepGap, allocator);
        rapidjson::Value steps(rapidjson::kArrayType);
        for (const auto& step : config.steps) {
            rapidjson::Value stepValue(rapidjson::kObjectType);
            stepValue.AddMember("key", static_cast<int>(step.key), allocator);
            stepValue.AddMember("state", step.state, allocator);
            stepValue.AddMember("count", step.count, allocator);
            steps.PushBack(stepValue, allocator);
        }
        obj.AddMember("steps", steps, allocator);
        item.AddMember(rapidjson::StringRef(member), obj, allocator);
    }

    inline void LoadActionsFromJson() {
        actionList.clear();
        loadedInputFiles.clear();
        CopyLegacyDirectoryFilesIfMissing(INPUTS_DIR, LEGACY_INPUTS_DIR);
        fs::create_directories(INPUTS_DIR);
        const auto inputDir = ResolveLoadDirectory(INPUTS_DIR, LEGACY_INPUTS_DIR);
        std::vector<std::pair<int, ActionEntry>> tempLoaded;

        auto parseActionItem = [&](const rapidjson::Value& item) {
            ActionEntry entry;
            std::string actName = item.HasMember("name") ? item["name"].GetString() : "New Action";
            strncpy_s(entry.name, actName.c_str(), sizeof(entry.name) - 1);

            int order = 999999;
            if (actionCache.find(actName) != actionCache.end()) {
                order = actionCache[actName];
            }
            else if (item.HasMember("order") && item["order"].IsInt()) {
                order = item["order"].GetInt();
            }

            if (item.HasMember("pcMainKey")) entry.pcMainKey = item["pcMainKey"].GetInt();
            if (item.HasMember("pcMainAction")) entry.pcMainAction = item["pcMainAction"].GetInt();
            if (item.HasMember("pcMainTapCount")) entry.pcMainTapCount = item["pcMainTapCount"].GetInt();
            if (item.HasMember("pcModifierKey")) entry.pcModifierKey = item["pcModifierKey"].GetInt();
            if (item.HasMember("pcModAction")) entry.pcModAction = item["pcModAction"].GetInt();
            if (item.HasMember("pcModTapCount")) entry.pcModTapCount = item["pcModTapCount"].GetInt();
            if (item.HasMember("pcTapHoldOrder") && item["pcTapHoldOrder"].IsInt()) {
                entry.pcTapHoldOrder = std::clamp(
                    item["pcTapHoldOrder"].GetInt(), 0, 1);
            }

            if (item.HasMember("gamepadMainKey")) entry.gamepadMainKey = item["gamepadMainKey"].GetInt();
            if (item.HasMember("gamepadMainAction")) entry.gamepadMainAction = item["gamepadMainAction"].GetInt();
            if (item.HasMember("gamepadMainTapCount")) entry.gamepadMainTapCount = item["gamepadMainTapCount"].GetInt();
            if (item.HasMember("gamepadModifierKey")) entry.gamepadModifierKey = item["gamepadModifierKey"].GetInt();
            if (item.HasMember("gamepadModAction")) entry.gamepadModAction = item["gamepadModAction"].GetInt();
            if (item.HasMember("gamepadModTapCount")) entry.gamepadModTapCount = item["gamepadModTapCount"].GetInt();
            if (item.HasMember("gamepadTapHoldOrder") && item["gamepadTapHoldOrder"].IsInt()) {
                entry.gamepadTapHoldOrder = std::clamp(
                    item["gamepadTapHoldOrder"].GetInt(), 0, 1);
            }

            if (item.HasMember("gestureIndex")) entry.gestureIndex = item["gestureIndex"].GetInt();
            if (item.HasMember("gamepadGestureStick")) entry.gamepadGestureStick = item["gamepadGestureStick"].GetInt();

            if (item.HasMember("useCustomTimings")) entry.useCustomTimings = item["useCustomTimings"].GetBool();
            if (item.HasMember("holdDuration")) entry.holdDuration = item["holdDuration"].GetFloat();
            if (item.HasMember("tapWindow")) entry.tapWindow = item["tapWindow"].GetFloat();

            ParseSequenceJson(item, "pcSequence", entry.pcSequence, actName, false);
            ParseSequenceJson(item, "gamepadSequence", entry.gamepadSequence, actName, true);

            tempLoaded.push_back({ order, entry });
            };

        for (const auto& entry : fs::directory_iterator(inputDir)) {
            if (entry.path().extension() == ".json") {
                loadedInputFiles.push_back(entry.path().filename().string());
                std::ifstream ifs(entry.path());
                rapidjson::IStreamWrapper isw(ifs);
                rapidjson::Document doc;
                doc.ParseStream(isw);
                ifs.close();
                if (doc.IsArray()) {
                    for (rapidjson::SizeType i = 0; i < doc.Size(); i++) {
                        if (doc[i].IsObject()) parseActionItem(doc[i]);
                    }
                }
            }
        }

        std::sort(tempLoaded.begin(), tempLoaded.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& pair : tempLoaded) actionList.push_back(pair.second);
        SyncActionsWithEngine();
        CaptureSavedActionList();
    }

    inline bool SaveActionsToJson() {
        try {
            std::error_code ec;
            fs::create_directories(INPUTS_DIR, ec);
            if (ec) {
                logger::error("[Input Manager] Error creating Inputs directory: {}", ec.message());
                return false;
            }
            std::vector<std::string> uniqueFiles;
            for (const auto& action : actionList) {
                std::string file = SanitizeFileName(action.name);
                if (std::find(uniqueFiles.begin(), uniqueFiles.end(), file) == uniqueFiles.end()) {
                    uniqueFiles.push_back(file);
                }
            }

            for (const auto& targetFile : uniqueFiles) {
                rapidjson::Document doc;
                doc.SetArray();
                auto& allocator = doc.GetAllocator();

                for (size_t i = 0; i < actionList.size(); ++i) {
                    const auto& action = actionList[i];
                    std::string actFile = SanitizeFileName(action.name);

                    if (actFile == targetFile) {
                        rapidjson::Value actionObj(rapidjson::kObjectType);
                        actionObj.AddMember("order", static_cast<int>(i), allocator);

                        rapidjson::Value nameVal;
                        nameVal.SetString(action.name, allocator);
                        actionObj.AddMember("name", nameVal, allocator);

                        actionObj.AddMember("pcMainKey", action.pcMainKey, allocator);
                        actionObj.AddMember("pcMainAction", action.pcMainAction, allocator);
                        actionObj.AddMember("pcMainTapCount", action.pcMainTapCount, allocator);
                        actionObj.AddMember("pcModifierKey", action.pcModifierKey, allocator);
                        actionObj.AddMember("pcModAction", action.pcModAction, allocator);
                        actionObj.AddMember("pcModTapCount", action.pcModTapCount, allocator);
                        actionObj.AddMember("pcTapHoldOrder", action.pcTapHoldOrder, allocator);

                        actionObj.AddMember("gamepadMainKey", action.gamepadMainKey, allocator);
                        actionObj.AddMember("gamepadMainAction", action.gamepadMainAction, allocator);
                        actionObj.AddMember("gamepadMainTapCount", action.gamepadMainTapCount, allocator);
                        actionObj.AddMember("gamepadModifierKey", action.gamepadModifierKey, allocator);
                        actionObj.AddMember("gamepadModAction", action.gamepadModAction, allocator);
                        actionObj.AddMember("gamepadModTapCount", action.gamepadModTapCount, allocator);
                        actionObj.AddMember("gamepadTapHoldOrder", action.gamepadTapHoldOrder, allocator);

                        actionObj.AddMember("gestureIndex", action.gestureIndex, allocator);
                        actionObj.AddMember("gamepadGestureStick", action.gamepadGestureStick, allocator);

                        actionObj.AddMember("useCustomTimings", action.useCustomTimings, allocator);
                        actionObj.AddMember("holdDuration", action.holdDuration, allocator);
                        actionObj.AddMember("tapWindow", action.tapWindow, allocator);

                        WriteSequenceJson(actionObj, "pcSequence", action.pcSequence, allocator);
                        WriteSequenceJson(actionObj, "gamepadSequence", action.gamepadSequence, allocator);

                        doc.PushBack(actionObj, allocator);
                    }
                }

                std::ofstream ofs(INPUTS_DIR + targetFile);
                rapidjson::OStreamWrapper osw(ofs);
                rapidjson::PrettyWriter<rapidjson::OStreamWrapper> writer(osw);
                doc.Accept(writer);
                ofs.close();
            }

            for (const auto& loadedFile : loadedInputFiles) {
                if (std::find(uniqueFiles.begin(), uniqueFiles.end(), loadedFile) == uniqueFiles.end()) {
                    std::string path = INPUTS_DIR + loadedFile;
                    if (fs::exists(path)) fs::remove(path);
                }
            }
            loadedInputFiles = uniqueFiles;
            SaveCacheToJson();
            SyncActionsWithEngine();
            CaptureSavedActionList();
            return true;
        }
        catch (const std::exception& e) {
            logger::error("[Input Manager] Error saving actions: {}", e.what());
            return false;
        }
        catch (...) {
            logger::error("[Input Manager] Unknown error saving actions.");
            return false;
        }
    }

    inline void LoadGesturesFromJson() {
        movementList.clear();
        loadedGestureFiles.clear();
        std::error_code ec;
        CopyLegacyDirectoryFilesIfMissing(GESTURES_DIR, LEGACY_GESTURES_DIR);
        fs::create_directories(GESTURES_DIR, ec);
        if (ec) {
            logger::error("[Input Manager] Error creating Gestures directory: {}", ec.message());
        }
        const auto gesturesDir = ResolveLoadDirectory(GESTURES_DIR, LEGACY_GESTURES_DIR);
        std::vector<std::pair<int, MovementEntry>> tempLoaded;

        for (const auto& entry : fs::directory_iterator(gesturesDir)) {
            if (entry.path().extension() == ".json") {
                std::string fileName = entry.path().filename().string();
                loadedGestureFiles.push_back(fileName);

                std::ifstream ifs(entry.path());
                rapidjson::IStreamWrapper isw(ifs);
                rapidjson::Document doc;
                doc.ParseStream(isw);
                ifs.close();

                if (doc.IsArray()) {
                    for (const auto& item : doc.GetArray()) {
                        if (!item.IsObject()) continue;
                        MovementEntry g;
                        std::string gName = item.HasMember("name") ? item["name"].GetString() : "New Gesture";
                        strncpy_s(g.name, gName.c_str(), sizeof(g.name) - 1);

                        int order = 999999;
                        if (gestureCache.find(gName) != gestureCache.end()) {
                            order = gestureCache[gName];
                        }
                        else if (item.HasMember("order") && item["order"].IsInt()) {
                            order = item["order"].GetInt();
                        }
                        if (item.HasMember("requiredAccuracy")) g.requiredAccuracy = item["requiredAccuracy"].GetFloat();
                        if (item.HasMember("normalizedPoints") && item["normalizedPoints"].IsArray()) {
                            for (const auto& ptNode : item["normalizedPoints"].GetArray()) {
                                g.normalizedPoints.push_back({ ptNode["x"].GetFloat(), ptNode["y"].GetFloat() });
                            }
                        }
                        movementList.push_back(g);
                    }
                }
            }
        }
        std::stable_sort(tempLoaded.begin(), tempLoaded.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& pair : tempLoaded) movementList.push_back(pair.second);
    }

    inline void SaveGesturesToJson() {
        std::error_code ec;
        fs::create_directories(GESTURES_DIR, ec);
        if (ec) {
            logger::error("[Input Manager] Error creating Gestures directory: {}", ec.message());
            return;
        }
        std::vector<std::string> uniqueFiles;
        for (const auto& g : movementList) {
            std::string file = SanitizeFileName(g.name);
            if (std::find(uniqueFiles.begin(), uniqueFiles.end(), file) == uniqueFiles.end()) {
                uniqueFiles.push_back(file);
            }
        }

        for (const auto& targetFile : uniqueFiles) {
            rapidjson::Document doc;
            doc.SetArray();
            auto& allocator = doc.GetAllocator();

            for (size_t i = 0; i < movementList.size(); ++i) {
                const auto& g = movementList[i];
                std::string gFile = SanitizeFileName(g.name);

                if (gFile == targetFile) {
                    rapidjson::Value obj(rapidjson::kObjectType);
                    obj.AddMember("order", static_cast<int>(i), allocator);
                    obj.AddMember("name", rapidjson::StringRef(g.name), allocator);
                    obj.AddMember("requiredAccuracy", g.requiredAccuracy, allocator);

                    rapidjson::Value normArray(rapidjson::kArrayType);
                    for (const auto& p : g.normalizedPoints) {
                        rapidjson::Value pt(rapidjson::kObjectType);
                        pt.AddMember("x", p.x, allocator);
                        pt.AddMember("y", p.y, allocator);
                        normArray.PushBack(pt, allocator);
                    }
                    obj.AddMember("normalizedPoints", normArray, allocator);
                    doc.PushBack(obj, allocator);
                }
            }

            std::ofstream ofs(GESTURES_DIR + targetFile);
            rapidjson::OStreamWrapper osw(ofs);
            rapidjson::PrettyWriter<rapidjson::OStreamWrapper> writer(osw);
            doc.Accept(writer);
            ofs.close();
        }

        for (const auto& loadedFile : loadedGestureFiles) {
            if (std::find(uniqueFiles.begin(), uniqueFiles.end(), loadedFile) == uniqueFiles.end()) {
                std::string path = GESTURES_DIR + loadedFile;
                if (fs::exists(path)) fs::remove(path);
            }
        }
        loadedGestureFiles = uniqueFiles;
        SaveCacheToJson();
    }


    inline std::string FormatMotionKey(uint32_t keyID) {
        if (keyID == InputManagerAPI::VKEY_DIR_UP) return "UP";
        if (keyID == InputManagerAPI::VKEY_DIR_DOWN) return "DOWN";
        if (keyID == InputManagerAPI::VKEY_DIR_LEFT) return "LEFT";
        if (keyID == InputManagerAPI::VKEY_DIR_RIGHT) return "RIGHT";
        if (keyID == InputManagerAPI::VKEY_DIR_UPLEFT) return "UP-LEFT";
        if (keyID == InputManagerAPI::VKEY_DIR_UPRIGHT) return "UP-RIGHT";
        if (keyID == InputManagerAPI::VKEY_DIR_DOWNLEFT) return "DOWN-LEFT";
        if (keyID == InputManagerAPI::VKEY_DIR_DOWNRIGHT) return "DOWN-RIGHT";

        int pcIdx = GetIndexFromID(keyID, pcKeyIDs, std::size(pcKeyIDs));
        if (pcIdx != 0) return std::string(pcKeyNames[pcIdx]);
        int padIdx = GetIndexFromID(keyID, gamepadKeyIDs, std::size(gamepadKeyIDs));
        if (padIdx != 0) return std::string(gamepadKeyNames[padIdx]);

        return GetLoc("common.unknown", "Unknown");
    }

    inline void LoadMotionsFromJson() {
        motionList.clear();
        loadedMotionFiles.clear();
        std::error_code ec;
        CopyLegacyDirectoryFilesIfMissing(MOTIONS_DIR, LEGACY_MOTIONS_DIR);
        fs::create_directories(MOTIONS_DIR, ec);
        if (ec) {
            logger::error("[Input Manager] Error creating Motions directory: {}", ec.message());
            return;
        }
        const auto motionsDir = ResolveLoadDirectory(MOTIONS_DIR, LEGACY_MOTIONS_DIR);
        std::vector<std::pair<int, MotionEntry>> tempLoaded;

        for (const auto& entry : fs::directory_iterator(motionsDir)) {
            if (entry.path().extension() == ".json") {
                loadedMotionFiles.push_back(entry.path().filename().string());
                std::ifstream ifs(entry.path());
                rapidjson::IStreamWrapper isw(ifs);
                rapidjson::Document doc;
                doc.ParseStream(isw);
                ifs.close();

                if (doc.IsArray()) {
                    for (const auto& item : doc.GetArray()) {
                        if (!item.IsObject()) continue;
                        MotionEntry m;
                        std::string mName = item.HasMember("name") ? item["name"].GetString() : "New Motion";
                        strncpy_s(m.name, mName.c_str(), sizeof(m.name) - 1);

                        int order = 999999;
                        if (motionCache.find(mName) != motionCache.end()) {
                            order = motionCache[mName];
                        }
                        else if (item.HasMember("order") && item["order"].IsInt()) {
                            order = item["order"].GetInt();
                        }

                        if (item.HasMember("pcSequence") && item["pcSequence"].IsArray()) {
                            for (const auto& k : item["pcSequence"].GetArray()) m.pcSequence.push_back(k.GetUint());
                        }
                        if (item.HasMember("padSequence") && item["padSequence"].IsArray()) {
                            for (const auto& k : item["padSequence"].GetArray()) m.padSequence.push_back(k.GetUint());
                        }
                        if (item.HasMember("timeWindow")) m.timeWindow = item["timeWindow"].GetFloat();
                        tempLoaded.push_back({ order, m });
                    }
                }
            }
        }
        std::stable_sort(tempLoaded.begin(), tempLoaded.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& pair : tempLoaded) motionList.push_back(pair.second);
    }

    inline void SaveMotionsToJson() {
        fs::create_directories(MOTIONS_DIR);
        std::vector<std::string> uniqueFiles;

        for (const auto& m : motionList) {
            std::string file = SanitizeFileName(m.name);
            if (std::find(uniqueFiles.begin(), uniqueFiles.end(), file) == uniqueFiles.end()) {
                uniqueFiles.push_back(file);
            }
        }

        for (const auto& targetFile : uniqueFiles) {
            rapidjson::Document doc;
            doc.SetArray();
            auto& allocator = doc.GetAllocator();

            for (size_t i = 0; i < motionList.size(); ++i) {
                const auto& m = motionList[i];
                if (SanitizeFileName(m.name) == targetFile) {
                    rapidjson::Value obj(rapidjson::kObjectType);
                    obj.AddMember("order", static_cast<int>(i), allocator);
                    obj.AddMember("name", rapidjson::StringRef(m.name), allocator);

                    rapidjson::Value pcArr(rapidjson::kArrayType);
                    for (uint32_t k : m.pcSequence) pcArr.PushBack(k, allocator);
                    obj.AddMember("pcSequence", pcArr, allocator);

                    rapidjson::Value padArr(rapidjson::kArrayType);
                    for (uint32_t k : m.padSequence) padArr.PushBack(k, allocator);
                    obj.AddMember("padSequence", padArr, allocator);

                    obj.AddMember("timeWindow", m.timeWindow, allocator);
                    doc.PushBack(obj, allocator);
                }
            }
            std::ofstream ofs(MOTIONS_DIR + targetFile);
            rapidjson::OStreamWrapper osw(ofs);
            rapidjson::PrettyWriter<rapidjson::OStreamWrapper> writer(osw);
            doc.Accept(writer);
        }

        for (const auto& loadedFile : loadedMotionFiles) {
            if (std::find(uniqueFiles.begin(), uniqueFiles.end(), loadedFile) == uniqueFiles.end()) {
                std::string path = MOTIONS_DIR + loadedFile;
                if (fs::exists(path)) fs::remove(path);
            }
        }
        loadedMotionFiles = uniqueFiles;
        SaveCacheToJson();
    }

    inline std::string ToLower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
        return s;
    }

    // "×" em UTF-8 (Latin-1, coberto pela fonte padrão do ImGui).
    inline constexpr const char* kTimesSign = "\xC3\x97";

    inline std::string GetKeyDisplayName(int keyID, bool gamepad) {
        if (gamepad) {
            return gamepadKeyNames[GetIndexFromID(keyID, gamepadKeyIDs, static_cast<int>(std::size(gamepadKeyIDs)))];
        }
        return pcKeyNames[GetIndexFromID(keyID, pcKeyIDs, static_cast<int>(std::size(pcKeyIDs)))];
    }

    // "Tap E -> Hold E" / "Tap×2 A -> Press B"
    inline std::string GetSequenceSummary(const PluginLogic::SequenceConfig& sequence, bool gamepad) {
        std::string text;
        for (std::size_t i = 0; i < sequence.steps.size(); ++i) {
            const auto& step = sequence.steps[i];
            if (i > 0) text += " -> ";
            text += GetStateName(step.state);
            if (step.state == PluginLogic::kStepStateTap && step.count > 1) {
                text += kTimesSign + std::to_string(step.count);
            }
            text += " " + GetKeyDisplayName(static_cast<int>(step.key), gamepad);
        }
        return text;
    }

    inline std::string GetActionSummary(const ActionEntry& a) {
        std::string summary = "";

        if (a.pcSequence.enabled && !a.pcSequence.steps.empty()) {
            summary += GetLoc("common.pc", "PC") + std::string(": ") + GetSequenceSummary(a.pcSequence, false);
        }
        else if (a.pcMainKey != 0 && IsTriggerState(a.pcMainAction)) {
            summary += GetLoc("common.pc", "PC") + std::string(": ");
            summary += std::string(GetStateName(a.pcMainAction)) + kTimesSign + std::to_string(std::max(a.pcMainTapCount, 1)) +
                " " + GetKeyDisplayName(a.pcMainKey, false);
            if (a.pcModifierKey != 0 && (a.pcModAction == 2 || a.pcModAction == 4)) {
                summary += "  +  " + GetKeyDisplayName(a.pcModifierKey, false) + " (" + GetStateName(a.pcModAction) + ")";
            }
        }
        else if (a.pcMainKey != 0) {
            summary += GetLoc("common.pc", "PC") + std::string(": ");
            int mainIdx = GetIndexFromID(a.pcMainKey, pcKeyIDs, std::size(pcKeyIDs));
            summary += std::string(pcKeyNames[mainIdx]) + " (" + GetStateName(a.pcMainAction) + ")";

            if (a.pcModAction == 3) {
                std::string gName = (a.gestureIndex >= 0 && a.gestureIndex < movementList.size()) ? movementList[a.gestureIndex].name : GetLoc("common.unknown_gesture", "Unknown Gesture");
                summary += "  +  " + gName + " (" + GetLoc("state.gesture", "Gesture") + ")";
            }
            else if (a.pcModifierKey != 0) {
                int modIdx = GetIndexFromID(a.pcModifierKey, pcKeyIDs, std::size(pcKeyIDs));
                summary += "  +  " + std::string(pcKeyNames[modIdx]) + " (" + GetStateName(a.pcModAction) + ")";
            }
        }

        if (a.gamepadSequence.enabled && !a.gamepadSequence.steps.empty()) {
            if (!summary.empty()) summary += "  |  ";
            summary += GetLoc("common.pad", "PAD") + std::string(": ") + GetSequenceSummary(a.gamepadSequence, true);
        }
        else if (a.gamepadMainKey != 0 && IsTriggerState(a.gamepadMainAction)) {
            if (!summary.empty()) summary += "  |  ";
            summary += GetLoc("common.pad", "PAD") + std::string(": ");
            summary += std::string(GetStateName(a.gamepadMainAction)) + kTimesSign + std::to_string(std::max(a.gamepadMainTapCount, 1)) +
                " " + GetKeyDisplayName(a.gamepadMainKey, true);
            if (a.gamepadModifierKey != 0 && (a.gamepadModAction == 2 || a.gamepadModAction == 4)) {
                summary += "  +  " + GetKeyDisplayName(a.gamepadModifierKey, true) + " (" + GetStateName(a.gamepadModAction) + ")";
            }
        }
        else if (a.gamepadMainKey != 0) {
            if (!summary.empty()) summary += "  |  ";
            summary += GetLoc("common.pad", "PAD") + std::string(": ");
            int mainIdx = GetIndexFromID(a.gamepadMainKey, gamepadKeyIDs, std::size(gamepadKeyIDs));
            summary += std::string(gamepadKeyNames[mainIdx]) + " (" + GetStateName(a.gamepadMainAction) + ")";

            if (a.gamepadModAction == 3) {
                std::string gName = (a.gestureIndex >= 0 && a.gestureIndex < movementList.size()) ? movementList[a.gestureIndex].name : GetLoc("common.unknown_gesture", "Unknown Gesture");
                summary += "  +  " + gName + " (" + GetLoc("state.gesture", "Gesture") + ")";
            }
            else if (a.gamepadModifierKey != 0) {
                int modIdx = GetIndexFromID(a.gamepadModifierKey, gamepadKeyIDs, std::size(gamepadKeyIDs));
                summary += "  +  " + std::string(gamepadKeyNames[modIdx]) + " (" + GetStateName(a.gamepadModAction) + ")";
            }
        }

        if (summary.empty()) summary = GetLoc("dash.no_keys", "No keys configured");
        return summary;
    }

    inline bool HasKeyConfigured(const ActionEntry& action, const std::string& keyName) {
        if (keyName.empty()) return true;

        if (action.pcMainKey != 0) {
            int idx = GetIndexFromID(action.pcMainKey, pcKeyIDs, std::size(pcKeyIDs));
            if (std::string(pcKeyNames[idx]) == keyName) return true;
        }
        if (action.pcModifierKey != 0) {
            int idx = GetIndexFromID(action.pcModifierKey, pcKeyIDs, std::size(pcKeyIDs));
            if (std::string(pcKeyNames[idx]) == keyName) return true;
        }
        if (action.gamepadMainKey != 0) {
            int idx = GetIndexFromID(action.gamepadMainKey, gamepadKeyIDs, std::size(gamepadKeyIDs));
            if (std::string(gamepadKeyNames[idx]) == keyName) return true;
        }
        if (action.gamepadModifierKey != 0) {
            int idx = GetIndexFromID(action.gamepadModifierKey, gamepadKeyIDs, std::size(gamepadKeyIDs));
            if (std::string(gamepadKeyNames[idx]) == keyName) return true;
        }
        for (const auto& step : action.pcSequence.steps) {
            if (step.key != 0 && GetKeyDisplayName(static_cast<int>(step.key), false) == keyName) return true;
        }
        for (const auto& step : action.gamepadSequence.steps) {
            if (step.key != 0 && GetKeyDisplayName(static_cast<int>(step.key), true) == keyName) return true;
        }
        return false;
    }

    inline bool SearchableCombo(const char* label, int* current_item, const char* const items[], int items_count) {
        bool changed = false;
        const char* preview_value = (*current_item >= 0 && *current_item < items_count) ? items[*current_item] : GetLoc("common.none", "None");

        if (ImGuiMCP::BeginCombo(label, preview_value)) {
            static char searchBuf[128] = "";

            if (ImGuiMCP::IsWindowAppearing()) {
                searchBuf[0] = '\0';
                ImGuiMCP::SetKeyboardFocusHere();
            }

            std::string searchLabel = std::string(GetLoc("common.search", "Filter...")) + "##Search";
            ImGuiMCP::InputText(searchLabel.c_str(), searchBuf, sizeof(searchBuf));
            ImGuiMCP::Separator();

            std::string searchLower = ToLower(searchBuf);

            for (int i = 0; i < items_count; i++) {
                if (searchLower.empty() || ToLower(items[i]).find(searchLower) != std::string::npos) {
                    bool is_selected = (*current_item == i);
                    if (ImGuiMCP::Selectable(items[i], is_selected)) {
                        *current_item = i;
                        changed = true;
                    }
                    if (is_selected && ImGuiMCP::IsWindowAppearing()) {
                        ImGuiMCP::SetScrollHereY();
                    }
                }
            }
            ImGuiMCP::EndCombo();
        }
        return changed;
    }

    // =========================================================================
    // MENUS
    // =========================================================================

    inline void RenderMotionMenu() {
        ImGuiMCP::Text("%s", GetLoc("motion.title", "Input Manager - Motion Inputs (Fighting Game Style)"));
        ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        // -------------------------------------------------------------
        // NOVO: MAPEAMENTO PARA TECLADO / GAMEPAD
        // -------------------------------------------------------------
        if (ImGuiMCP::CollapsingHeader(GetLoc("motion.map_header", "Global Capture Settings (Movement and Gamepad)"))) {
            ImGuiMCP::Indent(); ImGuiMCP::Spacing();
            ImGuiMCP::TextColored({ 0.5f, 1.0f, 0.5f, 1.0f }, "%s", GetLoc("motion.map_pc", "PC Movement Keys (Converts letters to Arrows)"));
            ImGuiMCP::TextDisabled("%s", GetLoc("motion.map_pc_desc", "Press these keys during Motion recording to generate Direction inputs."));

            ImGuiMCP::PushItemWidth(200.0f);
            int upIdx = GetIndexFromID(motionPC_Up, pcKeyIDs, std::size(pcKeyIDs));
            if (SearchableCombo("Up##motUp", &upIdx, pcKeyNames, std::size(pcKeyNames))) { motionPC_Up = pcKeyIDs[upIdx]; SaveSettingsToJson(); }

            int downIdx = GetIndexFromID(motionPC_Down, pcKeyIDs, std::size(pcKeyIDs));
            if (SearchableCombo("Down##motDown", &downIdx, pcKeyNames, std::size(pcKeyNames))) { motionPC_Down = pcKeyIDs[downIdx]; SaveSettingsToJson(); }

            int leftIdx = GetIndexFromID(motionPC_Left, pcKeyIDs, std::size(pcKeyIDs));
            if (SearchableCombo("Left##motLeft", &leftIdx, pcKeyNames, std::size(pcKeyNames))) { motionPC_Left = pcKeyIDs[leftIdx]; SaveSettingsToJson(); }

            int rightIdx = GetIndexFromID(motionPC_Right, pcKeyIDs, std::size(pcKeyIDs));
            if (SearchableCombo("Right##motRight", &rightIdx, pcKeyNames, std::size(pcKeyNames))) { motionPC_Right = pcKeyIDs[rightIdx]; SaveSettingsToJson(); }
            ImGuiMCP::PopItemWidth();

            ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

            ImGuiMCP::TextColored({ 0.5f, 0.8f, 1.0f, 1.0f }, "%s", GetLoc("motion.map_pad", "Record Gamepad using Keyboard (Mapping)"));
            ImGuiMCP::TextDisabled("%s", GetLoc("motion.map_pad_desc", "When recording a Gamepad sequence, pressing these keys will simulate the equivalent Gamepad button."));

            auto renderPadMap = [](const char* label, int& val) {
                int idx = GetIndexFromID(val, pcKeyIDs, std::size(pcKeyIDs));
                if (SearchableCombo(label, &idx, pcKeyNames, std::size(pcKeyNames))) { val = pcKeyIDs[idx]; SaveSettingsToJson(); }
                };

            ImGuiMCP::PushItemWidth(200.0f);
            if (ImGuiMCP::BeginTable("PadMapTable", 2)) {
                ImGuiMCP::TableNextRow();
                ImGuiMCP::TableSetColumnIndex(0); renderPadMap("A / Cross##mapA", mappingPad_A);
                ImGuiMCP::TableSetColumnIndex(1); renderPadMap("B / Circle##mapB", mappingPad_B);
                ImGuiMCP::TableNextRow();
                ImGuiMCP::TableSetColumnIndex(0); renderPadMap("X / Square##mapX", mappingPad_X);
                ImGuiMCP::TableSetColumnIndex(1); renderPadMap("Y / Triangle##mapY", mappingPad_Y);
                ImGuiMCP::TableNextRow();
                ImGuiMCP::TableSetColumnIndex(0); renderPadMap("RB / R1##mapRB", mappingPad_RB);
                ImGuiMCP::TableSetColumnIndex(1); renderPadMap("RT / R2##mapRT", mappingPad_RT);
                ImGuiMCP::TableNextRow();
                ImGuiMCP::TableSetColumnIndex(0); renderPadMap("LB / L1##mapLB", mappingPad_LB);
                ImGuiMCP::TableSetColumnIndex(1); renderPadMap("LT / L2##mapLT", mappingPad_LT);
                ImGuiMCP::TableNextRow();
                ImGuiMCP::TableSetColumnIndex(0); renderPadMap("D-Pad Up##mapDUp", mappingPad_Up);
                ImGuiMCP::TableSetColumnIndex(1); renderPadMap("D-Pad Down##mapDDown", mappingPad_Down);
                ImGuiMCP::TableNextRow();
                ImGuiMCP::TableSetColumnIndex(0); renderPadMap("D-Pad Left##mapDLeft", mappingPad_Left);
                ImGuiMCP::TableSetColumnIndex(1); renderPadMap("D-Pad Right##mapDRight", mappingPad_Right);
                ImGuiMCP::EndTable();
            }
            ImGuiMCP::PopItemWidth();
            ImGuiMCP::Unindent(); ImGuiMCP::Spacing();
        }
        ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        bool hasMotionConflict = false;
        std::string motionErrorMsg;

        for (size_t i = 0; i < motionList.size(); ++i) {
            for (size_t j = i + 1; j < motionList.size(); ++j) {
                if (SanitizeFileName(motionList[i].name) == SanitizeFileName(motionList[j].name)) {
                    hasMotionConflict = true;
                    motionErrorMsg = GetLoc("error.dup_name", "DUPLICATE NAME: Motions conflict.");
                    break;
                }
                bool pcConflict = (!motionList[i].pcSequence.empty() && motionList[i].pcSequence == motionList[j].pcSequence);
                bool padConflict = (!motionList[i].padSequence.empty() && motionList[i].padSequence == motionList[j].padSequence);

                if (pcConflict || padConflict) {
                    hasMotionConflict = true;
                    motionErrorMsg = GetLoc("error.dup_seq", "DUPLICATE SEQUENCE: Identical inputs detected.");
                    break;
                }
            }
            if (hasMotionConflict) break;
        }

        if (hasMotionConflict) {
            ImGuiMCP::TextColored({ 1.0f, 0.2f, 0.2f, 1.0f }, "%s", GetLoc("error.conflict_title", "[CONFIGURATION ERROR]"));
            ImGuiMCP::TextColored({ 1.0f, 0.8f, 0.2f, 1.0f }, "%s", motionErrorMsg.c_str());
            ImGuiMCP::TextColored({ 0.7f, 0.7f, 0.7f, 1.0f }, "%s", GetLoc("error.resolve_motion", "Resolve the duplication by changing the name or recording a new sequence."));
            ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();
        }

        ImGuiMCP::BeginDisabled(hasMotionConflict);
        ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, { 0.1f, 0.5f, 0.1f, 1.0f });
        ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonHovered, { 0.2f, 0.6f, 0.2f, 1.0f });
        ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonActive, { 0.1f, 0.4f, 0.1f, 1.0f });

        if (ImGuiMCP::Button(GetLoc("motion.save_btn", "Save Motion Inputs"))) {
            SaveMotionsToJson();
        }

        ImGuiMCP::PopStyleColor(3);
        ImGuiMCP::EndDisabled();
        ImGuiMCP::SameLine();

        if (ImGuiMCP::Button(GetLoc("motion.add_btn", "Add New Motion"))) {
            MotionEntry newMotion;
            std::string baseName = GetLoc("motion.default_name", "New Motion");
            std::string finalName = baseName;
            int counter = 1;
            bool exists = true;
            while (exists) {
                exists = false;
                for (const auto& m : motionList) {
                    if (std::string(m.name) == finalName) {
                        exists = true;
                        break;
                    }
                }
                if (exists) {
                    finalName = baseName + " " + std::to_string(counter);
                    counter++;
                }
            }
            strncpy_s(newMotion.name, finalName.c_str(), sizeof(newMotion.name) - 1);
            motionList.push_back(newMotion);
        }
        ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        enum MotionMenuState { M_NONE, M_WAITING_REC, M_RECORDING, M_WAITING_TEST, M_TESTING, M_TEST_DONE };
        static MotionMenuState m_state = M_NONE;
        static int m_activeIndex = -1;
        static bool m_activePad = false;
        static std::chrono::steady_clock::time_point m_uiStartTime;
        static bool m_openCapturePopup = false;
        static bool m_enterArmed = false;

        // Variaveis e Arrays para a interface de edição
        static std::vector<std::string> pcOptStrs;
        static std::vector<const char*> pcOptCStrs;
        static std::vector<uint32_t> pcOptIDs;

        static std::vector<std::string> padOptStrs;
        static std::vector<const char*> padOptCStrs;
        static std::vector<uint32_t> padOptIDs;

        static int m_editIndex = -1;
        static bool m_editIsPad = false;

        // Inicializa as listas de opções de edição apenas uma vez
        if (pcOptStrs.empty()) {
            const uint32_t dirIDs[] = {
                InputManagerAPI::VKEY_DIR_UP, InputManagerAPI::VKEY_DIR_DOWN, InputManagerAPI::VKEY_DIR_LEFT, InputManagerAPI::VKEY_DIR_RIGHT,
                InputManagerAPI::VKEY_DIR_UPLEFT, InputManagerAPI::VKEY_DIR_UPRIGHT, InputManagerAPI::VKEY_DIR_DOWNLEFT, InputManagerAPI::VKEY_DIR_DOWNRIGHT
            };
            const char* dirNames[] = {
                "UP", "DOWN", "LEFT", "RIGHT", "UP-LEFT", "UP-RIGHT", "DOWN-LEFT", "DOWN-RIGHT"
            };

            pcOptStrs.push_back("None"); pcOptIDs.push_back(0);
            for (int i = 0; i < 8; i++) { pcOptStrs.push_back(dirNames[i]); pcOptIDs.push_back(dirIDs[i]); }
            for (size_t i = 1; i < std::size(pcKeyNames); i++) { pcOptStrs.push_back(pcKeyNames[i]); pcOptIDs.push_back(pcKeyIDs[i]); }
            for (const auto& s : pcOptStrs) pcOptCStrs.push_back(s.c_str());

            padOptStrs.push_back("None"); padOptIDs.push_back(0);
            for (int i = 0; i < 8; i++) { padOptStrs.push_back(dirNames[i]); padOptIDs.push_back(dirIDs[i]); }
            for (size_t i = 1; i < std::size(gamepadKeyNames); i++) { padOptStrs.push_back(gamepadKeyNames[i]); padOptIDs.push_back(gamepadKeyIDs[i]); }
            for (const auto& s : padOptStrs) padOptCStrs.push_back(s.c_str());
        }

        auto keyMgr = PluginLogic::KeyManager::GetSingleton();
        bool isCapturing = (m_state != M_NONE && m_activeIndex >= 0 && m_activeIndex < motionList.size());

        if (isCapturing) ImGuiMCP::BeginDisabled();

        auto motionListeners = PluginLogic::KeyManager::GetSingleton()->GetMotionListeners();
        static char motionFilterName[128] = "";
        ImGuiMCP::SetNextItemWidth(320.0f);
        ImGuiMCP::InputText(GetLoc("common.filter", "Filter"), motionFilterName, sizeof(motionFilterName));
        const std::string lowerMotionFilterName = ToLower(motionFilterName);
        ImGuiMCP::Spacing();

        for (size_t i = 0; i < motionList.size(); ++i) {
            auto& motion = motionList[i];
            if (!lowerMotionFilterName.empty() && ToLower(motion.name).find(lowerMotionFilterName) == std::string::npos) {
                continue;
            }
            ImGuiMCP::PushID(static_cast<int>(i));

            std::string headerLabel = "[" + std::to_string(i) + "] " + std::string(motion.name) + "###motionHeader_" + std::to_string(i);

            if (ImGuiMCP::CollapsingHeader(headerLabel.c_str())) {
                ImGuiMCP::Indent();
                ImGuiMCP::Spacing();
                ImGuiMCP::InputText(GetLoc("common.name", "Name"), motion.name, sizeof(motion.name));

                ImGuiMCP::Spacing();
                int currentId = static_cast<int>(i);
                ImGuiMCP::PushItemWidth(200.0f);
                if (ImGuiMCP::InputInt(GetLoc("common.id", "ID"), &currentId, 1, 10, ImGuiMCP::ImGuiInputTextFlags_EnterReturnsTrue)) {
                    if (currentId >= 0 && currentId < static_cast<int>(motionList.size()) && currentId != i) {
                        std::swap(motionList[i], motionList[currentId]);
                    }
                }
                ImGuiMCP::PopItemWidth();
                if (ImGuiMCP::IsItemHovered()) ImGuiMCP::SetTooltip("%s", GetLoc("common.swap_id_tt", "Type ID and press ENTER to swap."));
                ImGuiMCP::SameLine();

                ImGuiMCP::BeginDisabled(i == 0);
                if (ImGuiMCP::Button(GetLoc("common.move_up", "Move Up"))) std::swap(motionList[i], motionList[i - 1]);
                ImGuiMCP::EndDisabled();
                ImGuiMCP::SameLine();

                ImGuiMCP::BeginDisabled(i == motionList.size() - 1);
                if (ImGuiMCP::Button(GetLoc("common.move_down", "Move Down"))) std::swap(motionList[i], motionList[i + 1]);
                ImGuiMCP::EndDisabled();

                ImGuiMCP::Spacing();
                ImGuiMCP::PushItemWidth(200.0f);
                ImGuiMCP::SliderFloat(GetLoc("motion.time_window", "Time Window (s)"), &motion.timeWindow, 0.5f, 4.0f, "%.1f");
                ImGuiMCP::PopItemWidth();
                ImGuiMCP::Spacing();

                // -------------------------------------------------------------
                // PC Sequence Display & Editing
                // -------------------------------------------------------------
                ImGuiMCP::TextColored({ 0.5f, 1.0f, 0.5f, 1.0f }, "%s", GetLoc("motion.pc_seq", "PC Sequence:"));

                if (m_editIndex == static_cast<int>(i) && !m_editIsPad) {
                    ImGuiMCP::Indent();
                    for (size_t seqIdx = 0; seqIdx < motion.pcSequence.size(); ++seqIdx) {
                        ImGuiMCP::PushID(static_cast<int>(seqIdx));
                        uint32_t currentKey = motion.pcSequence[seqIdx];

                        int currentOptionIdx = 0;
                        for (size_t opt = 0; opt < pcOptIDs.size(); ++opt) {
                            if (pcOptIDs[opt] == currentKey) { currentOptionIdx = static_cast<int>(opt); break; }
                        }

                        ImGuiMCP::Text("%d:", (int)seqIdx + 1);
                        ImGuiMCP::SameLine();
                        ImGuiMCP::PushItemWidth(140.0f);
                        if (SearchableCombo("##pcKeyEdit", &currentOptionIdx, pcOptCStrs.data(), pcOptCStrs.size())) {
                            motion.pcSequence[seqIdx] = pcOptIDs[currentOptionIdx];
                        }
                        ImGuiMCP::PopItemWidth();

                        ImGuiMCP::SameLine();
                        ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, { 0.6f, 0.2f, 0.2f, 1.0f });
                        if (ImGuiMCP::Button("X")) {
                            motion.pcSequence.erase(motion.pcSequence.begin() + seqIdx);
                            seqIdx--;
                        }
                        ImGuiMCP::PopStyleColor();

                        // 2 items per row max for UI cleanliness
                        if ((seqIdx + 1) % 2 != 0 && seqIdx != motion.pcSequence.size() - 1) ImGuiMCP::SameLine();

                        ImGuiMCP::PopID();
                    }
                    ImGuiMCP::Spacing();
                    if (ImGuiMCP::Button(GetLoc("common.add_input", "+ Add Input"))) {
                        if (motion.pcSequence.size() < 20) motion.pcSequence.push_back(0); // 0 = None
                    }
                    ImGuiMCP::SameLine();
                    ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, { 0.1f, 0.5f, 0.1f, 1.0f });
                    if (ImGuiMCP::Button(GetLoc("common.done", "Done Editing"))) {
                        // Remove "None" inputs before finalizing
                        motion.pcSequence.erase(std::remove(motion.pcSequence.begin(), motion.pcSequence.end(), 0), motion.pcSequence.end());
                        m_editIndex = -1;
                    }
                    ImGuiMCP::PopStyleColor();
                    ImGuiMCP::Unindent();
                }
                else {
                    std::string pcStr = "";
                    for (uint32_t k : motion.pcSequence) pcStr += "[" + FormatMotionKey(k) + "] ";
                    ImGuiMCP::TextWrapped("%s", pcStr.empty() ? GetLoc("common.none", "None") : pcStr.c_str());

                    if (ImGuiMCP::Button(GetLoc("motion.rec_pc", "Record PC"))) {
                        m_activeIndex = static_cast<int>(i); m_activePad = false; m_state = M_WAITING_REC; m_editIndex = -1; m_openCapturePopup = true;
                    }
                    ImGuiMCP::SameLine();
                    if (ImGuiMCP::Button(GetLoc("motion.test_pc", "Test PC"))) {
                        m_activeIndex = static_cast<int>(i); m_activePad = false; m_state = M_WAITING_TEST; m_editIndex = -1; m_openCapturePopup = true;
                    }
                    ImGuiMCP::SameLine();
                    if (ImGuiMCP::Button(GetLoc("motion.edit_pc", "Edit Sequence##pc"))) {
                        m_editIndex = static_cast<int>(i); m_editIsPad = false; m_activeIndex = -1; m_state = M_NONE;
                    }
                }
                ImGuiMCP::Spacing();

                // -------------------------------------------------------------
                // Gamepad Sequence Display & Editing
                // -------------------------------------------------------------
                ImGuiMCP::TextColored({ 0.5f, 1.0f, 0.5f, 1.0f }, "%s", GetLoc("motion.pad_seq", "Gamepad Sequence:"));

                if (m_editIndex == static_cast<int>(i) && m_editIsPad) {
                    ImGuiMCP::Indent();
                    for (size_t seqIdx = 0; seqIdx < motion.padSequence.size(); ++seqIdx) {
                        ImGuiMCP::PushID(static_cast<int>(seqIdx));
                        uint32_t currentKey = motion.padSequence[seqIdx];

                        int currentOptionIdx = 0;
                        for (size_t opt = 0; opt < padOptIDs.size(); ++opt) {
                            if (padOptIDs[opt] == currentKey) { currentOptionIdx = static_cast<int>(opt); break; }
                        }

                        ImGuiMCP::Text("%d:", (int)seqIdx + 1);
                        ImGuiMCP::SameLine();
                        ImGuiMCP::PushItemWidth(140.0f);
                        if (SearchableCombo("##padKeyEdit", &currentOptionIdx, padOptCStrs.data(), padOptCStrs.size())) {
                            motion.padSequence[seqIdx] = padOptIDs[currentOptionIdx];
                        }
                        ImGuiMCP::PopItemWidth();

                        ImGuiMCP::SameLine();
                        ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, { 0.6f, 0.2f, 0.2f, 1.0f });
                        if (ImGuiMCP::Button("X")) {
                            motion.padSequence.erase(motion.padSequence.begin() + seqIdx);
                            seqIdx--;
                        }
                        ImGuiMCP::PopStyleColor();

                        if ((seqIdx + 1) % 2 != 0 && seqIdx != motion.padSequence.size() - 1) ImGuiMCP::SameLine();

                        ImGuiMCP::PopID();
                    }
                    ImGuiMCP::Spacing();
                    if (ImGuiMCP::Button(GetLoc("common.add_input", "+ Add Input"))) {
                        if (motion.padSequence.size() < 20) motion.padSequence.push_back(0); // 0 = None
                    }
                    ImGuiMCP::SameLine();
                    ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, { 0.1f, 0.5f, 0.1f, 1.0f });
                    if (ImGuiMCP::Button(GetLoc("common.done", "Done Editing"))) {
                        // Remove "None" inputs before finalizing
                        motion.padSequence.erase(std::remove(motion.padSequence.begin(), motion.padSequence.end(), 0), motion.padSequence.end());
                        m_editIndex = -1;
                    }
                    ImGuiMCP::PopStyleColor();
                    ImGuiMCP::Unindent();
                }
                else {
                    std::string padStr = "";
                    for (uint32_t k : motion.padSequence) padStr += "[" + FormatMotionKey(k) + "] ";
                    ImGuiMCP::TextWrapped("%s", padStr.empty() ? GetLoc("common.none", "None") : padStr.c_str());

                    if (ImGuiMCP::Button(GetLoc("motion.rec_pad", "Record Gamepad"))) {
                        m_activeIndex = static_cast<int>(i); m_activePad = true; m_state = M_WAITING_REC; m_editIndex = -1; m_openCapturePopup = true;
                    }
                    ImGuiMCP::SameLine();
                    if (ImGuiMCP::Button(GetLoc("motion.test_pad", "Test Gamepad"))) {
                        m_activeIndex = static_cast<int>(i); m_activePad = true; m_state = M_WAITING_TEST; m_editIndex = -1; m_openCapturePopup = true;
                    }
                    ImGuiMCP::SameLine();
                    if (ImGuiMCP::Button(GetLoc("motion.edit_pad", "Edit Sequence##pad"))) {
                        m_editIndex = static_cast<int>(i); m_editIsPad = true; m_activeIndex = -1; m_state = M_NONE;
                    }
                }

                std::vector<PluginLogic::ModListener> activeListeners;
                for (const auto& l : motionListeners) if (l.actionID == static_cast<int>(i)) activeListeners.push_back(l);

                if (!activeListeners.empty()) {
                    ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();
                    ImGuiMCP::TextColored({ 0.9f, 0.6f, 1.0f, 1.0f }, "%s", GetLoc("common.connected_mods", "Mods Connected:"));
                    for (const auto& listener : activeListeners) {
                        ImGuiMCP::BulletText(GetLoc("common.mod_purpose_line", "Mod: '%s'  |  Purpose: '%s'"), listener.modName.c_str(), listener.purpose.c_str());
                    }
                }

                ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();
                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, { 0.6f, 0.2f, 0.2f, 1.0f });
                if (ImGuiMCP::Button(GetLoc("common.delete", "Delete"))) {
                    motionList.erase(motionList.begin() + i);
                    ImGuiMCP::PopStyleColor();
                    ImGuiMCP::Unindent();
                    ImGuiMCP::PopID();
                    break;
                }
                ImGuiMCP::PopStyleColor();

                ImGuiMCP::Unindent();
            }
            ImGuiMCP::PopID();
        }
        if (isCapturing) ImGuiMCP::EndDisabled();

        const char* capturePopupTitle = GetLoc("motion.capture_popup_title", "Motion Capture / Test");
        if (m_openCapturePopup) {
            // A new capture must always wait for Enter to be released, then pressed again.
            m_enterArmed = false;
            ImGuiMCP::OpenPopup(capturePopupTitle);
            m_openCapturePopup = false;
        }

        ImGuiMCP::SetNextWindowSizeConstraints({ 644.0f, 0.0f }, { 980.0f, 650.0f });
        if (ImGuiMCP::BeginPopupModal(capturePopupTitle, nullptr, ImGuiMCP::ImGuiWindowFlags_AlwaysAutoResize)) {
            const bool hasActiveMotion = m_activeIndex >= 0 && m_activeIndex < static_cast<int>(motionList.size());
            if (!hasActiveMotion) {
                keyMgr->StopMotionRecording();
                keyMgr->ResetMotionTest();
                m_state = M_NONE;
                m_activeIndex = -1;
                ImGuiMCP::CloseCurrentPopup();
            }
            else {
                auto& motion = motionList[m_activeIndex];
                const float maxT = motion.timeWindow;
                const auto& expectedSequence = m_activePad ? motion.padSequence : motion.pcSequence;

                ImGuiMCP::TextColored({ 1.0f, 0.5f, 0.0f, 1.0f }, "%s", GetLoc("motion.capture_mode", ">>> MOTION CAPTURE/TEST MODE <<<"));
                ImGuiMCP::Text("%s: %s", GetLoc("common.name", "Name"), motion.name);
                ImGuiMCP::Separator(); ImGuiMCP::Spacing();

                const bool isTestFlow = m_state == M_WAITING_TEST || m_state == M_TESTING || m_state == M_TEST_DONE;
                if (isTestFlow) {
                    std::string expected = GetLoc("motion.expected_order", "Expected input order:");
                    for (size_t i = 0; i < expectedSequence.size(); ++i) {
                        expected += " " + std::to_string(i + 1) + ". [" + FormatMotionKey(expectedSequence[i]) + "]";
                        if (i + 1 < expectedSequence.size()) expected += "  ->";
                    }
                    ImGuiMCP::TextWrapped("%s", expected.c_str());
                    ImGuiMCP::Spacing();
                }

                if (m_state == M_WAITING_REC || m_state == M_WAITING_TEST) {
                    ImGuiMCP::Text("%s", GetLoc("motion.press_enter", "Prepare yourself and press [ENTER] to START."));
                    if (!ImGuiMCP::IsKeyDown(ImGuiMCP::ImGuiKey_Enter)) {
                        m_enterArmed = true;
                    }
                    if (m_enterArmed && ImGuiMCP::IsKeyPressed(ImGuiMCP::ImGuiKey_Enter, false)) {
                        m_enterArmed = false;
                        m_uiStartTime = std::chrono::steady_clock::now();
                        if (m_state == M_WAITING_REC) {
                            keyMgr->StartMotionRecording(m_activeIndex, m_activePad);
                            m_state = M_RECORDING;
                        }
                        else {
                            keyMgr->StartMotionTesting(m_activeIndex, m_activePad);
                            m_state = M_TESTING;
                        }
                    }
                }
                else if (m_state == M_RECORDING) {
                    ImGuiMCP::TextColored({ 1.0f, 0.2f, 0.2f, 1.0f }, "%s", GetLoc("motion.recording", ">>> RECORDING IN PROGRESS <<<"));
                    const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - m_uiStartTime).count();
                    const float prog = std::min(elapsed / maxT, 1.0f);
                    char buf[32]; snprintf(buf, sizeof(buf), "%.1f / %.1fs", elapsed, maxT);
                    ImGuiMCP::ProgressBar(prog, { 588.0f, 0.0f }, buf);

                    auto seq = keyMgr->GetRecordedMotion();
                    if (seq.size() > 20) seq.resize(20);
                    std::string captured = GetLoc("motion.captured", "Captured: ");
                    for (size_t i = 0; i < seq.size(); ++i) {
                        captured += std::to_string(i + 1) + ". [" + FormatMotionKey(seq[i]) + "] ";
                    }
                    ImGuiMCP::TextWrapped("%s", captured.c_str());

                    const bool recordingFinished = elapsed >= maxT || !keyMgr->IsRecordingMotion() || seq.size() >= 20;
                    if (recordingFinished) {
                        if (m_activePad) motion.padSequence = seq; else motion.pcSequence = seq;
                        if (keyMgr->IsRecordingMotion()) keyMgr->StopMotionRecording();
                        m_state = M_NONE; m_activeIndex = -1;
                        ImGuiMCP::CloseCurrentPopup();
                    }
                }
                else if (m_state == M_TESTING || m_state == M_TEST_DONE) {
                    // Use the same timer and terminal result as input processing.
                    keyMgr->UpdateMotionTest();
                    const auto testInputs = keyMgr->GetMotionTestInputs();
                    bool correctPrefix = testInputs.size() <= expectedSequence.size();
                    for (size_t i = 0; correctPrefix && i < testInputs.size(); ++i) {
                        correctPrefix = testInputs[i] == expectedSequence[i];
                    }

                    std::string entered = GetLoc("motion.test_inputs", "Inputs entered:");
                    for (size_t i = 0; i < testInputs.size(); ++i) {
                        entered += " " + std::to_string(i + 1) + ". [" + FormatMotionKey(testInputs[i]) + "]";
                        if (i + 1 < testInputs.size()) entered += "  ->";
                    }
                    const auto enteredColor = correctPrefix ? ImGuiMCP::ImVec4{ 0.3f, 1.0f, 0.3f, 1.0f } : ImGuiMCP::ImVec4{ 1.0f, 0.3f, 0.3f, 1.0f };
                    ImGuiMCP::PushTextWrapPos(924.0f);
                    ImGuiMCP::TextColored(enteredColor, "%s", entered.c_str());
                    ImGuiMCP::PopTextWrapPos();
                    ImGuiMCP::Spacing();

                    if (m_state == M_TESTING) {
                        ImGuiMCP::TextColored({ 0.2f, 1.0f, 1.0f, 1.0f }, "%s", GetLoc("motion.testing", ">>> TESTING IN PROGRESS <<<"));
                        ImGuiMCP::Text("%s", GetLoc("motion.execute_now", "Execute the sequence now!"));
                        const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - m_uiStartTime).count();
                        const float prog = std::min(elapsed / maxT, 1.0f);
                        char buf[32]; snprintf(buf, sizeof(buf), "%.1f / %.1fs", elapsed, maxT);
                        ImGuiMCP::ProgressBar(prog, { 588.0f, 0.0f }, buf);
                        if (!keyMgr->IsTestingMotion()) m_state = M_TEST_DONE;
                    }
                    else if (keyMgr->GetMotionTestSuccess()) {
                        ImGuiMCP::TextColored({ 0.2f, 1.0f, 0.2f, 1.0f }, "%s", GetLoc("motion.success", "SUCCESS! Motion executed correctly!"));
                    }
                    else {
                        ImGuiMCP::TextColored({ 1.0f, 0.2f, 0.2f, 1.0f }, "%s", GetLoc("motion.failed", "FAILED! You ran out of time or pressed wrong buttons."));
                    }
                }

                ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();
                if (m_state == M_TEST_DONE) {
                    if (ImGuiMCP::Button(GetLoc("common.close", "Close"))) {
                        keyMgr->ResetMotionTest();
                        m_state = M_NONE; m_activeIndex = -1;
                        ImGuiMCP::CloseCurrentPopup();
                    }
                }
                else if (ImGuiMCP::Button(GetLoc("common.cancel", "Cancel"))) {
                    if (m_state == M_RECORDING) keyMgr->StopMotionRecording();
                    if (m_state == M_TESTING) keyMgr->ResetMotionTest();
                    m_state = M_NONE; m_activeIndex = -1;
                    ImGuiMCP::CloseCurrentPopup();
                }
            }
            ImGuiMCP::EndPopup();
        }
    }

    inline void RenderSummaryDashboard(const std::vector<PluginLogic::ModListener>& listeners, const std::vector<PluginLogic::ModListener>& motionListeners) {
        ImGuiMCP::TextColored({ 0.5f, 1.0f, 0.5f, 1.0f }, "%s", GetLoc("dash.title", "Keys and Combos in Use"));
        ImGuiMCP::TextDisabled("%s", GetLoc("dash.desc", "Overview grouped by physical key for easy identification."));
        ImGuiMCP::Spacing();

        struct DashboardEntry { std::vector<int> actionIDs; std::vector<int> motionIDs; };
        std::vector<std::string> uniqueMods;
        auto addUniqueMod = [&](const std::string& modName) {
            if (std::find(uniqueMods.begin(), uniqueMods.end(), modName) == uniqueMods.end()) uniqueMods.push_back(modName);
            };

        for (const auto& l : listeners) addUniqueMod(l.modName);
        for (const auto& l : motionListeners) addUniqueMod(l.modName);

        static char dashFilterName[128] = "";
        static std::string dashSelectedKeyFilter = "";
        static char dashKeySearchBuf[128] = "";
        static std::string dashSelectedModFilter = "";
        static char dashModSearchBuf[128] = "";

        ImGuiMCP::TextColored({ 0.5f, 0.8f, 1.0f, 1.0f }, "%s", GetLoc("common.filters", "Search Filters:"));
        ImGuiMCP::PushItemWidth(180.0f);

        ImGuiMCP::InputText(GetLoc("common.name", "Name"), dashFilterName, sizeof(dashFilterName));
        ImGuiMCP::SameLine();

        if (ImGuiMCP::BeginCombo(GetLoc("common.key", "Key"), dashSelectedKeyFilter.empty() ? GetLoc("dash.all_keys", "All Keys") : dashSelectedKeyFilter.c_str())) {
            ImGuiMCP::InputText((std::string(GetLoc("common.search", "Search")) + "##dashKeySearch").c_str(), dashKeySearchBuf, sizeof(dashKeySearchBuf));
            std::string searchLower = ToLower(dashKeySearchBuf);
            ImGuiMCP::Separator();

            if (ImGuiMCP::Selectable(GetLoc("dash.all_keys", "All Keys"), dashSelectedKeyFilter.empty())) dashSelectedKeyFilter = "";

            for (size_t k = 1; k < std::size(pcKeyNames); ++k) {
                std::string kName = pcKeyNames[k];
                if (searchLower.empty() || ToLower(kName).find(searchLower) != std::string::npos) {
                    if (ImGuiMCP::Selectable((kName + " (PC)").c_str(), dashSelectedKeyFilter == kName + " (PC)")) dashSelectedKeyFilter = kName + " (PC)";
                }
            }
            for (size_t k = 1; k < std::size(gamepadKeyNames); ++k) {
                std::string kName = gamepadKeyNames[k];
                if (searchLower.empty() || ToLower(kName).find(searchLower) != std::string::npos) {
                    if (ImGuiMCP::Selectable((kName + " (PAD)").c_str(), dashSelectedKeyFilter == kName + " (PAD)")) dashSelectedKeyFilter = kName + " (PAD)";
                }
            }
            ImGuiMCP::EndCombo();
        }
        ImGuiMCP::SameLine();

        if (ImGuiMCP::BeginCombo(GetLoc("common.mod", "Mod"), dashSelectedModFilter.empty() ? GetLoc("dash.all_mods", "All Mods") : dashSelectedModFilter.c_str())) {
            ImGuiMCP::InputText((std::string(GetLoc("common.search", "Search")) + "##dashModSearch").c_str(), dashModSearchBuf, sizeof(dashModSearchBuf));
            std::string modSearchLower = ToLower(dashModSearchBuf);
            ImGuiMCP::Separator();

            if (ImGuiMCP::Selectable(GetLoc("dash.all_mods", "All Mods"), dashSelectedModFilter.empty())) dashSelectedModFilter = "";
            if (uniqueMods.empty()) {
                ImGuiMCP::TextDisabled("%s", GetLoc("dash.no_mods", "No mods connected at the moment"));
            }
            else {
                for (const auto& modName : uniqueMods) {
                    if (modSearchLower.empty() || ToLower(modName).find(modSearchLower) != std::string::npos) {
                        if (ImGuiMCP::Selectable(modName.c_str(), dashSelectedModFilter == modName)) dashSelectedModFilter = modName;
                    }
                }
            }
            ImGuiMCP::EndCombo();
        }
        ImGuiMCP::PopItemWidth();

        ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        std::map<std::string, DashboardEntry> keyUsageMap;
        std::string lowerDashFilterName = ToLower(dashFilterName);

        for (size_t i = 0; i < actionList.size(); ++i) {
            const auto& action = actionList[i];
            if (action.pcMainKey == 0 && action.gamepadMainKey == 0) continue;
            if (!lowerDashFilterName.empty() && ToLower(action.name).find(lowerDashFilterName) == std::string::npos) continue;

            bool modMatch = dashSelectedModFilter.empty();
            if (!dashSelectedModFilter.empty()) {
                for (const auto& l : listeners) {
                    if (l.actionID == static_cast<int>(i) && l.modName == dashSelectedModFilter) { modMatch = true; break; }
                }
            }
            if (!modMatch) continue;

            auto addKey = [&](const std::string& keyName) {
                if (!keyName.empty() && keyName != "None") {
                    if (!dashSelectedKeyFilter.empty() && keyName != dashSelectedKeyFilter) return;
                    auto& vec = keyUsageMap[keyName].actionIDs;
                    if (std::find(vec.begin(), vec.end(), static_cast<int>(i)) == vec.end()) vec.push_back(static_cast<int>(i));
                }
                };

            if (action.pcMainKey != 0) addKey(std::string(pcKeyNames[GetIndexFromID(action.pcMainKey, pcKeyIDs, std::size(pcKeyIDs))]) + " (PC)");
            if (action.pcModifierKey != 0) addKey(std::string(pcKeyNames[GetIndexFromID(action.pcModifierKey, pcKeyIDs, std::size(pcKeyIDs))]) + " (PC)");
            if (action.gamepadMainKey != 0) addKey(std::string(gamepadKeyNames[GetIndexFromID(action.gamepadMainKey, gamepadKeyIDs, std::size(gamepadKeyIDs))]) + " (PAD)");
            if (action.gamepadModifierKey != 0) addKey(std::string(gamepadKeyNames[GetIndexFromID(action.gamepadModifierKey, gamepadKeyIDs, std::size(gamepadKeyIDs))]) + " (PAD)");
        }

        for (size_t i = 0; i < motionList.size(); ++i) {
            const auto& motion = motionList[i];
            if (motion.pcSequence.empty() && motion.padSequence.empty()) continue;
            if (!lowerDashFilterName.empty() && ToLower(motion.name).find(lowerDashFilterName) == std::string::npos) continue;

            bool modMatch = dashSelectedModFilter.empty();
            if (!dashSelectedModFilter.empty()) {
                for (const auto& l : motionListeners) {
                    if (l.actionID == static_cast<int>(i) && l.modName == dashSelectedModFilter) { modMatch = true; break; }
                }
            }
            if (!modMatch) continue;

            auto addMotionKey = [&](uint32_t keyID, bool isPad) {
                std::string keyName = FormatMotionKey(keyID) + (isPad ? " (PAD)" : " (PC)");
                if (!dashSelectedKeyFilter.empty() && keyName != dashSelectedKeyFilter) return;
                auto& vec = keyUsageMap[keyName].motionIDs;
                if (std::find(vec.begin(), vec.end(), static_cast<int>(i)) == vec.end()) vec.push_back(static_cast<int>(i));
                };

            for (uint32_t k : motion.pcSequence) addMotionKey(k, false);
            for (uint32_t k : motion.padSequence) addMotionKey(k, true);
        }

        if (keyUsageMap.empty()) {
            ImGuiMCP::TextDisabled("%s", GetLoc("dash.no_results", "No results match the selected filters."));
            return;
        }

        if (ImGuiMCP::BeginTable("SummaryTable", 4, ImGuiMCP::ImGuiTableFlags_Borders | ImGuiMCP::ImGuiTableFlags_RowBg | ImGuiMCP::ImGuiTableFlags_Resizable)) {
            ImGuiMCP::TableSetupColumn(GetLoc("dash.col_action", "Action / ID"), ImGuiMCP::ImGuiTableColumnFlags_WidthFixed, 180.0f);
            ImGuiMCP::TableSetupColumn(GetLoc("dash.col_keys", "Keys and Combos"), ImGuiMCP::ImGuiTableColumnFlags_WidthStretch);
            ImGuiMCP::TableSetupColumn(GetLoc("dash.col_timings", "Timings"), ImGuiMCP::ImGuiTableColumnFlags_WidthFixed, 130.0f);
            ImGuiMCP::TableSetupColumn(GetLoc("common.connected_mods", "Connected Mods"), ImGuiMCP::ImGuiTableColumnFlags_WidthStretch);
            ImGuiMCP::TableHeadersRow();

            for (const auto& pair : keyUsageMap) {
                const std::string& keyName = pair.first;
                ImGuiMCP::TableNextRow();
                ImGuiMCP::TableSetColumnIndex(0);

                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Text, { 0.8f, 0.8f, 1.0f, 1.0f });
                bool isNodeOpen = ImGuiMCP::TreeNodeEx(keyName.c_str(), ImGuiMCP::ImGuiTreeNodeFlags_SpanFullWidth | ImGuiMCP::ImGuiTreeNodeFlags_DefaultOpen);
                ImGuiMCP::PopStyleColor();

                if (isNodeOpen) {
                    for (int actionID : pair.second.actionIDs) {
                        const auto& action = actionList[actionID];
                        ImGuiMCP::TableNextRow();
                        ImGuiMCP::TableSetColumnIndex(0);
                        ImGuiMCP::Indent();
                        ImGuiMCP::TextColored({ 0.7f, 0.7f, 0.7f, 1.0f }, GetLoc("common.id", "ID: %d - %s"), actionID, action.name);
                        ImGuiMCP::Unindent();

                        ImGuiMCP::TableSetColumnIndex(1);
                        ImGuiMCP::TextWrapped("%s", GetActionSummary(action).c_str());

                        ImGuiMCP::TableSetColumnIndex(2);
                        ImGuiMCP::Text("%s: %.2fs\n%s: %.2fs", GetLoc("action.tap_window", "Window"), action.tapWindow, GetLoc("action.hold_time", "Hold"), action.holdDuration);

                        ImGuiMCP::TableSetColumnIndex(3);
                        bool hasMod = false;
                        for (const auto& l : listeners) {
                            if (l.actionID == actionID) {
                                ImGuiMCP::BulletText("%s (%s)", l.modName.c_str(), l.purpose.c_str());
                                hasMod = true;
                            }
                        }
                        if (!hasMod) ImGuiMCP::TextDisabled("%s", GetLoc("common.none", "None"));
                    }

                    for (int motionID : pair.second.motionIDs) {
                        const auto& motion = motionList[motionID];
                        ImGuiMCP::TableNextRow();
                        ImGuiMCP::TableSetColumnIndex(0);
                        ImGuiMCP::Indent();
                        ImGuiMCP::TextColored({ 0.9f, 0.7f, 0.3f, 1.0f }, "%s: %d", GetLoc("common.motion_id", "Motion ID"), motionID);
                        ImGuiMCP::TextColored({ 0.7f, 0.7f, 0.7f, 1.0f }, "%s", motion.name);
                        ImGuiMCP::Unindent();

                        ImGuiMCP::TableSetColumnIndex(1);
                        std::string seqSummary = "";
                        if (!motion.pcSequence.empty()) {
                            seqSummary += GetLoc("common.pc", "PC") + std::string(": ");
                            for (uint32_t k : motion.pcSequence) seqSummary += "[" + FormatMotionKey(k) + "] ";
                        }
                        if (!motion.padSequence.empty()) {
                            if (!seqSummary.empty()) seqSummary += "  |  ";
                            seqSummary += GetLoc("common.pad", "PAD") + std::string(": ");
                            for (uint32_t k : motion.padSequence) seqSummary += "[" + FormatMotionKey(k) + "] ";
                        }
                        ImGuiMCP::TextWrapped("%s", seqSummary.empty() ? GetLoc("common.none", "None") : seqSummary.c_str());

                        ImGuiMCP::TableSetColumnIndex(2);
                        ImGuiMCP::Text("%s: %.2fs", GetLoc("action.tap_window", "Window"), motion.timeWindow);

                        ImGuiMCP::TableSetColumnIndex(3);
                        bool hasMod = false;
                        for (const auto& l : motionListeners) {
                            if (l.actionID == motionID) {
                                ImGuiMCP::BulletText("%s (%s)", l.modName.c_str(), l.purpose.c_str());
                                hasMod = true;
                            }
                        }
                        if (!hasMod) ImGuiMCP::TextDisabled("%s", GetLoc("common.none", "None"));
                    }
                    ImGuiMCP::TreePop();
                }
            }
            ImGuiMCP::EndTable();
        }
    }

    inline void RenderDashboardMenu() {
        ImGuiMCP::Text("%s", GetLoc("dash.header", "Input Manager - Dashboard"));
        ImGuiMCP::Separator(); ImGuiMCP::Spacing();
        auto listeners = PluginLogic::KeyManager::GetSingleton()->GetListeners();
        auto motionListeners = PluginLogic::KeyManager::GetSingleton()->GetMotionListeners();
        RenderSummaryDashboard(listeners, motionListeners);
    }

    inline void RenderGesturesMenu() {
        ImGuiMCP::Text("%s", GetLoc("gesture.title", "Input Manager - Gestures and Movements (Beta)"));
        ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        bool hasGestureConflict = false;
        std::string gestureErrorMsg;
        for (size_t i = 0; i < movementList.size(); ++i) {
            for (size_t j = i + 1; j < movementList.size(); ++j) {
                if (SanitizeFileName(movementList[i].name) == SanitizeFileName(movementList[j].name)) {
                    hasGestureConflict = true;
                    gestureErrorMsg = GetLoc("error.dup_gesture", "DUPLICATE NAME: Gestures conflict. Please choose unique names.");
                    break;
                }
            }
            if (hasGestureConflict) break;
        }

        if (hasGestureConflict) {
            ImGuiMCP::TextColored({ 1.0f, 0.2f, 0.2f, 1.0f }, "%s", GetLoc("error.conflict_title", "[CONFIGURATION ERROR]"));
            ImGuiMCP::TextColored({ 1.0f, 0.8f, 0.2f, 1.0f }, "%s", gestureErrorMsg.c_str());
            ImGuiMCP::TextColored({ 0.7f, 0.7f, 0.7f, 1.0f }, "%s", GetLoc("error.resolve_gesture", "Resolve the duplication by changing the gesture's name."));
            ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();
        }

        ImGuiMCP::BeginDisabled(hasGestureConflict);
        ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, { 0.1f, 0.5f, 0.1f, 1.0f });
        ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonHovered, { 0.2f, 0.6f, 0.2f, 1.0f });
        ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonActive, { 0.1f, 0.4f, 0.1f, 1.0f });

        if (ImGuiMCP::Button(GetLoc("gesture.save_btn", "Save and Apply Gestures"))) {
            SaveSettingsToJson();
            SaveGesturesToJson();
        }

        ImGuiMCP::PopStyleColor(3);
        ImGuiMCP::EndDisabled();

        ImGuiMCP::SameLine();
        if (ImGuiMCP::Button(GetLoc("gesture.add_btn", "Add New Gesture"))) {
            MovementEntry newGesture;
            std::string baseName = GetLoc("gesture.default_name", "New Gesture");
            std::string finalName = baseName;
            int counter = 1;

            bool exists = true;
            while (exists) {
                exists = false;
                for (const auto& g : movementList) {
                    if (std::string(g.name) == finalName) { exists = true; break; }
                }
                if (exists) {
                    finalName = baseName + " " + std::to_string(counter);
                    counter++;
                }
            }
            strncpy_s(newGesture.name, finalName.c_str(), sizeof(newGesture.name) - 1);
            movementList.push_back(newGesture);
        }
        ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        ImGuiMCP::Checkbox(GetLoc("gesture.show_trail", "Show Gesture Trail in Game (Overlay)"), &showGestureTrail);

        ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        static int recordingIndex = -1;
        static int testingIndex = -1;
        static bool isWaitingForEnter = false;
        static std::vector<GestureMath::Point2D> tempPoints;
        static float lastScore = -1.0f;

        bool isCapturing = (recordingIndex != -1 || testingIndex != -1);

        if (isCapturing) {
            ImGuiMCP::TextColored({ 1.0f, 0.5f, 0.0f, 1.0f }, "%s", GetLoc("gesture.capture_mode", ">>> GESTURE CAPTURE MODE <<<"));

            if (isWaitingForEnter) {
                ImGuiMCP::Text("%s", GetLoc("gesture.press_enter", "Position the mouse where desired and press [ENTER] to START recording."));
                if (ImGuiMCP::IsKeyPressed(ImGuiMCP::ImGuiKey_Enter)) isWaitingForEnter = false;
            }
            else {
                ImGuiMCP::TextColored({ 1.0f, 0.2f, 0.2f, 1.0f }, "%s", GetLoc("gesture.recording", "[RECORDING] Move the mouse. Press [ENTER] again to FINISH."));

                auto io = ImGuiMCP::GetIO();
                float mouseX = io->MousePos.x;
                float mouseY = io->MousePos.y;

                if (tempPoints.empty()) tempPoints.push_back({ mouseX, mouseY });
                else {
                    float dx = mouseX - tempPoints.back().x;
                    float dy = mouseY - tempPoints.back().y;
                    if (dx * dx + dy * dy > 4.0f) tempPoints.push_back({ mouseX, mouseY });
                }

                if (tempPoints.size() > 1) {
                    ImGuiMCP::ImVec2 oldPos; ImGuiMCP::GetCursorScreenPos(&oldPos);
                    ImGuiMCP::ImDrawList* draw_list = ImGuiMCP::GetWindowDrawList();
                    size_t totalPoints = tempPoints.size();
                    for (size_t i = 1; i < totalPoints; ++i) {
                        ImGuiMCP::ImVec2 p1 = { tempPoints[i - 1].x, tempPoints[i - 1].y };
                        ImGuiMCP::ImVec2 p2 = { tempPoints[i].x, tempPoints[i].y };
                        float progress = (float)i / (totalPoints - 1);
                        ImGuiMCP::ImU32 lineColor = ImGuiMCP::GetColorU32({ progress, 1.0f - progress, 0.0f, 1.0f });
                        ImGuiMCP::ImDrawListManager::AddLine(draw_list, p1, p2, lineColor, 3.0f);
                    }
                    ImGuiMCP::SetCursorScreenPos(oldPos);
                }

                if (ImGuiMCP::IsKeyPressed(ImGuiMCP::ImGuiKey_Enter)) {
                    if (recordingIndex != -1) {
                        movementList[recordingIndex].rawPoints = tempPoints;
                        movementList[recordingIndex].normalizedPoints = GestureMath::NormalizeGesture(tempPoints);
                    }
                    else if (testingIndex != -1) {
                        std::vector<GestureMath::Point2D> testNorm = GestureMath::NormalizeGesture(tempPoints);
                        lastScore = GestureMath::GetMatchScore(movementList[testingIndex].normalizedPoints, testNorm);
                    }
                    recordingIndex = -1; testingIndex = -1; tempPoints.clear();
                }
            }
            ImGuiMCP::BeginDisabled();
        }

        for (size_t i = 0; i < movementList.size(); ++i) {
            auto& gesture = movementList[i];
            ImGuiMCP::PushID(static_cast<int>(i));
            std::string headerLabel = "[" + std::to_string(i) + "] " + std::string(gesture.name) + "###gestureHeader_" + std::to_string(i);

            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Header, { 0.2f, 0.2f, 0.3f, 1.0f });

            if (ImGuiMCP::CollapsingHeader(headerLabel.c_str())) {
                ImGuiMCP::PopStyleColor();
                ImGuiMCP::Indent(); ImGuiMCP::Spacing();

                ImGuiMCP::InputText(GetLoc("common.name", "Name"), gesture.name, sizeof(gesture.name));
                ImGuiMCP::Spacing();

                int currentId = static_cast<int>(i);
                ImGuiMCP::PushItemWidth(200.0f);
                if (ImGuiMCP::InputInt(GetLoc("common.id", "ID"), &currentId, 1, 10, ImGuiMCP::ImGuiInputTextFlags_EnterReturnsTrue)) {
                    if (currentId >= 0 && currentId < static_cast<int>(movementList.size()) && currentId != i) std::swap(movementList[i], movementList[currentId]);
                }
                ImGuiMCP::PopItemWidth();
                ImGuiMCP::SameLine();

                ImGuiMCP::BeginDisabled(i == 0);
                if (ImGuiMCP::Button(GetLoc("common.move_up", "Move Up"))) std::swap(movementList[i], movementList[i - 1]);
                ImGuiMCP::EndDisabled();
                ImGuiMCP::SameLine();

                ImGuiMCP::BeginDisabled(i == movementList.size() - 1);
                if (ImGuiMCP::Button(GetLoc("common.move_down", "Move Down"))) std::swap(movementList[i], movementList[i + 1]);
                ImGuiMCP::EndDisabled();

                ImGuiMCP::Spacing();
                ImGuiMCP::SliderFloat(GetLoc("gesture.accuracy", "Required Accuracy"), &gesture.requiredAccuracy, 0.50f, 0.99f, "%.2f");
                ImGuiMCP::Spacing();

                ImGuiMCP::Text("%s", GetLoc("gesture.preview", "Recorded Drawing (Preview):"));
                if (!gesture.normalizedPoints.empty()) {
                    ImGuiMCP::ImVec2 p0; ImGuiMCP::GetCursorScreenPos(&p0);
                    ImGuiMCP::Dummy({ 240.0f, 240.0f });
                    ImGuiMCP::ImVec2 pEnd; ImGuiMCP::GetCursorScreenPos(&pEnd);
                    float minX = 99999.0f, maxX = -99999.0f, minY = 99999.0f, maxY = -99999.0f;

                    for (const auto& p : gesture.normalizedPoints) {
                        if (p.x < minX) minX = p.x; if (p.x > maxX) maxX = p.x;
                        if (p.y < minY) minY = p.y; if (p.y > maxY) maxY = p.y;
                    }

                    float rangeX = std::max(maxX - minX, 0.001f);
                    float rangeY = std::max(maxY - minY, 0.001f);
                    float maxRange = std::max(rangeX, rangeY);
                    float scale = 160.0f / maxRange;

                    float centerX = p0.x + 120.0f; float centerY = p0.y + 120.0f;
                    float midX = minX + (rangeX * 0.5f); float midY = minY + (rangeY * 0.5f);

                    size_t totalPoints = gesture.normalizedPoints.size();
                    if (totalPoints > 1) {
                        ImGuiMCP::ImDrawList* draw_list = ImGuiMCP::GetWindowDrawList();
                        for (size_t j = 1; j < totalPoints; ++j) {
                            auto p1 = gesture.normalizedPoints[j - 1]; auto p2 = gesture.normalizedPoints[j];
                            float x1 = centerX + ((p1.x - midX) * scale); float y1 = centerY + ((p1.y - midY) * scale);
                            float x2 = centerX + ((p2.x - midX) * scale); float y2 = centerY + ((p2.y - midY) * scale);

                            float progress = (float)j / (totalPoints - 1);
                            ImGuiMCP::ImU32 lineColor = ImGuiMCP::GetColorU32({ progress, 1.0f - progress, 0.0f, 1.0f });
                            ImGuiMCP::ImDrawListManager::AddLine(draw_list, { x1, y1 }, { x2, y2 }, lineColor, 3.0f);
                        }
                    }
                    ImGuiMCP::SetCursorScreenPos(pEnd);
                }
                else {
                    ImGuiMCP::TextColored({ 0.6f, 0.6f, 0.6f, 1.0f }, "%s", GetLoc("gesture.no_record", "[ NO GESTURE RECORDED ]"));
                }

                ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

                if (ImGuiMCP::Button(GetLoc("gesture.rec_btn", "Record Movement"))) {
                    recordingIndex = static_cast<int>(i); testingIndex = -1; tempPoints.clear(); lastScore = -1.0f; isWaitingForEnter = true;
                }
                ImGuiMCP::SameLine();
                if (ImGuiMCP::Button(GetLoc("gesture.test_btn", "Validate Movement (Test)"))) {
                    testingIndex = static_cast<int>(i); recordingIndex = -1; tempPoints.clear(); lastScore = -1.0f; isWaitingForEnter = true;
                }

                if (lastScore >= 0.0f && testingIndex == -1 && recordingIndex == -1) {
                    ImGuiMCP::Spacing();
                    if (lastScore >= gesture.requiredAccuracy) {
                        ImGuiMCP::TextColored({ 0.2f, 1.0f, 0.2f, 1.0f }, GetLoc("gesture.test_result", "Last Test: %.1f%% Accuracy (Requires: %.1f%%)"), lastScore * 100.0f, gesture.requiredAccuracy * 100.0f);
                    }
                    else {
                        ImGuiMCP::TextColored({ 1.0f, 0.2f, 0.2f, 1.0f }, GetLoc("gesture.test_result", "Last Test: %.1f%% Accuracy (Requires: %.1f%%)"), lastScore * 100.0f, gesture.requiredAccuracy * 100.0f);
                    }
                }

                ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();
                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, { 0.6f, 0.2f, 0.2f, 1.0f });
                if (ImGuiMCP::Button(GetLoc("common.delete", "Delete"))) {
                    movementList.erase(movementList.begin() + i);
                    ImGuiMCP::PopStyleColor();
                    ImGuiMCP::Unindent();
                    ImGuiMCP::PopID();
                    break;
                }
                ImGuiMCP::PopStyleColor();
                ImGuiMCP::Unindent(); ImGuiMCP::Spacing();
            }
            else { ImGuiMCP::PopStyleColor(); }
            ImGuiMCP::PopID();
        }
        if (isCapturing) ImGuiMCP::EndDisabled();
    }

    inline bool HasConflicts(std::string& outErrorMsg) {
        // Sequência ativa e inválida não pode ser salva (FR-017).
        for (const auto& action : actionList) {
            for (const bool gamepad : { false, true }) {
                const auto& sequence = gamepad ? action.gamepadSequence : action.pcSequence;
                if (!sequence.enabled) continue;
                const auto validation = PluginLogic::ValidateSequence(sequence, gamepad);
                if (!validation.Ok()) {
                    char errBuf[512];
                    snprintf(errBuf, sizeof(errBuf),
                        GetLoc("error.invalid_sequence", "INVALID SEQUENCE: '%s' (%s): %s"),
                        action.name, gamepad ? "Gamepad" : "PC", validation.message.c_str());
                    outErrorMsg = errBuf;
                    return true;
                }
            }
        }

        for (size_t i = 0; i < actionList.size(); ++i) {
            for (size_t j = i + 1; j < actionList.size(); ++j) {
                const auto& a = actionList[i];
                const auto& b = actionList[j];

                if (SanitizeFileName(a.name) == SanitizeFileName(b.name)) {
                    char errBuf[512];
                    snprintf(errBuf, sizeof(errBuf), GetLoc("error.dup_action_name", "DUPLICATE NAME: Actions '%s' and '%s' will generate the same file. Please choose unique names."), a.name, b.name);
                    outErrorMsg = errBuf;
                    return true;
                }

                auto CheckComboConflict = [](
                    int aMKey, int aMAct, int aMTap, int aModKey, int aModAct, int aModTap, int aGest, int aTapHoldOrder,
                    int bMKey, int bMAct, int bMTap, int bModKey, int bModAct, int bModTap, int bGest, int bTapHoldOrder) {

                        if (aMKey == 0 || bMKey == 0) return false;
                        if (IsTapHoldPair(aMAct, aModAct) &&
                            IsTapHoldPair(bMAct, bModAct) &&
                            aTapHoldOrder != bTapHoldOrder) {
                            return false;
                        }

                        struct K { int key; int act; int tap; int gest; };

                        auto make_key = [](int key, int act, int tap, int gest) -> K {
                            if (act == 0) return { 0, 0, 0, -1 }; // Ignore

                            // AJUSTE: Só normaliza Press (4) para Hold (2) se o modo avançado NÃO estiver ativo
                            int normAct = (!advancedMode && act == 4) ? 2 : act;

                            if (normAct == 3) return { 0, 3, 0, gest }; // Gesto ignora a tecla real na checagem cruzada
                            return { key, normAct, (normAct == 1 || normAct == 5 || normAct == 6) ? tap : 1, -1 };
                            };

                        K a1 = make_key(aMKey, aMAct, aMTap, -1);
                        K a2 = make_key(aModKey, aModAct, aModTap, aGest);

                        K b1 = make_key(bMKey, bMAct, bMTap, -1);
                        K b2 = make_key(bModKey, bModAct, bModTap, bGest);

                        auto match = [](K x, K y) {
                            if (x.act == 0 && y.act == 0) return true;  // Ambos ignorados
                            if (x.act == 0 || y.act == 0) return false; // Apenas um ignorado

                            if (x.act == 3 && y.act == 3) return x.gest == y.gest; // Gestos

                            return (x.key == y.key) && (x.act == y.act) && (x.tap == y.tap);
                            };

                        // Avalia Combinação Direta ou Combinação Reversa
                        return (match(a1, b1) && match(a2, b2)) || (match(a1, b2) && match(a2, b1));
                    };

                // Sequências (FR-018): passos iguais (tecla, estado, contagem)
                // conflitam; stepGap não diferencia.
                if (a.pcSequence.enabled && b.pcSequence.enabled &&
                    a.pcSequence.steps == b.pcSequence.steps) {
                    char errBuf[512];
                    snprintf(errBuf, sizeof(errBuf), GetLoc("error.conflict_pc", "PC CONFLICT: '%s' and '%s' use the exact same keys, states, and tap counts."), a.name, b.name);
                    outErrorMsg = errBuf;
                    return true;
                }
                if (a.gamepadSequence.enabled && b.gamepadSequence.enabled &&
                    a.gamepadSequence.steps == b.gamepadSequence.steps) {
                    char errBuf[512];
                    snprintf(errBuf, sizeof(errBuf), GetLoc("error.conflict_pad", "GAMEPAD CONFLICT: '%s' and '%s' use the exact same keys, states, and tap counts."), a.name, b.name);
                    outErrorMsg = errBuf;
                    return true;
                }

                // Combos de um dispositivo em modo sequência ficam inativos (F2).
                const bool pcCombosActive = !a.pcSequence.enabled && !b.pcSequence.enabled;
                const bool padCombosActive = !a.gamepadSequence.enabled && !b.gamepadSequence.enabled;

                // Check PC configuration
                if (pcCombosActive && CheckComboConflict(
                    a.pcMainKey, a.pcMainAction, a.pcMainTapCount, a.pcModifierKey, a.pcModAction, a.pcModTapCount, a.gestureIndex, a.pcTapHoldOrder,
                    b.pcMainKey, b.pcMainAction, b.pcMainTapCount, b.pcModifierKey, b.pcModAction, b.pcModTapCount, b.gestureIndex, b.pcTapHoldOrder)) {

                    char errBuf[512];
                    snprintf(errBuf, sizeof(errBuf), GetLoc("error.conflict_pc", "PC CONFLICT: '%s' and '%s' use the exact same keys, states, and tap counts."), a.name, b.name);
                    outErrorMsg = errBuf;
                    return true;
                }

                // Check Gamepad configuration
                if (padCombosActive && CheckComboConflict(
                    a.gamepadMainKey, a.gamepadMainAction, a.gamepadMainTapCount, a.gamepadModifierKey, a.gamepadModAction, a.gamepadModTapCount, a.gestureIndex, a.gamepadTapHoldOrder,
                    b.gamepadMainKey, b.gamepadMainAction, b.gamepadMainTapCount, b.gamepadModifierKey, b.gamepadModAction, b.gamepadModTapCount, b.gestureIndex, b.gamepadTapHoldOrder)) {

                    char errBuf[512];
                    snprintf(errBuf, sizeof(errBuf), GetLoc("error.conflict_pad", "GAMEPAD CONFLICT: '%s' and '%s' use the exact same keys, states, and tap counts."), a.name, b.name);
                    outErrorMsg = errBuf;
                    return true;
                }
            }
        }
        return false;
    }

    // Verdadeiro se a ação usa Tap em algum lugar ativo (R2): só então a
    // janela personalizada é limitada pela janela global de toques.
    inline bool ActionUsesTap(const ActionEntry& a) {
        const bool pcComboActive = !a.pcSequence.enabled;
        const bool padComboActive = !a.gamepadSequence.enabled;
        return (pcComboActive && (a.pcMainAction == 1 || a.pcModAction == 1)) ||
            (padComboActive && (a.gamepadMainAction == 1 || a.gamepadModAction == 1)) ||
            PluginLogic::SequenceUsesTap(a.pcSequence) ||
            PluginLogic::SequenceUsesTap(a.gamepadSequence);
    }

    inline bool ActionUsesTrigger(const ActionEntry& a) {
        return (!a.pcSequence.enabled && IsTriggerState(a.pcMainAction)) ||
            (!a.gamepadSequence.enabled && IsTriggerState(a.gamepadMainAction));
    }

    inline void EnforceSafeGuards() {
        if (advancedMode) return;

        for (size_t i = 0; i < actionList.size(); ++i) {
            auto& a = actionList[i];

            if (a.useCustomTimings && ActionUsesTap(a) && a.tapWindow > globalTapWindow) {
                a.tapWindow = globalTapWindow;
            }

            for (size_t j = 0; j < actionList.size(); ++j) {
                if (i == j) continue;
                auto& b = actionList[j];

                // REGRA 1: HOLD/PRESS CONFLITANTE COMO ÂNCORA
                if (a.pcMainKey != 0 && (a.pcMainAction == 2 || a.pcMainAction == 4) && a.pcModifierKey == 0) {
                    if ((b.pcModifierKey == a.pcMainKey) || (b.pcMainKey == a.pcMainKey && b.pcModifierKey != 0)) {
                        if (a.holdDuration < 1.0f) a.holdDuration = 1.0f;
                    }
                }
                if (a.gamepadMainKey != 0 && (a.gamepadMainAction == 2 || a.gamepadMainAction == 4) && a.gamepadModifierKey == 0) {
                    if ((b.gamepadModifierKey == a.gamepadMainKey) || (b.gamepadMainKey == a.gamepadMainKey && b.gamepadModifierKey != 0)) {
                        if (a.holdDuration < 1.0f) a.holdDuration = 1.0f;
                    }
                }

            }
        }
    }

    // Checkbox "Use sequence" do dispositivo. Ao ativar com menos de 2
    // passos, cria passos vazios para o jogador preencher (FR-017).
    inline void RenderSequenceToggle(PluginLogic::SequenceConfig& sequence, const char* id) {
        const std::string label = std::string(GetLoc("action.sequence.use", "Use sequence")) + id;
        if (ImGuiMCP::Checkbox(label.c_str(), &sequence.enabled) && sequence.enabled) {
            while (sequence.steps.size() < static_cast<std::size_t>(PluginLogic::kMinSequenceSteps)) {
                sequence.steps.push_back({});
            }
        }
    }

    // Editor de passos de uma sequência (FR-017).
    inline void RenderSequenceEditor(PluginLogic::SequenceConfig& sequence, bool gamepad) {
        const char* const* names = gamepad ? gamepadKeyNames : pcKeyNames;
        const int* ids = gamepad ? gamepadKeyIDs : pcKeyIDs;
        const int keyCount = gamepad ?
            static_cast<int>(std::size(gamepadKeyIDs)) :
            static_cast<int>(std::size(pcKeyIDs));
        static constexpr int kStepStates[] = {
            PluginLogic::kStepStateTap,
            PluginLogic::kStepStateHold,
            PluginLogic::kStepStatePress
        };

        ImGuiMCP::PushID(gamepad ? "padSequence" : "pcSequence");
        int removeIndex = -1;
        int swapIndex = -1;  // troca idx com idx + 1
        const int stepCount = static_cast<int>(sequence.steps.size());
        for (int idx = 0; idx < stepCount; ++idx) {
            auto& step = sequence.steps[static_cast<std::size_t>(idx)];
            ImGuiMCP::PushID(idx);

            ImGuiMCP::Text("%d.", idx + 1);
            ImGuiMCP::SameLine();
            int keyIdx = GetIndexFromID(static_cast<int>(step.key), ids, keyCount);
            ImGuiMCP::SetNextItemWidth(170.0f);
            if (SearchableCombo("##seqKey", &keyIdx, names, keyCount)) {
                step.key = static_cast<uint32_t>(ids[keyIdx]);
            }

            ImGuiMCP::SameLine();
            ImGuiMCP::SetNextItemWidth(100.0f);
            if (ImGuiMCP::BeginCombo("##seqState", GetStateName(step.state))) {
                for (int state : kStepStates) {
                    if (ImGuiMCP::Selectable(GetStateName(state), step.state == state)) {
                        step.state = state;
                        if (state != PluginLogic::kStepStateTap) step.count = 1;
                    }
                }
                ImGuiMCP::EndCombo();
            }

            if (step.state == PluginLogic::kStepStateTap) {
                ImGuiMCP::SameLine();
                ImGuiMCP::SetNextItemWidth(90.0f);
                const std::string countLabel = std::string(GetLoc("action.count", "Count")) + "##seqCount";
                ImGuiMCP::InputInt(countLabel.c_str(), &step.count);
                step.count = std::clamp(step.count, 1, PluginLogic::kMaxSequenceStepCount);
            }

            ImGuiMCP::SameLine();
            ImGuiMCP::BeginDisabled(idx == 0);
            if (ImGuiMCP::Button((std::string(GetLoc("common.move_up", "Move Up")) + "##seqUp").c_str())) swapIndex = idx - 1;
            ImGuiMCP::EndDisabled();
            ImGuiMCP::SameLine();
            ImGuiMCP::BeginDisabled(idx == stepCount - 1);
            if (ImGuiMCP::Button((std::string(GetLoc("common.move_down", "Move Down")) + "##seqDown").c_str())) swapIndex = idx;
            ImGuiMCP::EndDisabled();
            ImGuiMCP::SameLine();
            if (ImGuiMCP::Button((std::string(GetLoc("common.delete", "Delete")) + "##seqDel").c_str())) removeIndex = idx;

            ImGuiMCP::PopID();
        }

        if (swapIndex >= 0 && swapIndex + 1 < stepCount) {
            std::swap(
                sequence.steps[static_cast<std::size_t>(swapIndex)],
                sequence.steps[static_cast<std::size_t>(swapIndex) + 1]);
        }
        if (removeIndex >= 0 && removeIndex < stepCount) {
            sequence.steps.erase(sequence.steps.begin() + removeIndex);
        }

        ImGuiMCP::BeginDisabled(sequence.steps.size() >= static_cast<std::size_t>(PluginLogic::kMaxSequenceSteps));
        if (ImGuiMCP::Button(GetLoc("action.sequence.add_step", "Add Step"))) {
            sequence.steps.push_back({});
        }
        ImGuiMCP::EndDisabled();

        ImGuiMCP::SetNextItemWidth(150.0f);
        ImGuiMCP::SliderFloat(
            GetLoc("action.sequence.step_gap", "Max time between steps"),
            &sequence.stepGap, 0.0f, PluginLogic::kMaxSequenceStepGap, "%.2f s");
        if (sequence.stepGap > 0.0f && sequence.stepGap < PluginLogic::kMinSequenceStepGap) {
            sequence.stepGap = PluginLogic::kMinSequenceStepGap;
        }
        ImGuiMCP::TextDisabled("%s", GetLoc("action.sequence.gap_hint", "0 = tap window"));

        const auto validation = PluginLogic::ValidateSequence(sequence, gamepad);
        if (!validation.Ok()) {
            ImGuiMCP::TextColored({ 1.0f, 0.3f, 0.3f, 1.0f }, "%s", validation.message.c_str());
        }
        ImGuiMCP::PopID();
    }

    // Main 5/6 (Down/Up): contador 1..10 (FR-001, FR-006).
    inline void RenderTriggerCount(int& count, const char* id) {
        ImGuiMCP::SetNextItemWidth(140.0f);
        const std::string label = std::string(GetLoc("action.count", "Count")) + id;
        ImGuiMCP::InputInt(label.c_str(), &count);
        count = std::clamp(count, 1, 10);
    }

    inline void RenderMenu() {
        ImGuiMCP::Text("%s", GetLoc("action.title", "Input Manager - Actions"));
        ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        ImGuiMCP::Checkbox(GetLoc("action.adv_mode", "Advanced Mode (Disable Safe Guards)"), &advancedMode);
        if (!advancedMode) {
            EnforceSafeGuards();
            ImGuiMCP::SameLine();
            ImGuiMCP::TextColored({ 0.5f, 1.0f, 0.5f, 1.0f }, "%s", GetLoc("action.safe_on", " (Safe Guards Active: Preventing logic conflicts)"));
        }
        else {
            ImGuiMCP::SameLine();
            ImGuiMCP::TextColored({ 1.0f, 0.5f, 0.5f, 1.0f }, "%s", GetLoc("action.safe_off", " (WARNING: Safe Guards Disabled. Risk of breaking!)"));
        }

        ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        ImGuiMCP::TextColored({ 0.8f, 0.8f, 0.5f, 1.0f }, "%s", GetLoc("action.global_timings", "Global Timings Defaults"));
        ImGuiMCP::SliderFloat(GetLoc("action.global_tap", "Global Tap Window"), &globalTapWindow, 0.01f, 1.0f, "%.2f s");
        ImGuiMCP::SliderFloat(GetLoc("action.global_hold", "Global Hold Duration"), &globalHoldDuration, 0.01f, 2.0f, "%.2f s");
        ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        std::string errorMsg;
        bool hasConflict = HasConflicts(errorMsg);
        const bool hasUnsavedChanges = HasUnsavedActionChanges();

        if (hasConflict) {
            ImGuiMCP::TextColored({ 1.0f, 0.2f, 0.2f, 1.0f }, "%s", GetLoc("error.conflict_title", "[CONFIGURATION ERROR]"));
            ImGuiMCP::TextColored({ 1.0f, 0.8f, 0.2f, 1.0f }, "%s", errorMsg.c_str());
            ImGuiMCP::TextColored({ 0.7f, 0.7f, 0.7f, 1.0f }, "%s", GetLoc("error.resolve_action", "Resolve the duplicate by changing the key or State."));
            ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();
        }

        if (hasUnsavedChanges) {
            ImGuiMCP::TextColored(
                { 1.0f, 0.8f, 0.2f, 1.0f },
                "%s",
                GetLoc("action.unsaved_warning", "Unsaved changes. Save and apply to keep the current configuration."));
            ImGuiMCP::Spacing();
        }

        ImGuiMCP::BeginDisabled(hasConflict);
        if (hasUnsavedChanges) {
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, { 0.85f, 0.65f, 0.10f, 1.0f });
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonHovered, { 1.0f, 0.78f, 0.18f, 1.0f });
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonActive, { 0.75f, 0.52f, 0.05f, 1.0f });
        }
        else {
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, { 0.1f, 0.5f, 0.1f, 1.0f });
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonHovered, { 0.2f, 0.6f, 0.2f, 1.0f });
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_ButtonActive, { 0.1f, 0.4f, 0.1f, 1.0f });
        }

        if (ImGuiMCP::Button(GetLoc("action.save_btn", "Save and Apply Changes"))) {
            SaveSettingsToJson();
            SaveActionsToJson();
        }
        ImGuiMCP::PopStyleColor(3);
        ImGuiMCP::EndDisabled();

        ImGuiMCP::SameLine();
        if (ImGuiMCP::Button(GetLoc("action.add_btn", "Add New Input"))) {
            ActionEntry newAction;
            std::string baseName = GetLoc("action.default_name", "New Input");
            std::string finalName = baseName;
            int counter = 1;
            bool exists = true;
            while (exists) {
                exists = false;
                for (const auto& a : actionList) {
                    if (std::string(a.name) == finalName) { exists = true; break; }
                }
                if (exists) {
                    finalName = baseName + " " + std::to_string(counter);
                    counter++;
                }
            }
            strncpy_s(newAction.name, finalName.c_str(), sizeof(newAction.name) - 1);
            actionList.push_back(newAction);
        }
        ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        auto listeners = PluginLogic::KeyManager::GetSingleton()->GetListeners();
        std::vector<std::string> uniqueMods;
        for (const auto& l : listeners) {
            if (std::find(uniqueMods.begin(), uniqueMods.end(), l.modName) == uniqueMods.end()) uniqueMods.push_back(l.modName);
        }

        static char filterName[128] = "";
        static std::string selectedKeyFilter = "";
        static char keySearchBuf[128] = "";
        static std::string selectedModFilter = "";
        static char modSearchBuf[128] = "";

        ImGuiMCP::TextColored({ 0.5f, 0.8f, 1.0f, 1.0f }, "%s", GetLoc("common.filters", "Search Filters:"));
        ImGuiMCP::PushItemWidth(180.0f);
        ImGuiMCP::InputText(GetLoc("common.name", "Name"), filterName, sizeof(filterName));
        ImGuiMCP::SameLine();

        if (ImGuiMCP::BeginCombo(GetLoc("common.key", "Key"), selectedKeyFilter.empty() ? GetLoc("dash.all_keys", "All Keys") : selectedKeyFilter.c_str())) {
            ImGuiMCP::InputText((std::string(GetLoc("common.search", "Search")) + "##keySearch").c_str(), keySearchBuf, sizeof(keySearchBuf));
            std::string searchLower = ToLower(keySearchBuf);
            ImGuiMCP::Separator();

            if (ImGuiMCP::Selectable(GetLoc("dash.all_keys", "All Keys"), selectedKeyFilter.empty())) selectedKeyFilter = "";
            for (size_t k = 1; k < std::size(pcKeyNames); ++k) {
                if (searchLower.empty() || ToLower(pcKeyNames[k]).find(searchLower) != std::string::npos) {
                    if (ImGuiMCP::Selectable(pcKeyNames[k], selectedKeyFilter == pcKeyNames[k])) selectedKeyFilter = pcKeyNames[k];
                }
            }
            for (size_t k = 1; k < std::size(gamepadKeyNames); ++k) {
                if (searchLower.empty() || ToLower(gamepadKeyNames[k]).find(searchLower) != std::string::npos) {
                    if (ImGuiMCP::Selectable(gamepadKeyNames[k], selectedKeyFilter == gamepadKeyNames[k])) selectedKeyFilter = gamepadKeyNames[k];
                }
            }
            ImGuiMCP::EndCombo();
        }
        ImGuiMCP::SameLine();

        if (ImGuiMCP::BeginCombo(GetLoc("common.mod", "Mod"), selectedModFilter.empty() ? GetLoc("dash.all_mods", "All Mods") : selectedModFilter.c_str())) {
            ImGuiMCP::InputText((std::string(GetLoc("common.search", "Search")) + "##modSearch").c_str(), modSearchBuf, sizeof(modSearchBuf));
            std::string modSearchLower = ToLower(modSearchBuf);
            ImGuiMCP::Separator();

            if (ImGuiMCP::Selectable(GetLoc("dash.all_mods", "All Mods"), selectedModFilter.empty())) selectedModFilter = "";
            for (const auto& modName : uniqueMods) {
                if (modSearchLower.empty() || ToLower(modName).find(modSearchLower) != std::string::npos) {
                    if (ImGuiMCP::Selectable(modName.c_str(), selectedModFilter == modName)) selectedModFilter = modName;
                }
            }
            ImGuiMCP::EndCombo();
        }
        ImGuiMCP::PopItemWidth();
        ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        std::string lowerFilterName = ToLower(filterName);

        for (size_t i = 0; i < actionList.size(); ++i) {
            auto& action = actionList[i];
            if (!lowerFilterName.empty() && ToLower(action.name).find(lowerFilterName) == std::string::npos) continue;
            if (!HasKeyConfigured(action, selectedKeyFilter)) continue;

            std::vector<PluginLogic::ModListener> activeListeners;
            bool modMatch = selectedModFilter.empty();
            for (const auto& l : listeners) {
                if (l.actionID == static_cast<int>(i)) {
                    activeListeners.push_back(l);
                    if (!selectedModFilter.empty() && l.modName == selectedModFilter) modMatch = true;
                }
            }
            if (!selectedModFilter.empty() && !modMatch) continue;

            bool hasStateWarning = false;
            for (const auto& listener : activeListeners) {
                auto checkValidity = [&](int mAct, int modAct) {
                    bool mOk = listener.validMainActions.empty() || std::find(listener.validMainActions.begin(), listener.validMainActions.end(), mAct) != listener.validMainActions.end();
                    bool modOk = listener.validModActions.empty() || std::find(listener.validModActions.begin(), listener.validModActions.end(), modAct) != listener.validModActions.end();
                    return mOk && modOk;
                    };

                // Dispositivo em modo sequência: o combo fica inativo (F2).
                bool pcOk = action.pcSequence.enabled || (action.pcMainKey == 0) || checkValidity(action.pcMainAction, action.pcModAction);
                bool padOk = action.gamepadSequence.enabled || (action.gamepadMainKey == 0) || checkValidity(action.gamepadMainAction, action.gamepadModAction);

                if (!pcOk || !padOk) {
                    hasStateWarning = true;
                    break;
                }
            }

            const bool actionDirty = IsActionDirty(i);
            ImGuiMCP::PushID(static_cast<int>(action.editorUID));
            std::string actionSummary = GetActionSummary(action);
            std::string headerWarning = hasStateWarning ? " [!]" : "";
            std::string headerDirty = actionDirty ? " [*]" : "";
            std::string headerLabel = "[" + std::to_string(i) + "] " + std::string(action.name) + headerWarning + headerDirty + "   -   " + actionSummary + "###actionHeader_" + std::to_string(action.editorUID);

            if (hasStateWarning) {
                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Header, { 0.4f, 0.1f, 0.1f, 1.0f });
                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_HeaderHovered, { 0.55f, 0.15f, 0.15f, 1.0f });
                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_HeaderActive, { 0.65f, 0.18f, 0.18f, 1.0f });
            }
            else if (actionDirty) {
                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Header, { 0.55f, 0.42f, 0.05f, 1.0f });
                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_HeaderHovered, { 0.72f, 0.56f, 0.08f, 1.0f });
                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_HeaderActive, { 0.85f, 0.67f, 0.12f, 1.0f });
            }
            else {
                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Header, { 0.2f, 0.2f, 0.2f, 1.0f });
                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_HeaderHovered, { 0.28f, 0.28f, 0.28f, 1.0f });
                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_HeaderActive, { 0.34f, 0.34f, 0.34f, 1.0f });
            }

            if (ImGuiMCP::CollapsingHeader(headerLabel.c_str())) {
                ImGuiMCP::PopStyleColor(3);
                ImGuiMCP::Indent(); ImGuiMCP::Spacing();

                if (hasStateWarning) {
                    ImGuiMCP::TextColored({ 1.0f, 0.4f, 0.4f, 1.0f }, "%s", GetLoc("action.warning_state", "[WARNING] Selected state is NOT supported by a connected Mod!"));
                    ImGuiMCP::Spacing();
                }

                ImGuiMCP::InputText(GetLoc("common.name", "Name"), action.name, sizeof(action.name));
                ImGuiMCP::Spacing();

                int currentId = static_cast<int>(i);
                ImGuiMCP::PushItemWidth(200.0f);
                if (ImGuiMCP::InputInt(GetLoc("common.id", "ID"), &currentId, 1, 10, ImGuiMCP::ImGuiInputTextFlags_EnterReturnsTrue)) {
                    if (currentId >= 0 && currentId < static_cast<int>(actionList.size()) && currentId != i) std::swap(actionList[i], actionList[currentId]);
                }
                ImGuiMCP::PopItemWidth();
                ImGuiMCP::SameLine();

                ImGuiMCP::BeginDisabled(i == 0);
                if (ImGuiMCP::Button(GetLoc("common.move_up", "Move Up"))) std::swap(actionList[i], actionList[i - 1]);
                ImGuiMCP::EndDisabled();
                ImGuiMCP::SameLine();

                ImGuiMCP::BeginDisabled(i == actionList.size() - 1);
                if (ImGuiMCP::Button(GetLoc("common.move_down", "Move Down"))) std::swap(actionList[i], actionList[i + 1]);
                ImGuiMCP::EndDisabled();
                ImGuiMCP::SameLine();

                ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Button, { 0.6f, 0.2f, 0.2f, 1.0f });
                if (ImGuiMCP::Button(GetLoc("common.delete", "Delete"))) {
                    actionList.erase(actionList.begin() + i);
                    ImGuiMCP::PopStyleColor();
                    ImGuiMCP::Unindent(); ImGuiMCP::PopID();
                    break;
                }
                ImGuiMCP::PopStyleColor();
                ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

                if (ImGuiMCP::BeginTable(
                    "InputPlatformColumns",
                    2,
                    ImGuiMCP::ImGuiTableFlags_BordersInnerV | ImGuiMCP::ImGuiTableFlags_SizingStretchSame)) {
                    ImGuiMCP::TableSetupColumn("##PCPlatform", ImGuiMCP::ImGuiTableColumnFlags_WidthStretch);
                    ImGuiMCP::TableSetupColumn("##GamepadPlatform", ImGuiMCP::ImGuiTableColumnFlags_WidthStretch);
                    ImGuiMCP::TableNextRow();
                    ImGuiMCP::TableSetColumnIndex(0);

                // PC Block
                ImGuiMCP::TextColored({ 0.5f, 0.8f, 1.0f, 1.0f }, "%s", GetLoc("action.pc_header", "Keyboard and Mouse"));
                bool canGesturePC = (action.pcMainAction == 2 || action.pcMainAction == 4);
                if (!canGesturePC && action.pcModAction == 3) action.pcModAction = 0;
                // Down/Up: modificador só Ignore/Hold/Press (R3).
                if (IsTriggerState(action.pcMainAction) && action.pcModAction == 1) {
                    action.pcModAction = 0;
                    action.pcModifierKey = 0;
                }

                RenderSequenceToggle(action.pcSequence, "##pcUseSeq");
                if (action.pcSequence.enabled) {
                    RenderSequenceEditor(action.pcSequence, false);
                }
                else if (ImGuiMCP::BeginTable("PCTable", 2, ImGuiMCP::ImGuiTableFlags_BordersInnerH)) {
                    ImGuiMCP::TableSetupColumn(GetLoc("action.col_key", "Key / Trigger"), ImGuiMCP::ImGuiTableColumnFlags_WidthFixed, 200.0f);
                    ImGuiMCP::TableSetupColumn(GetLoc("action.col_state", "State"), ImGuiMCP::ImGuiTableColumnFlags_WidthStretch);

                    ImGuiMCP::TableNextRow(); ImGuiMCP::TableSetColumnIndex(0);
                    int pcMainIdx = GetIndexFromID(action.pcMainKey, pcKeyIDs, std::size(pcKeyIDs));
                    ImGuiMCP::SetNextItemWidth(180.0f);
                    if (SearchableCombo("##pcMKey", &pcMainIdx, pcKeyNames, std::size(pcKeyNames))) {
                        int selectedKey = pcKeyIDs[pcMainIdx];
                        if (selectedKey != 0 && selectedKey == action.pcModifierKey) action.pcModifierKey = 0;
                        action.pcMainKey = selectedKey;
                    }

                    ImGuiMCP::TableSetColumnIndex(1); ImGuiMCP::SetNextItemWidth(150.0f);
                    if (action.pcMainKey == 0) action.pcMainAction = 0;
                    ImGuiMCP::BeginDisabled(action.pcMainKey == 0);
                    if (ImGuiMCP::BeginCombo("##pcMAct", GetStateName(action.pcMainAction))) {
                        for (int s = 0; s < 7; ++s) {
                            if (s == 3) continue; // Pula o gesto no Main
                            if (ImGuiMCP::Selectable(GetStateName(s), action.pcMainAction == s)) action.pcMainAction = s;
                        }
                        ImGuiMCP::EndCombo();
                    }
                    if (action.pcMainAction == 1) {
                        ImGuiMCP::SetNextItemWidth(140.0f);
                        const std::string tapsLabel = std::string(GetLoc("action.taps", "Taps")) + "##pcMainTap";
                        ImGuiMCP::InputInt(tapsLabel.c_str(), &action.pcMainTapCount);
                        if (action.pcMainTapCount < 1) action.pcMainTapCount = 1;
                    }
                    else if (IsTriggerState(action.pcMainAction)) {
                        RenderTriggerCount(action.pcMainTapCount, "##pcMainCount");
                    }
                    ImGuiMCP::EndDisabled();

                    ImGuiMCP::TableNextRow(); ImGuiMCP::TableSetColumnIndex(0);
                    ImGuiMCP::TextDisabled("%s", GetLoc("action.mod_optional", "   + Modifier (Optional)"));

                    if (action.pcModAction == 3) {
                        std::string gesturePreview = (action.gestureIndex >= 0 && action.gestureIndex < movementList.size())
                            ? std::string(movementList[action.gestureIndex].name) : GetLoc("input.no_gesture", "[ No Gesture ]");
                        ImGuiMCP::SetNextItemWidth(180.0f);
                        if (ImGuiMCP::BeginCombo("##pcModKey", gesturePreview.c_str())) {
                            for (size_t gIdx = 0; gIdx < movementList.size(); ++gIdx) {
                                if (ImGuiMCP::Selectable(movementList[gIdx].name, action.gestureIndex == (int)gIdx)) action.gestureIndex = (int)gIdx;
                            }
                            ImGuiMCP::EndCombo();
                        }
                    }
                    else {
                        int pcModIdx = GetIndexFromID(action.pcModifierKey, pcKeyIDs, std::size(pcKeyIDs));
                        ImGuiMCP::SetNextItemWidth(180.0f);
                        if (SearchableCombo("##pcModKey", &pcModIdx, pcKeyNames, std::size(pcKeyNames))) {
                            int selectedKey = pcKeyIDs[pcModIdx];
                            if (selectedKey != 0 && selectedKey == action.pcMainKey) action.pcMainKey = 0;
                            action.pcModifierKey = selectedKey;
                            if (action.pcModifierKey == 0) action.pcModAction = 0;
                        }
                    }

                    ImGuiMCP::TableSetColumnIndex(1); ImGuiMCP::SetNextItemWidth(150.0f);
                    if (ImGuiMCP::BeginCombo("##pcModAct", GetStateName(action.pcModAction))) {
                        for (int s = 0; s < 5; ++s) {
                            if (!canGesturePC && s == 3) continue;
                            if (IsTriggerState(action.pcMainAction) && s == 1) continue;
                            if (ImGuiMCP::Selectable(GetStateName(s), action.pcModAction == s)) {
                                action.pcModAction = s;
                                if (s == 0) action.pcModifierKey = 0;
                                else if (s == 3 && action.gestureIndex < 0 && !movementList.empty()) action.gestureIndex = 0;
                                else if (action.pcModifierKey == 0) {
                                    for (size_t k = 1; k < std::size(pcKeyIDs); ++k) {
                                        if (pcKeyIDs[k] != action.pcMainKey) { action.pcModifierKey = pcKeyIDs[k]; break; }
                                    }
                                }
                            }
                        }
                        ImGuiMCP::EndCombo();
                    }
                    if (action.pcModAction == 1) {
                        ImGuiMCP::SetNextItemWidth(140.0f);
                        const std::string tapsLabel = std::string(GetLoc("action.taps", "Taps")) + "##pcModTap";
                        ImGuiMCP::InputInt(tapsLabel.c_str(), &action.pcModTapCount);
                        if (action.pcModTapCount < 1) action.pcModTapCount = 1;
                    }
                    if (IsTriggerState(action.pcMainAction)) {
                        ImGuiMCP::TextDisabled("%s", GetLoc("action.trigger_mod_invalid", "Down/Up accept only Press or Hold as modifier."));
                    }
                    ImGuiMCP::EndTable();
                }

                    if (!action.pcSequence.enabled && IsTapHoldPair(
                            action.pcMainAction,
                            action.pcModAction)) {
                        RenderTapHoldOrderSelector(
                            action.pcTapHoldOrder,
                            "##pcTapHoldOrder");
                    }
                    RenderInputBehaviorNotices(action, i, false);

                    ImGuiMCP::TableSetColumnIndex(1);

                // Pad Block
                ImGuiMCP::TextColored({ 0.5f, 1.0f, 0.5f, 1.0f }, "%s", GetLoc("action.pad_header", "Gamepad"));
                bool canGesturePad = (action.gamepadMainAction == 2 || action.gamepadMainAction == 4);
                if (!canGesturePad && action.gamepadModAction == 3) action.gamepadModAction = 0;
                // Down/Up: modificador só Ignore/Hold/Press (R3).
                if (IsTriggerState(action.gamepadMainAction) && action.gamepadModAction == 1) {
                    action.gamepadModAction = 0;
                    action.gamepadModifierKey = 0;
                }

                RenderSequenceToggle(action.gamepadSequence, "##padUseSeq");
                if (action.gamepadSequence.enabled) {
                    RenderSequenceEditor(action.gamepadSequence, true);
                }
                else if (ImGuiMCP::BeginTable("PadTable", 2, ImGuiMCP::ImGuiTableFlags_BordersInnerH)) {
                    ImGuiMCP::TableSetupColumn(GetLoc("action.col_key", "Key / Trigger"), ImGuiMCP::ImGuiTableColumnFlags_WidthFixed, 200.0f);
                    ImGuiMCP::TableSetupColumn(GetLoc("action.col_state", "State"), ImGuiMCP::ImGuiTableColumnFlags_WidthStretch);

                    ImGuiMCP::TableNextRow(); ImGuiMCP::TableSetColumnIndex(0);
                    int padMainIdx = GetIndexFromID(action.gamepadMainKey, gamepadKeyIDs, std::size(gamepadKeyIDs));
                    ImGuiMCP::SetNextItemWidth(180.0f);
                    if (SearchableCombo("##padMKey", &padMainIdx, gamepadKeyNames, std::size(gamepadKeyNames))) {
                        int selectedKey = gamepadKeyIDs[padMainIdx];
                        if (selectedKey != 0 && selectedKey == action.gamepadModifierKey) action.gamepadModifierKey = 0;
                        action.gamepadMainKey = selectedKey;
                    }

                    ImGuiMCP::TableSetColumnIndex(1); ImGuiMCP::SetNextItemWidth(150.0f);
                    if (action.gamepadMainKey == 0) action.gamepadMainAction = 0;
                    ImGuiMCP::BeginDisabled(action.gamepadMainKey == 0);
                    if (ImGuiMCP::BeginCombo("##padMAct", GetStateName(action.gamepadMainAction))) {
                        for (int s = 0; s < 7; ++s) {
                            if (s == 3) continue;
                            if (ImGuiMCP::Selectable(GetStateName(s), action.gamepadMainAction == s)) action.gamepadMainAction = s;
                        }
                        ImGuiMCP::EndCombo();
                    }
                    if (action.gamepadMainAction == 1) {
                        ImGuiMCP::SetNextItemWidth(140.0f);
                        const std::string tapsLabel = std::string(GetLoc("action.taps", "Taps")) + "##padMainTap";
                        ImGuiMCP::InputInt(tapsLabel.c_str(), &action.gamepadMainTapCount);
                        if (action.gamepadMainTapCount < 1) action.gamepadMainTapCount = 1;
                    }
                    else if (IsTriggerState(action.gamepadMainAction)) {
                        RenderTriggerCount(action.gamepadMainTapCount, "##padMainCount");
                    }
                    ImGuiMCP::EndDisabled();

                    ImGuiMCP::TableNextRow(); ImGuiMCP::TableSetColumnIndex(0);
                    ImGuiMCP::TextDisabled("%s", GetLoc("action.mod_optional", "   + Modifier (Optional)"));

                    if (action.gamepadModAction == 3) {
                        std::string gesturePreview = (action.gestureIndex >= 0 && action.gestureIndex < movementList.size())
                            ? std::string(movementList[action.gestureIndex].name) : GetLoc("input.no_gesture", "[ No Gesture ]");
                        ImGuiMCP::SetNextItemWidth(180.0f);
                        if (ImGuiMCP::BeginCombo("##padModKey", gesturePreview.c_str())) {
                            for (size_t gIdx = 0; gIdx < movementList.size(); ++gIdx) {
                                if (ImGuiMCP::Selectable(movementList[gIdx].name, action.gestureIndex == (int)gIdx)) action.gestureIndex = (int)gIdx;
                            }
                            ImGuiMCP::EndCombo();
                        }
                    }
                    else {
                        int padModIdx = GetIndexFromID(action.gamepadModifierKey, gamepadKeyIDs, std::size(gamepadKeyIDs));
                        ImGuiMCP::SetNextItemWidth(180.0f);
                        if (SearchableCombo("##padModKey", &padModIdx, gamepadKeyNames, std::size(gamepadKeyNames))) {
                            int selectedKey = gamepadKeyIDs[padModIdx];
                            if (selectedKey != 0 && selectedKey == action.gamepadMainKey) action.gamepadMainKey = 0;
                            action.gamepadModifierKey = selectedKey;
                            if (action.gamepadModifierKey == 0) action.gamepadModAction = 0;
                        }
                    }

                    ImGuiMCP::TableSetColumnIndex(1); ImGuiMCP::SetNextItemWidth(150.0f);
                    if (ImGuiMCP::BeginCombo("##padModAct", GetStateName(action.gamepadModAction))) {
                        for (int s = 0; s < 5; ++s) {
                            if (!canGesturePad && s == 3) continue;
                            if (IsTriggerState(action.gamepadMainAction) && s == 1) continue;
                            if (ImGuiMCP::Selectable(GetStateName(s), action.gamepadModAction == s)) {
                                action.gamepadModAction = s;
                                if (s == 0) action.gamepadModifierKey = 0;
                                else if (s == 3 && action.gestureIndex < 0 && !movementList.empty()) action.gestureIndex = 0;
                                else if (action.gamepadModifierKey == 0) {
                                    for (size_t k = 1; k < std::size(gamepadKeyIDs); ++k) {
                                        if (gamepadKeyIDs[k] != action.gamepadMainKey) { action.gamepadModifierKey = gamepadKeyIDs[k]; break; }
                                    }
                                }
                            }
                        }
                        ImGuiMCP::EndCombo();
                    }
                    if (action.gamepadModAction == 1) {
                        ImGuiMCP::SetNextItemWidth(140.0f);
                        const std::string tapsLabel = std::string(GetLoc("action.taps", "Taps")) + "##padModTap";
                        ImGuiMCP::InputInt(tapsLabel.c_str(), &action.gamepadModTapCount);
                        if (action.gamepadModTapCount < 1) action.gamepadModTapCount = 1;
                    }
                    if (action.gamepadModAction == 3) {
                        ImGuiMCP::TableNextRow(); ImGuiMCP::TableSetColumnIndex(0);
                        ImGuiMCP::TextColored({ 0.8f, 0.8f, 0.4f, 1.0f }, "%s", GetLoc("action.thumbstick", "   Thumbstick for Gesture:"));
                        ImGuiMCP::TableSetColumnIndex(1);
                        ImGuiMCP::RadioButton(GetLoc("action.left", "Left##padStick"), &action.gamepadGestureStick, 0);
                        ImGuiMCP::SameLine();
                        ImGuiMCP::RadioButton(GetLoc("action.right", "Right##padStick"), &action.gamepadGestureStick, 1);
                    }
                    if (IsTriggerState(action.gamepadMainAction)) {
                        ImGuiMCP::TextDisabled("%s", GetLoc("action.trigger_mod_invalid", "Down/Up accept only Press or Hold as modifier."));
                    }
                    ImGuiMCP::EndTable();
                }

                    if (!action.gamepadSequence.enabled && IsTapHoldPair(
                            action.gamepadMainAction,
                            action.gamepadModAction)) {
                        RenderTapHoldOrderSelector(
                            action.gamepadTapHoldOrder,
                            "##padTapHoldOrder");
                    }
                    RenderInputBehaviorNotices(action, i, true);

                    ImGuiMCP::EndTable();
                }
                ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

                ImGuiMCP::TextColored({ 0.8f, 0.8f, 0.5f, 1.0f }, "%s", GetLoc("action.response_timings", "Response Timings"));
                ImGuiMCP::Checkbox(GetLoc("action.use_custom", "Use Custom Timings for this Action"), &action.useCustomTimings);

                float tempHold = action.useCustomTimings ? action.holdDuration : globalHoldDuration;
                float tempTap = action.useCustomTimings ? action.tapWindow : globalTapWindow;

                ImGuiMCP::BeginDisabled(!action.useCustomTimings);
                ImGuiMCP::PushItemWidth(150.0f);
                ImGuiMCP::SliderFloat(GetLoc("action.tap_window", "Tap Window##act"), &tempTap, 0.01f, 1.0f, "%.2f");
                ImGuiMCP::PopItemWidth(); ImGuiMCP::SameLine();
                ImGuiMCP::PushItemWidth(300.0f);
                ImGuiMCP::InputFloat("##TapInput", &tempTap, 0.01f, 0.0f, "%.2f");
                tempTap = std::max(tempTap, 0.01f);
                ImGuiMCP::PopItemWidth();

                ImGuiMCP::PushItemWidth(150.0f);
                ImGuiMCP::SliderFloat(GetLoc("action.hold_time", "Hold Time##act"), &tempHold, 0.01f, 2.0f, "%.2f");
                ImGuiMCP::PopItemWidth(); ImGuiMCP::SameLine();
                ImGuiMCP::PushItemWidth(300.0f);
                ImGuiMCP::InputFloat("##HoldInput", &tempHold, 0.01f, 0.0f, "%.2f");
                tempHold = std::max(tempHold, 0.01f);
                ImGuiMCP::PopItemWidth();
                ImGuiMCP::EndDisabled();

                if (action.useCustomTimings) { action.holdDuration = tempHold; action.tapWindow = tempTap; }

                // Princípio V: avisar quando a janela de Down/Up foi limitada
                // pela janela global porque a ação também usa Tap (R2).
                if (!advancedMode && action.useCustomTimings &&
                    ActionUsesTap(action) && ActionUsesTrigger(action) &&
                    action.tapWindow >= globalTapWindow) {
                    ImGuiMCP::TextColored({ 1.0f, 0.8f, 0.2f, 1.0f }, "%s",
                        GetLoc("action.trigger_window_clamped", "Window limited to the global tap window because this action also uses Tap."));
                }
                ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();

                if (!activeListeners.empty()) {
                    ImGuiMCP::TextColored({ 0.9f, 0.6f, 1.0f, 1.0f }, "%s", GetLoc("common.connected_mods", "Mods Connected to this Action:"));
                    for (const auto& listener : activeListeners) {

                        std::string modLabel = GetLoc("common.mod", "Mod");
                        std::string purposeLabel = GetLoc("common.purpose", "Purpose");
                        std::string actionLabel = GetLoc("common.action", "Action");
                        std::string modActionLabel = GetLoc("common.mod_action", "Mod Action");
                        std::string anyLabel = GetLoc("common.any", "Any");

                        std::string line = modLabel + ": '" + listener.modName + "'  |  " + purposeLabel + ": '" + listener.purpose + "'";

                        auto formatExpected = [&](const std::vector<int>& validList) {
                            if (validList.empty()) return anyLabel;
                            std::string res = "";
                            for (size_t k = 0; k < validList.size(); ++k) {
                                if (validList[k] >= 0 && validList[k] <= 6) {
                                    res += GetStateName(validList[k]);
                                    if (k < validList.size() - 1) res += ", ";
                                }
                            }
                            return res;
                            };

                        if (!listener.validMainActions.empty() || !listener.validModActions.empty()) {
                            line += "  |  " + actionLabel + ": " + formatExpected(listener.validMainActions) +
                                "  |  " + modActionLabel + ": " + formatExpected(listener.validModActions);
                        }

                        ImGuiMCP::BulletText("%s", line.c_str());
                    }
                    ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();
                }

                ImGuiMCP::Unindent(); ImGuiMCP::Spacing();
            }
            else ImGuiMCP::PopStyleColor(3);
            ImGuiMCP::PopID();
        }
    }

    inline void GenerateDefaultActions() {
        if (defaultActionsGenerated) return;

        std::vector<std::string> defaultNames = {
            "Forward", "Back", "Left", "Right", "Left hand", "Right hand", "Power Attack", "Block",
            "Jump", "Sprint", "Sneak", "Shout", "Ready Weapon", "Interact", "Dodge", "Target Lock",
            "Menu", "Journal", "Wait", "Auto Move", "Toggle POV", "Quick Save", "Quick Load", "Quick Map",
            "Quick Magic", "Quick Inventory", "Quick Stats", "Tween Menu", "Favorites", "Console",
            "Use Potion", "Use Poison", "Bash", "Heavy Attack", "Light Attack", "Camera Lock",
            "Zoom In", "Zoom Out", "Next Target", "Previous Target", "Combo 1", "Combo 2", "Combo 3",
            "Special Move 1", "Special Move 2", "Special Move 3", "Special Move 4", "Ultimate", "Heal Companion",
            "Command Pet", "Whistle", "Quick Slot 1", "Quick Slot 2"
        };

        for (size_t i = 0; i < defaultNames.size(); ++i) {
            ActionEntry act;
            strncpy_s(act.name, defaultNames[i].c_str(), sizeof(act.name) - 1);
            actionList.push_back(act);
        }

        defaultActionsGenerated = true;

        SaveSettingsToJson();
        SaveActionsToJson();
    }

    inline void RenderDebugMenu() {
        ImGuiMCP::Text("%s", GetLoc("debug.title", "Input Manager - Debug / Advanced"));
        ImGuiMCP::Separator(); ImGuiMCP::Spacing();

        // -------------------------------------------------------------
        // NOVO: DROPDOWN PARA HOOK vs SINK
        // -------------------------------------------------------------
        ImGuiMCP::TextColored({ 0.8f, 0.8f, 0.5f, 1.0f }, "%s", GetLoc("debug.hook_title", "Input Processor Configuration"));
        const char* inputMethods[] = { GetLoc("debug.method_sink", "Event Sink"), GetLoc("debug.method_hook", "Input Hook") };
        int currentMethod = useHook ? 1 : 0;

        ImGuiMCP::PushItemWidth(350.0f);
        if (ImGuiMCP::BeginCombo(GetLoc("debug.input_method", "Capture Method"), inputMethods[currentMethod])) {
            for (int i = 0; i < 2; i++) {
                bool isSelected = (currentMethod == i);
                if (ImGuiMCP::Selectable(inputMethods[i], isSelected)) {
                    useHook = (i == 1);
                    SaveSettingsToJson();
                }
                if (isSelected) ImGuiMCP::SetItemDefaultFocus();
            }
            ImGuiMCP::EndCombo();
        }
        ImGuiMCP::PopItemWidth();
        ImGuiMCP::TextDisabled("%s", GetLoc("debug.hook_desc", "Change only if your buttons are not registering. The Hook is more invasive."));
        ImGuiMCP::Spacing(); ImGuiMCP::Separator(); ImGuiMCP::Spacing();


        if (ImGuiMCP::Checkbox(GetLoc("debug.show_log", "Show Log in Hud and on log"), &showDebugLogs)) {
            SaveSettingsToJson();
        }
        ImGuiMCP::Spacing();
        ImGuiMCP::TextDisabled("%s", GetLoc("debug.desc", "If enabled, triggered actions and motions will be displayed on the HUD and printed to the SKSE log."));
    }

    inline void Register() {
        if (!SKSEMenuFramework::IsInstalled()) return;
        MigrateLegacySettings();
        LoadLanguage();
        LoadCacheFromJson();
        LoadSettingsFromJson();
        LoadActionsFromJson();
        LoadGesturesFromJson();
        LoadMotionsFromJson();
        GenerateDefaultActions();
        SKSEMenuFramework::SetSection(GetLoc("menu.section", "Input Manager"));
        SKSEMenuFramework::AddSectionItem(GetLoc("menu.tab_inputs", "Inputs"), RenderMenu);
        SKSEMenuFramework::AddSectionItem(GetLoc("menu.tab_motions", "Motion Inputs"), RenderMotionMenu);
        SKSEMenuFramework::AddSectionItem(GetLoc("menu.tab_gestures", "Gestures"), RenderGesturesMenu);
        SKSEMenuFramework::AddSectionItem(GetLoc("menu.tab_dashboard", "Inputs in use"), RenderDashboardMenu);
        SKSEMenuFramework::AddSectionItem(GetLoc("menu.tab_debug", "Debug"), RenderDebugMenu);
    }
}
