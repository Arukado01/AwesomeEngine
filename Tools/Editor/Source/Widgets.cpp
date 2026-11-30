#include "Editor/Widgets.h"

#include <misc/cpp/imgui_stdlib.h>

namespace AeEditor::Widgets {
  namespace {
    void Colored(const ImVec4 &color, const std::string &text) {
      ImGui::PushStyleColor(ImGuiCol_Text, color);
      ImGui::TextWrapped("%s", text.c_str());
      ImGui::PopStyleColor();
    }
  } // namespace

  bool InputString(const char *label, std::string &value, ImGuiInputTextFlags flags, const char *hint) {
    return hint != nullptr ? ImGui::InputTextWithHint(label, hint, &value, flags) : ImGui::InputText(label, &value, flags);
  }

  bool InputStringMultiline(const char *label, std::string &value, ImVec2 size, ImGuiInputTextFlags flags) {
    if (size.x <= 0.f && size.y <= 0.f) {
      size = ImVec2(-1.f, ImGui::GetTextLineHeight() * 4.f + ImGui::GetStyle().FramePadding.y * 2.f);
    }
    return ImGui::InputTextMultiline(label, &value, size, flags);
  }

  void Warning(const std::string &text) { Colored(ImVec4(0.98f, 0.78f, 0.35f, 1.f), text); }

  void Error(const std::string &text) { Colored(ImVec4(1.f, 0.45f, 0.42f, 1.f), text); }

  void Hint(const std::string &text) { Colored(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled), text); }
} // namespace AeEditor::Widgets
