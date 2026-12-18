#include "Editor/EditorApp.h"
#include "Editor/Levels/LevelEditor.h"
#include "Editor/Panels/LevelPanels.h"
#include "Editor/Strings.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>

namespace AeEditor {
  namespace {
    constexpr const char *LAYER_POPUP = "###ae-layer-dialog";

    // Un nombre libre para una capa nueva: capa3, capa4...
    std::string FreeLayerName(const SceneDocument &document) {
      for (std::size_t n = document.layers.size() + 1;; ++n) {
        char name[32];
        std::snprintf(name, sizeof(name), Strings::LAYERS_NEW_NAME, static_cast<int>(n));
        if (!document.FindLayer(name)) {
          return name;
        }
      }
    }
  } // namespace

  const PanelInfo &LayersPanel::Info() const {
    // A la izquierda, detrás de la jerarquía: se mira menos que el árbol de objetos.
    static const PanelInfo info{LAYERS_PANEL, Strings::PANEL_LAYERS, DockSlot::Left, WorkspaceBit(Workspace::Levels), ImVec2(240.f, 200.f), true};
    return info;
  }

  void LayersPanel::Draw(PanelContext &context) {
    Levels::LevelEditor &editor = *editor_;
    editor.Update();
    if (!editor.Session().IsOpen()) {
      Widgets::Hint(Strings::LEVELS_NO_LEVEL);
      return;
    }
    Levels::LevelEdit &edit = editor.Session().Edit();
    const SceneDocument &document = edit.Document();
    const std::vector<std::string> order = edit.LayersInDrawOrder(); // de la de atrás a la de delante
    const std::string active = editor.ActiveLayer();
    const auto at = std::ranges::find(order, active);
    std::map<std::string, int> objects;
    for (const SceneDocument::Object &object : document.objects) {
      ++objects[object.layer];
    }
    const bool chosen = at != order.end();
    const int used = chosen ? objects[active] : 0;

    // Las órdenes se aplican después de dibujar el panel: el documento no cambia mientras se recorre.
    const auto later = [&editor](std::function<Levels::Outcome(Levels::LevelEdit &)> change) {
      editor.App().Defer([&editor, change] { editor.Report(change(editor.Session().Edit())); });
    };
    ImGui::BeginDisabled(editor.Playing());
    const auto button = [&](const char *label, const char *probe, bool enabled) {
      WrapFor(label);
      ImGui::BeginDisabled(!enabled);
      const bool pressed = ImGui::Button(label);
      ImGui::EndDisabled();
      context.probe.MarkLastItem(probe);
      ImGui::SameLine();
      return pressed;
    };
    if (button(Strings::LAYERS_NEW, "layers.new", true)) {
      dialog_ = Dialog::New;
      name_ = FreeLayerName(document);
      openDialog_ = true;
    }
    if (button(Strings::LAYERS_RENAME, "layers.rename", chosen)) {
      dialog_ = Dialog::Rename;
      renaming_ = active;
      name_ = active;
      openDialog_ = true;
    }
    if (button(Strings::LAYERS_DELETE, "layers.delete", chosen && used == 0 && document.layers.size() > 1)) {
      later([active](Levels::LevelEdit &target) { return target.RemoveLayer(active); });
    }
    if (chosen && (used > 0 || document.layers.size() == 1) && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip("%s", used > 0 ? Strings::LAYERS_HAS_OBJECTS : Strings::LAYERS_LAST);
    }
    if (button(Strings::LAYERS_FORWARD, "layers.forward", chosen && at + 1 != order.end())) {
      later([active](Levels::LevelEdit &target) { return target.MoveLayer(active, 1); });
    }
    if (button(Strings::LAYERS_BACKWARD, "layers.backward", chosen && at != order.begin())) {
      later([active](Levels::LevelEdit &target) { return target.MoveLayer(active, -1); });
    }
    ImGui::NewLine();

    if (ImGui::BeginTable("##layers", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
      ImGui::TableSetupColumn(Strings::PANEL_LAYERS, ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn(Strings::LAYERS_VISIBLE, ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn(Strings::LAYERS_LOCKED, ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn("##objects", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableHeadersRow();
      // Arriba la de delante, como en un programa de dibujo.
      for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const SceneDocument::Layer *layer = document.FindLayer(*it);
        if (!layer) {
          continue;
        }
        const std::string id = layer->id;
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::Selectable((id + "###layer." + id).c_str(), id == active, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) {
          editor.SetActiveLayer(id);
        }
        context.probe.MarkLastItem("layers.row." + id);
        ImGui::TableNextColumn();
        bool visible = layer->visible;
        if (ImGui::Checkbox(("##visible." + id).c_str(), &visible)) {
          later([id, visible](Levels::LevelEdit &target) { return target.SetLayerVisible(id, visible); });
        }
        context.probe.MarkLastItem("layers.visible." + id);
        ImGui::TableNextColumn();
        bool locked = layer->locked;
        if (ImGui::Checkbox(("##locked." + id).c_str(), &locked)) {
          later([id, locked](Levels::LevelEdit &target) { return target.SetLayerLocked(id, locked); });
        }
        context.probe.MarkLastItem("layers.lock." + id);
        if (ImGui::IsItemHovered()) {
          ImGui::SetTooltip("%s", Strings::LAYERS_LOCKED_HINT);
        }
        ImGui::TableNextColumn();
        ImGui::TextDisabled(Strings::LAYERS_OBJECTS, objects[id]);
      }
      ImGui::EndTable();
    }
    ImGui::EndDisabled();
    Widgets::Hint(Strings::LAYERS_ACTIVE);
    DrawDialog(context);
  }

  void LayersPanel::DrawDialog(PanelContext &context) {
    Levels::LevelEditor &editor = *editor_;
    if (openDialog_) {
      ImGui::OpenPopup(LAYER_POPUP);
      openDialog_ = false;
    }
    const std::string title = dialog_ == Dialog::Rename ? FormatText(Strings::LAYERS_RENAME_TITLE, renaming_) : std::string(Strings::LAYERS_NEW_TITLE);
    if (!ImGui::BeginPopupModal((title + LAYER_POPUP).c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      return;
    }
    if (ImGui::IsWindowAppearing()) {
      ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.f);
    const bool enter = ImGui::InputText("##layer-name", &name_, ImGuiInputTextFlags_EnterReturnsTrue);
    context.probe.MarkLastItem("layers.dialog.name");
    const bool valid = SceneDocument::IsKey(name_);
    ImGui::BeginDisabled(!valid);
    const bool accept = ImGui::Button(Strings::LAYERS_ACCEPT) || (enter && valid);
    ImGui::EndDisabled();
    context.probe.MarkLastItem("layers.dialog.accept");
    bool close = false;
    if (accept && editor.Session().IsOpen()) {
      Levels::LevelEdit &edit = editor.Session().Edit();
      const Levels::Outcome outcome = dialog_ == Dialog::Rename ? edit.RenameLayer(renaming_, name_) : edit.AddLayer(name_);
      editor.Report(outcome);
      if (outcome) {
        editor.SetActiveLayer(name_); // la nueva o la renombrada queda marcada
      }
      close = true;
    }
    ImGui::SameLine();
    if (ImGui::Button(Strings::LAYERS_CANCEL) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
      close = true;
    }
    context.probe.MarkLastItem("layers.dialog.cancel");
    if (close) {
      dialog_ = Dialog::None;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
} // namespace AeEditor
