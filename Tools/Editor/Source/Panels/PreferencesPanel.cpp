#include "Editor/Panels/PreferencesPanel.h"

#include "Editor/Strings.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>

namespace AeEditor {
  PreferencesPanel::PreferencesPanel(PreferencesModel &model, const std::filesystem::path &home)
      : model_(model), home_(home.empty() ? std::string() : AeProject::Text::PathToUtf8(home)) {}

  const PanelInfo &PreferencesPanel::Info() const {
    // Sin espacio, se abre por menú a la derecha.
    static const PanelInfo info{"preferences", Strings::PANEL_PREFERENCES, DockSlot::Right, NO_WORKSPACE, ImVec2(300.f, 160.f)};
    return info;
  }

  void PreferencesPanel::Draw(PanelContext &context) {
    if (!dragging_) {
      editing_ = model_.Value().textScale;
    }
    // Una cosa por línea para caber en un panel estrecho.
    const ImVec4 quiet = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
    ImGui::TextUnformatted(Strings::PREFERENCES_TEXT_SCALE);
    ImGui::SetNextItemWidth(std::min(260.f * context.scale, ImGui::GetContentRegionAvail().x));
    ImGui::SliderFloat("##text-scale", &editing_, MIN_TEXT_SCALE, MAX_TEXT_SCALE, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    context.probe.MarkLastItem("preferences.text-scale");
    dragging_ = ImGui::IsItemActive();
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      model_.SetTextScale(editing_); // al soltar, porque la escala rehace las fuentes
    }
    ImGui::PushStyleColor(ImGuiCol_Text, quiet);
    ImGui::TextWrapped("%s", Strings::PREFERENCES_TEXT_SCALE_HELP);
    ImGui::PopStyleColor();
    if (ImGui::Button(Strings::PREFERENCES_DEFAULTS)) {
      model_.RestoreDefaults();
    }
    context.probe.MarkLastItem("preferences.defaults");

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    // El editor de código se aplica al terminar de escribir.
    if (!ImGui::IsWindowFocused() || !editingCode_) {
      codeEditor_ = model_.Value().codeEditor;
    }
    ImGui::TextUnformatted(Strings::PREFERENCES_CODE_EDITOR);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    Widgets::InputString("##code-editor", codeEditor_);
    context.probe.MarkLastItem("preferences.code-editor");
    editingCode_ = ImGui::IsItemActive();
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      model_.SetCodeEditor(codeEditor_);
    }
    ImGui::PushStyleColor(ImGuiCol_Text, quiet);
    ImGui::TextWrapped("%s", Strings::PREFERENCES_CODE_EDITOR_HELP);
    ImGui::PopStyleColor();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    // Sin foco de juego la escena avanza salvo que se pause.
    bool pause = model_.Value().pauseWithoutGameFocus;
    if (ImGui::Checkbox(Strings::PREFERENCES_PAUSE_GAME, &pause)) {
      model_.SetPauseWithoutGameFocus(pause);
    }
    context.probe.MarkLastItem("preferences.pause-game");
    ImGui::PushStyleColor(ImGuiCol_Text, quiet);
    ImGui::TextWrapped("%s", Strings::PREFERENCES_PAUSE_GAME_HELP);
    ImGui::PopStyleColor();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if (home_.empty()) {
      ImGui::TextWrapped("%s", Strings::PREFERENCES_NO_HOME);
    } else {
      ImGui::TextUnformatted(Strings::PREFERENCES_HOME);
      ImGui::PushStyleColor(ImGuiCol_Text, quiet);
      ImGui::TextWrapped("%s", home_.c_str());
      ImGui::PopStyleColor();
    }
  }
} // namespace AeEditor
