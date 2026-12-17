#pragma once
// Lógica pura: não incluir PCH.h, RE/*, SKSE/* nem Settings.h.
#include <algorithm>
#include <chrono>

namespace PluginLogic {

    // Conta bordas (Down ou Up) de uma tecla dentro de uma janela de tempo.
    // A janela é medida do primeiro evento do grupo até o evento atual.
    // Um evento fora da janela reinicia o grupo e conta como 1.
    // Ao chegar na contagem exigida, dispara e zera.
    struct EdgeCounter {
        using TimePoint = std::chrono::steady_clock::time_point;

        int count = 0;
        TimePoint firstAt{};

        bool Register(TimePoint now, int required, float windowSeconds) {
            const int normalizedRequired = std::max(required, 1);
            const auto window = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                std::chrono::duration<float>(windowSeconds));

            if (count == 0 || (now - firstAt) > window) {
                count = 1;
                firstAt = now;
            }
            else {
                ++count;
            }

            if (count >= normalizedRequired) {
                count = 0;
                return true;
            }
            return false;
        }

        void Reset() {
            count = 0;
            firstAt = {};
        }
    };
}
