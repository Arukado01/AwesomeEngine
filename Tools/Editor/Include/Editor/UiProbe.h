#pragma once

#include <imgui.h>

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace AeEditor {
  // Rectángulo de un control, en las coordenadas de Dear ImGui.
  struct UiRect {
    ImVec2 min;
    ImVec2 max;

    ImVec2 Center() const { return ImVec2((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f); }
  };

  // Dónde quedó cada control marcado en el último frame. Las pruebas de integración lo usan para pulsar sin adivinar píxeles.
  class UiProbe {
  private:
    bool enabled_ = false; // apagado no guarda nada: el editor normal no paga por las pruebas
    std::unordered_map<std::string, UiRect> drawing_; // lo marcado en el frame en curso
    std::unordered_map<std::string, UiRect> visible_; // lo marcado en el último frame completo

  public:
    void Enable(bool enabled) { enabled_ = enabled; }
    bool Enabled() const { return enabled_; }

    void Mark(std::string_view id, ImVec2 min, ImVec2 max);
    void MarkLastItem(std::string_view id); // el último control que dibujó Dear ImGui
    void EndFrame(); // lo marcado pasa a ser consultable y se empieza de cero

    std::optional<UiRect> Find(std::string_view id) const; // vacío si no se dibujó en el último frame
  };
} // namespace AeEditor
