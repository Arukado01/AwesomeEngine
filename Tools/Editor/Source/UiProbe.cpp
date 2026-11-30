#include "Editor/UiProbe.h"

#include <utility>

namespace AeEditor {
  void UiProbe::Mark(std::string_view id, ImVec2 min, ImVec2 max) {
    if (enabled_) {
      drawing_[std::string(id)] = UiRect{min, max};
    }
  }

  void UiProbe::MarkLastItem(std::string_view id) {
    // Solo lo que se ve: una fila desplazada fuera de su lista tiene rectángulo, pero pulsar en él cae en otro control.
    if (enabled_ && ImGui::IsItemVisible()) {
      Mark(id, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    }
  }

  void UiProbe::EndFrame() {
    if (enabled_) {
      visible_ = std::move(drawing_);
      drawing_.clear(); // tras el movimiento queda en un estado válido pero sin especificar
    }
  }

  std::optional<UiRect> UiProbe::Find(std::string_view id) const {
    const auto found = visible_.find(std::string(id));
    if (found == visible_.end()) {
      return std::nullopt;
    }
    return found->second;
  }
} // namespace AeEditor
