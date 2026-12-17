#pragma once
// Lógica pura: não incluir PCH.h, RE/*, SKSE/* nem Settings.h.
// O tempo é sempre injetado; nada aqui chama steady_clock::now().
// Roda só na thread do jogo (R6): não há mutex.
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "InputLogic/SequenceTypes.h"

namespace PluginLogic {

    enum class KeyEdge { kDown, kUp, kHeld };

    struct SequenceDef {
        std::string bindingName;
        bool isGamepad = false;
        std::vector<SequenceStep> steps;  // já normalizados
        float stepGap = 0.35f;            // já resolvido (> 0)
        float tapWindow = 0.35f;
        float holdDuration = 0.3f;
    };

    struct SequenceOutcome {
        enum class Kind {
            kFire,          // sequência completou: callback da sequência
            kRelease,       // liberação da sequência (último passo Hold/Press)
            kDeferredFire,  // binding simples estacionado deve disparar agora
            kDeferredDrop   // binding simples estacionado foi descartado
        };

        Kind kind = Kind::kFire;
        std::string bindingName;
        bool releaseImmediately = false;  // kDeferredFire: tecla já foi solta
        bool needsRelease = false;        // kDeferredFire: binding Hold/Press
    };

    struct InputOrigin {
        uint32_t key = 0;
        bool isGamepad = false;
        std::chrono::steady_clock::time_point downAt{};

        bool operator==(const InputOrigin&) const = default;
    };

    class SequenceMatcher {
    public:
        using Clock = std::chrono::steady_clock;
        using TimePoint = Clock::time_point;

        // Substitui as sequências registradas. Descarta todo o estado de
        // runtime sem emitir nada (chamado depois do reset do Sync).
        void SetSequences(
            std::vector<SequenceDef> sequences,
            std::vector<uint32_t> relevantPcKeys,
            std::vector<uint32_t> relevantPadKeys);

        std::vector<SequenceOutcome> OnKey(
            uint32_t key,
            KeyEdge edge,
            bool isGamepad,
            TimePoint now);

        std::vector<SequenceOutcome> Tick(TimePoint now);

        // Estaciona o disparo de um binding simples enquanto existir um cursor
        // vivo que consumiu a entrada `origin`. Devolve false se não há cursor.
        bool TryPark(
            const std::string& bindingName,
            const InputOrigin& origin,
            bool needsRelease);

        // Marca disparos estacionados desta tecla como "solta enquanto
        // estacionado". OnKey(kUp) já faz isso; chamar de novo é inofensivo.
        void NotifyKeyReleased(uint32_t key, bool isGamepad);

        // Verdadeiro se, na última chamada de OnKey/Tick, alguma sequência
        // completou no passo (key, state) deste dispositivo.
        [[nodiscard]] bool WasCompletedThisEvent(
            uint32_t key,
            int state,
            bool isGamepad) const;

        // Verdadeiro se a entrada (down em `downAt`) foi usada por uma
        // sequência que já disparou (registro curto; R9).
        [[nodiscard]] bool IsConsumed(
            uint32_t key,
            bool isGamepad,
            TimePoint downAt) const;

        [[nodiscard]] bool HasActiveCursorFrom(const InputOrigin& origin) const;

        [[nodiscard]] std::optional<TimePoint> NextDeadline() const;

        // Descarta cursores, disparos estacionados e o registro de entradas
        // consumidas SEM emitir kFire/kDeferredFire, e devolve um kRelease para
        // cada sequência ativa (já disparada, último passo Hold/Press).
        std::vector<SequenceOutcome> Reset();

        [[nodiscard]] bool Empty() const { return _sequences.empty(); }
        [[nodiscard]] std::size_t ActiveCursorCount() const { return _cursors.size(); }

        // Diagnóstico opcional (T054): com a coleta ligada, cada aborto de
        // cursor registra "'<ação>' aborted at step N: <motivo>".
        void SetDiagnosticsEnabled(bool enabled) { _diagnosticsEnabled = enabled; }
        std::vector<std::string> TakeDiagnostics();

    private:
        struct ConsumedDown {
            uint32_t key = 0;
            TimePoint downAt{};

            bool operator==(const ConsumedDown&) const = default;
        };

        struct SequenceCursor {
            int id = 0;
            int sequenceIndex = 0;
            int stepIndex = 0;
            bool inStep = false;            // o passo atual já começou (down recebido)
            bool keyDown = false;           // a tecla do passo está pressionada
            TimePoint stepStartedAt{};      // down que iniciou o passo atual
            TimePoint currentDownAt{};      // down do toque atual (Tap)
            int tapsInStep = 0;             // toques concluídos no passo (Tap)
            TimePoint firstTapUpAt{};       // soltura do primeiro toque do passo
            TimePoint lastStepCompletedAt{};
            std::vector<ConsumedDown> inputs;  // downs consumidos por este cursor
            bool completed = false;
            bool dead = false;
        };

        struct DeferredFire {
            std::string bindingName;
            bool isSequence = false;        // conclusão de sequência estacionada
            int sequenceIndex = -1;
            bool isGamepad = false;
            uint32_t releaseKey = 0;
            bool needsRelease = false;
            bool releasedWhileParked = false;
            std::vector<ConsumedDown> inputs;  // para o registro de consumo
            std::vector<int> watchedCursorIds;
        };

        struct ConsumedInput {
            uint32_t key = 0;
            bool isGamepad = false;
            TimePoint downAt{};
            TimePoint expiresAt{};
        };

        struct ActiveSequence {
            std::string bindingName;
            uint32_t key = 0;
            bool isGamepad = false;
        };

        struct Completion {
            int cursorId = 0;
            int sequenceIndex = 0;
            std::vector<ConsumedDown> inputs;
        };

        struct CompletedMark {
            uint32_t key = 0;
            int state = 0;
            bool isGamepad = false;
        };

        static Clock::duration Seconds(float seconds);

        void BeginEvent();
        void Abort(SequenceCursor& cursor, const char* reason);
        void Advance(TimePoint now, std::vector<Completion>& completions);
        void ProcessEdge(
            uint32_t key,
            KeyEdge edge,
            bool isGamepad,
            TimePoint now,
            std::vector<Completion>& completions);
        void CompleteStep(
            SequenceCursor& cursor,
            TimePoint now,
            std::vector<Completion>& completions);
        void Arbitrate(
            std::vector<Completion>& completions,
            TimePoint now,
            std::vector<SequenceOutcome>& outcomes);
        void FireSequence(
            int sequenceIndex,
            const std::vector<ConsumedDown>& inputs,
            bool keyAlreadyReleased,
            TimePoint now,
            std::vector<SequenceOutcome>& outcomes);
        void ResolveDeferred(TimePoint now, std::vector<SequenceOutcome>& outcomes);
        void ReleaseActive(
            uint32_t key,
            bool isGamepad,
            std::vector<SequenceOutcome>& outcomes);
        void PurgeExpired(TimePoint now);
        void RemoveDeadCursors();

        [[nodiscard]] bool IsRelevant(uint32_t key, bool isGamepad) const;
        [[nodiscard]] bool IsKeyHeld(uint32_t key, bool isGamepad) const;
        [[nodiscard]] static bool Contains(
            const std::vector<ConsumedDown>& haystack,
            const std::vector<ConsumedDown>& needles);
        [[nodiscard]] float ConsumedRetention() const;

        std::vector<SequenceDef> _sequences;
        std::vector<uint32_t> _relevantPcKeys;
        std::vector<uint32_t> _relevantPadKeys;

        std::vector<SequenceCursor> _cursors;
        std::vector<DeferredFire> _deferred;
        std::vector<ConsumedInput> _consumed;
        std::vector<ActiveSequence> _active;
        std::vector<CompletedMark> _completedThisEvent;
        std::vector<int> _completedCursorIds;    // completados na chamada atual
        std::vector<std::pair<uint32_t, bool>> _heldKeys;  // teclas pressionadas
        int _nextCursorId = 1;
        bool _diagnosticsEnabled = false;
        std::vector<std::string> _diagnostics;
    };
}
