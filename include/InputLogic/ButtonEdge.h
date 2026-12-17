#pragma once
// Lógica pura: não incluir PCH.h, RE/*, SKSE/* nem Settings.h.

namespace PluginLogic {

    // Borda de um evento de botão, do ponto de vista do estado de tecla do
    // Input Manager.
    enum class ButtonEdge {
        kNone,  // valor <= 0 com a tecla já solta: sem efeito
        kDown,  // valor > 0, tempo segurado == 0 (igual a ButtonEvent::IsDown)
        kHeld,  // valor > 0, tempo segurado > 0 (igual a ButtonEvent::IsHeld)
        kUp     // valor <= 0 com a tecla pressionada
    };

    // A soltura depende só do valor e do estado anterior da tecla, não do
    // tempo segurado informado. Numa pressão de um único frame o jogo informa
    // a soltura com tempo segurado 0, e ButtonEvent::IsUp() (que exige
    // tempo > 0) a descartaria, deixando a tecla presa.
    [[nodiscard]] constexpr ButtonEdge ClassifyButtonEdge(
        float value,
        float heldSeconds,
        bool wasDown) noexcept {

        if (value > 0.0f) {
            if (heldSeconds == 0.0f) {
                return ButtonEdge::kDown;
            }
            // Tempo negativo não ocorre; como IsDown/IsHeld, não é borda.
            return heldSeconds > 0.0f ? ButtonEdge::kHeld : ButtonEdge::kNone;
        }
        return wasDown ? ButtonEdge::kUp : ButtonEdge::kNone;
    }
}
