// Lógica pura: não incluir RE/*, SKSE/* nem Settings.h.
#include "InputLogic/SequenceMatcher.h"

#include <algorithm>

namespace PluginLogic {

    namespace {
        constexpr float kMinConsumedRetention = 2.0f;
        constexpr float kConsumedRetentionMargin = 0.5f;
        constexpr auto kDeadlineMargin = std::chrono::milliseconds(1);
    }

    SequenceMatcher::Clock::duration SequenceMatcher::Seconds(float seconds) {
        return std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<float>(std::max(seconds, 0.0f)));
    }

    void SequenceMatcher::SetSequences(
        std::vector<SequenceDef> sequences,
        std::vector<uint32_t> relevantPcKeys,
        std::vector<uint32_t> relevantPadKeys) {

        _sequences = std::move(sequences);
        _relevantPcKeys = std::move(relevantPcKeys);
        _relevantPadKeys = std::move(relevantPadKeys);

        // Toda tecla de passo é relevante para o seu dispositivo.
        for (const auto& sequence : _sequences) {
            auto& keys = sequence.isGamepad ? _relevantPadKeys : _relevantPcKeys;
            for (const auto& step : sequence.steps) {
                if (std::find(keys.begin(), keys.end(), step.key) == keys.end()) {
                    keys.push_back(step.key);
                }
            }
        }

        _cursors.clear();
        _deferred.clear();
        _consumed.clear();
        _active.clear();
        _completedThisEvent.clear();
        _completedCursorIds.clear();
        _heldKeys.clear();
    }

    std::vector<SequenceOutcome> SequenceMatcher::OnKey(
        uint32_t key,
        KeyEdge edge,
        bool isGamepad,
        TimePoint now) {

        std::vector<SequenceOutcome> outcomes;
        BeginEvent();
        PurgeExpired(now);

        const auto heldEntry = std::make_pair(key, isGamepad);
        if (edge == KeyEdge::kDown) {
            if (std::find(_heldKeys.begin(), _heldKeys.end(), heldEntry) == _heldKeys.end()) {
                _heldKeys.push_back(heldEntry);
            }
        }
        else if (edge == KeyEdge::kUp) {
            std::erase(_heldKeys, heldEntry);
            NotifyKeyReleased(key, isGamepad);
        }

        // 1) Prazos vencidos até agora (inclusive Hold que já completou).
        std::vector<Completion> completions;
        Advance(now, completions);
        Arbitrate(completions, now, outcomes);

        // 2) A borda em si.
        completions.clear();
        ProcessEdge(key, edge, isGamepad, now, completions);
        Arbitrate(completions, now, outcomes);

        RemoveDeadCursors();
        ResolveDeferred(now, outcomes);

        if (edge == KeyEdge::kUp) {
            ReleaseActive(key, isGamepad, outcomes);
        }
        return outcomes;
    }

    std::vector<SequenceOutcome> SequenceMatcher::Tick(TimePoint now) {
        std::vector<SequenceOutcome> outcomes;
        BeginEvent();
        PurgeExpired(now);

        std::vector<Completion> completions;
        Advance(now, completions);
        Arbitrate(completions, now, outcomes);

        RemoveDeadCursors();
        ResolveDeferred(now, outcomes);
        return outcomes;
    }

    bool SequenceMatcher::TryPark(
        const std::string& bindingName,
        const InputOrigin& origin,
        bool needsRelease) {

        const ConsumedDown target{ origin.key, origin.downAt };
        std::vector<int> watched;
        for (const auto& cursor : _cursors) {
            if (cursor.dead || cursor.completed ||
                _sequences[static_cast<std::size_t>(cursor.sequenceIndex)].isGamepad != origin.isGamepad) {
                continue;
            }
            if (std::find(cursor.inputs.begin(), cursor.inputs.end(), target) != cursor.inputs.end()) {
                watched.push_back(cursor.id);
            }
        }
        if (watched.empty()) {
            return false;
        }

        DeferredFire deferred;
        deferred.bindingName = bindingName;
        deferred.isSequence = false;
        deferred.isGamepad = origin.isGamepad;
        deferred.releaseKey = origin.key;
        deferred.needsRelease = needsRelease;
        deferred.releasedWhileParked = !IsKeyHeld(origin.key, origin.isGamepad);
        deferred.watchedCursorIds = std::move(watched);
        _deferred.push_back(std::move(deferred));
        return true;
    }

    void SequenceMatcher::NotifyKeyReleased(uint32_t key, bool isGamepad) {
        for (auto& deferred : _deferred) {
            if (deferred.releaseKey == key && deferred.isGamepad == isGamepad) {
                deferred.releasedWhileParked = true;
            }
        }
    }

    bool SequenceMatcher::WasCompletedThisEvent(
        uint32_t key,
        int state,
        bool isGamepad) const {

        return std::ranges::any_of(_completedThisEvent, [&](const CompletedMark& mark) {
            return mark.key == key && mark.state == state && mark.isGamepad == isGamepad;
        });
    }

    bool SequenceMatcher::IsConsumed(
        uint32_t key,
        bool isGamepad,
        TimePoint downAt) const {

        return std::ranges::any_of(_consumed, [&](const ConsumedInput& input) {
            return input.key == key && input.isGamepad == isGamepad && input.downAt == downAt;
        });
    }

    bool SequenceMatcher::HasActiveCursorFrom(const InputOrigin& origin) const {
        const ConsumedDown target{ origin.key, origin.downAt };
        return std::ranges::any_of(_cursors, [&](const SequenceCursor& cursor) {
            return !cursor.dead && !cursor.completed &&
                _sequences[static_cast<std::size_t>(cursor.sequenceIndex)].isGamepad == origin.isGamepad &&
                std::find(cursor.inputs.begin(), cursor.inputs.end(), target) != cursor.inputs.end();
        });
    }

    std::optional<SequenceMatcher::TimePoint> SequenceMatcher::NextDeadline() const {
        std::optional<TimePoint> next;
        auto consider = [&](TimePoint deadline) {
            if (!next || deadline < *next) {
                next = deadline;
            }
        };

        for (const auto& cursor : _cursors) {
            if (cursor.dead || cursor.completed) {
                continue;
            }
            const auto& sequence = _sequences[static_cast<std::size_t>(cursor.sequenceIndex)];
            const auto& step = sequence.steps[static_cast<std::size_t>(cursor.stepIndex)];
            if (!cursor.inStep) {
                consider(cursor.lastStepCompletedAt + Seconds(sequence.stepGap));
                continue;
            }
            if (step.state == kStepStateTap) {
                if (cursor.keyDown) {
                    consider(cursor.currentDownAt + Seconds(sequence.holdDuration));
                }
                else if (cursor.tapsInStep > 0) {
                    consider(cursor.firstTapUpAt + Seconds(sequence.tapWindow));
                }
            }
            else if (step.state == kStepStateHold && cursor.keyDown) {
                consider(cursor.stepStartedAt + Seconds(sequence.holdDuration));
            }
        }
        for (const auto& input : _consumed) {
            consider(input.expiresAt);
        }

        if (next) {
            *next += kDeadlineMargin;
        }
        return next;
    }

    std::vector<SequenceOutcome> SequenceMatcher::Reset() {
        std::vector<SequenceOutcome> outcomes;
        for (const auto& active : _active) {
            outcomes.push_back({ SequenceOutcome::Kind::kRelease, active.bindingName });
        }
        _cursors.clear();
        _deferred.clear();
        _consumed.clear();
        _active.clear();
        _completedThisEvent.clear();
        _completedCursorIds.clear();
        _heldKeys.clear();
        return outcomes;
    }

    void SequenceMatcher::BeginEvent() {
        _completedThisEvent.clear();
        _completedCursorIds.clear();
    }

    void SequenceMatcher::Abort(SequenceCursor& cursor, const char* reason) {
        if (cursor.dead) {
            return;
        }
        cursor.dead = true;
        if (!_diagnosticsEnabled) {
            return;
        }
        const auto& sequence = _sequences[static_cast<std::size_t>(cursor.sequenceIndex)];
        _diagnostics.push_back(
            "'" + sequence.bindingName + "' aborted at step " +
            std::to_string(cursor.stepIndex + 1) + ": " + reason);
    }

    std::vector<std::string> SequenceMatcher::TakeDiagnostics() {
        std::vector<std::string> messages;
        messages.swap(_diagnostics);
        return messages;
    }

    void SequenceMatcher::Advance(TimePoint now, std::vector<Completion>& completions) {
        for (auto& cursor : _cursors) {
            if (cursor.dead || cursor.completed) {
                continue;
            }
            const auto& sequence = _sequences[static_cast<std::size_t>(cursor.sequenceIndex)];
            const auto& step = sequence.steps[static_cast<std::size_t>(cursor.stepIndex)];

            if (!cursor.inStep) {
                // Prazo entre passos: da conclusão do passo anterior até o down.
                if (now - cursor.lastStepCompletedAt >= Seconds(sequence.stepGap)) {
                    Abort(cursor, "step gap expired");
                }
                continue;
            }

            switch (step.state) {
            case kStepStateTap:
                if (cursor.keyDown) {
                    // Segurado por holdDuration ou mais: não é Tap.
                    if (now - cursor.currentDownAt >= Seconds(sequence.holdDuration)) {
                        Abort(cursor, "tap held too long (counts as hold)");
                    }
                }
                else if (cursor.tapsInStep > 0 &&
                         now - cursor.firstTapUpAt > Seconds(sequence.tapWindow)) {
                    Abort(cursor, "tap window expired");
                }
                break;
            case kStepStateHold:
                if (cursor.keyDown &&
                    now - cursor.stepStartedAt >= Seconds(sequence.holdDuration)) {
                    CompleteStep(cursor, now, completions);
                }
                break;
            default:
                break;
            }
        }
    }

    void SequenceMatcher::ProcessEdge(
        uint32_t key,
        KeyEdge edge,
        bool isGamepad,
        TimePoint now,
        std::vector<Completion>& completions) {

        if (edge == KeyEdge::kHeld) {
            return;
        }

        if (edge == KeyEdge::kUp) {
            for (auto& cursor : _cursors) {
                if (cursor.dead || cursor.completed || !cursor.inStep || !cursor.keyDown) {
                    continue;
                }
                const auto& sequence = _sequences[static_cast<std::size_t>(cursor.sequenceIndex)];
                if (sequence.isGamepad != isGamepad) {
                    continue;
                }
                const auto& step = sequence.steps[static_cast<std::size_t>(cursor.stepIndex)];
                if (step.key != key) {
                    continue;
                }

                if (step.state == kStepStateTap) {
                    if (now - cursor.currentDownAt >= Seconds(sequence.holdDuration)) {
                        Abort(cursor, "tap held too long (counts as hold)");
                        continue;
                    }
                    cursor.keyDown = false;
                    ++cursor.tapsInStep;
                    if (cursor.tapsInStep == 1) {
                        cursor.firstTapUpAt = now;
                    }
                    if (now - cursor.firstTapUpAt > Seconds(sequence.tapWindow)) {
                        Abort(cursor, "tap window expired");
                        continue;
                    }
                    if (cursor.tapsInStep >= std::max(step.count, 1)) {
                        CompleteStep(cursor, now, completions);
                    }
                }
                else if (step.state == kStepStateHold) {
                    // Soltou antes de holdDuration (senão Advance já teria
                    // completado o passo): aborta.
                    Abort(cursor, "hold released too early");
                }
            }
            return;
        }

        // edge == kDown
        const bool relevant = IsRelevant(key, isGamepad);
        const ConsumedDown input{ key, now };

        for (auto& cursor : _cursors) {
            if (cursor.dead || cursor.completed) {
                continue;
            }
            const auto& sequence = _sequences[static_cast<std::size_t>(cursor.sequenceIndex)];
            if (sequence.isGamepad != isGamepad) {
                continue;  // isolamento por dispositivo
            }
            const auto& step = sequence.steps[static_cast<std::size_t>(cursor.stepIndex)];

            if (!cursor.inStep) {
                if (step.key == key) {
                    cursor.inStep = true;
                    cursor.keyDown = true;
                    cursor.stepStartedAt = now;
                    cursor.currentDownAt = now;
                    cursor.tapsInStep = 0;
                    cursor.inputs.push_back(input);
                    if (step.state == kStepStatePress) {
                        CompleteStep(cursor, now, completions);
                    }
                }
                else if (relevant) {
                    Abort(cursor, "other relevant key pressed");  // FR-015
                }
                continue;
            }

            if (step.state == kStepStateTap && !cursor.keyDown && step.key == key) {
                cursor.keyDown = true;  // próximo toque do mesmo passo
                cursor.currentDownAt = now;
                cursor.inputs.push_back(input);
            }
            else if (relevant) {
                Abort(cursor, "other relevant key pressed");  // FR-015
            }
        }

        // Novos cursores: down igual à tecla do passo 0.
        for (std::size_t index = 0; index < _sequences.size(); ++index) {
            const auto& sequence = _sequences[index];
            if (sequence.isGamepad != isGamepad || sequence.steps.empty() ||
                sequence.steps.front().key != key) {
                continue;
            }
            SequenceCursor cursor;
            cursor.id = _nextCursorId++;
            cursor.sequenceIndex = static_cast<int>(index);
            cursor.stepIndex = 0;
            cursor.inStep = true;
            cursor.keyDown = true;
            cursor.stepStartedAt = now;
            cursor.currentDownAt = now;
            cursor.inputs.push_back(input);
            _cursors.push_back(std::move(cursor));
            if (sequence.steps.front().state == kStepStatePress) {
                CompleteStep(_cursors.back(), now, completions);
            }
        }
    }

    void SequenceMatcher::CompleteStep(
        SequenceCursor& cursor,
        TimePoint now,
        std::vector<Completion>& completions) {

        const auto& sequence = _sequences[static_cast<std::size_t>(cursor.sequenceIndex)];
        cursor.lastStepCompletedAt = now;
        cursor.inStep = false;
        cursor.keyDown = false;
        cursor.tapsInStep = 0;
        ++cursor.stepIndex;

        if (cursor.stepIndex >= static_cast<int>(sequence.steps.size())) {
            cursor.completed = true;
            completions.push_back({ cursor.id, cursor.sequenceIndex, cursor.inputs });
        }
    }

    void SequenceMatcher::Arbitrate(
        std::vector<Completion>& completions,
        TimePoint now,
        std::vector<SequenceOutcome>& outcomes) {

        if (completions.empty()) {
            return;
        }

        for (const auto& completion : completions) {
            const auto& sequence = _sequences[static_cast<std::size_t>(completion.sequenceIndex)];
            const auto& last = sequence.steps.back();
            _completedCursorIds.push_back(completion.cursorId);
            _completedThisEvent.push_back({ last.key, last.state, sequence.isGamepad });
        }

        for (const auto& completion : completions) {
            const auto& sequence = _sequences[static_cast<std::size_t>(completion.sequenceIndex)];

            // Duas conclusões no mesmo evento: vence a mais longa que contém
            // as entradas da outra ([Tap E, Hold E] x [Tap E, Tap E, Hold E]).
            const bool dominated = std::ranges::any_of(completions, [&](const Completion& other) {
                if (other.cursorId == completion.cursorId) {
                    return false;
                }
                const auto& otherSequence = _sequences[static_cast<std::size_t>(other.sequenceIndex)];
                return otherSequence.isGamepad == sequence.isGamepad &&
                    otherSequence.steps.size() > sequence.steps.size() &&
                    Contains(other.inputs, completion.inputs);
            });
            if (dominated) {
                continue;
            }

            // Uma sequência mais longa que ainda pode completar com as mesmas
            // entradas tem prioridade: a conclusão é estacionada (R9).
            std::vector<int> watched;
            for (const auto& cursor : _cursors) {
                if (cursor.dead || cursor.completed ||
                    cursor.sequenceIndex == completion.sequenceIndex) {
                    continue;
                }
                const auto& other = _sequences[static_cast<std::size_t>(cursor.sequenceIndex)];
                if (other.isGamepad == sequence.isGamepad &&
                    other.steps.size() > sequence.steps.size() &&
                    Contains(cursor.inputs, completion.inputs)) {
                    watched.push_back(cursor.id);
                }
            }

            if (!watched.empty()) {
                const auto& last = sequence.steps.back();
                DeferredFire deferred;
                deferred.bindingName = sequence.bindingName;
                deferred.isSequence = true;
                deferred.sequenceIndex = completion.sequenceIndex;
                deferred.isGamepad = sequence.isGamepad;
                deferred.releaseKey = last.key;
                deferred.needsRelease = last.state != kStepStateTap;
                deferred.releasedWhileParked = !IsKeyHeld(last.key, sequence.isGamepad);
                deferred.inputs = completion.inputs;
                deferred.watchedCursorIds = watched;
                _deferred.push_back(std::move(deferred));
            }
            else {
                FireSequence(completion.sequenceIndex, completion.inputs, false, now, outcomes);
            }

            // Cursores cujas entradas já foram todas usadas por esta conclusão
            // não podem mais produzir nada novo.
            for (auto& cursor : _cursors) {
                if (cursor.dead || cursor.completed ||
                    std::find(watched.begin(), watched.end(), cursor.id) != watched.end()) {
                    continue;
                }
                const auto& other = _sequences[static_cast<std::size_t>(cursor.sequenceIndex)];
                if (other.isGamepad == sequence.isGamepad &&
                    Contains(completion.inputs, cursor.inputs)) {
                    Abort(cursor, "superseded by a completed sequence");
                }
            }
        }
    }

    void SequenceMatcher::FireSequence(
        int sequenceIndex,
        const std::vector<ConsumedDown>& inputs,
        bool keyAlreadyReleased,
        TimePoint now,
        std::vector<SequenceOutcome>& outcomes) {

        const auto& sequence = _sequences[static_cast<std::size_t>(sequenceIndex)];
        outcomes.push_back({ SequenceOutcome::Kind::kFire, sequence.bindingName });

        const auto expiresAt = now + Seconds(ConsumedRetention());
        for (const auto& input : inputs) {
            _consumed.push_back({ input.key, sequence.isGamepad, input.downAt, expiresAt });
        }

        const auto& last = sequence.steps.back();
        if (last.state == kStepStateTap) {
            return;
        }
        if (keyAlreadyReleased || !IsKeyHeld(last.key, sequence.isGamepad)) {
            outcomes.push_back({ SequenceOutcome::Kind::kRelease, sequence.bindingName });
            return;
        }
        _active.push_back({ sequence.bindingName, last.key, sequence.isGamepad });
    }

    void SequenceMatcher::ResolveDeferred(TimePoint now, std::vector<SequenceOutcome>& outcomes) {
        std::vector<DeferredFire> pending = std::move(_deferred);
        _deferred.clear();

        for (auto& deferred : pending) {
            const bool watchedCompleted = std::ranges::any_of(deferred.watchedCursorIds, [&](int id) {
                return std::find(_completedCursorIds.begin(), _completedCursorIds.end(), id) !=
                    _completedCursorIds.end();
            });
            if (watchedCompleted) {
                if (!deferred.isSequence) {
                    outcomes.push_back({ SequenceOutcome::Kind::kDeferredDrop, deferred.bindingName });
                }
                continue;
            }

            const bool anyAlive = std::ranges::any_of(deferred.watchedCursorIds, [&](int id) {
                return std::ranges::any_of(_cursors, [&](const SequenceCursor& cursor) {
                    return cursor.id == id && !cursor.dead && !cursor.completed;
                });
            });
            if (anyAlive) {
                _deferred.push_back(std::move(deferred));
                continue;
            }

            const bool released = deferred.releasedWhileParked ||
                !IsKeyHeld(deferred.releaseKey, deferred.isGamepad);
            if (deferred.isSequence) {
                FireSequence(deferred.sequenceIndex, deferred.inputs, released, now, outcomes);
            }
            else {
                SequenceOutcome outcome;
                outcome.kind = SequenceOutcome::Kind::kDeferredFire;
                outcome.bindingName = deferred.bindingName;
                outcome.needsRelease = deferred.needsRelease;
                outcome.releaseImmediately = deferred.needsRelease && released;
                outcomes.push_back(std::move(outcome));
            }
        }
    }

    void SequenceMatcher::ReleaseActive(
        uint32_t key,
        bool isGamepad,
        std::vector<SequenceOutcome>& outcomes) {

        for (auto it = _active.begin(); it != _active.end();) {
            if (it->key == key && it->isGamepad == isGamepad) {
                outcomes.push_back({ SequenceOutcome::Kind::kRelease, it->bindingName });
                it = _active.erase(it);
            }
            else {
                ++it;
            }
        }
    }

    void SequenceMatcher::PurgeExpired(TimePoint now) {
        std::erase_if(_consumed, [&](const ConsumedInput& input) {
            return input.expiresAt <= now;
        });
    }

    void SequenceMatcher::RemoveDeadCursors() {
        std::erase_if(_cursors, [](const SequenceCursor& cursor) {
            return cursor.dead || cursor.completed;
        });
    }

    bool SequenceMatcher::IsRelevant(uint32_t key, bool isGamepad) const {
        const auto& keys = isGamepad ? _relevantPadKeys : _relevantPcKeys;
        return std::find(keys.begin(), keys.end(), key) != keys.end();
    }

    bool SequenceMatcher::IsKeyHeld(uint32_t key, bool isGamepad) const {
        return std::find(_heldKeys.begin(), _heldKeys.end(), std::make_pair(key, isGamepad)) !=
            _heldKeys.end();
    }

    bool SequenceMatcher::Contains(
        const std::vector<ConsumedDown>& haystack,
        const std::vector<ConsumedDown>& needles) {

        if (needles.empty()) {
            return false;
        }
        return std::ranges::all_of(needles, [&](const ConsumedDown& needle) {
            return std::find(haystack.begin(), haystack.end(), needle) != haystack.end();
        });
    }

    float SequenceMatcher::ConsumedRetention() const {
        float retention = kMinConsumedRetention;
        for (const auto& sequence : _sequences) {
            retention = std::max(
                retention,
                sequence.tapWindow + sequence.stepGap + kConsumedRetentionMargin);
        }
        return retention;
    }
}
