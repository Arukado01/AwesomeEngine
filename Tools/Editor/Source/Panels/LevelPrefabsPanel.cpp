#include "Editor/EditorApp.h"
#include "Editor/Levels/LevelEditor.h"
#include "Editor/Panels/LevelPanels.h"
#include "Editor/Strings.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>

namespace AeEditor {
  namespace {
    constexpr const char *PREFAB_POPUP = "###ae-prefab-dialog";

    // Un nombre de prefab a partir del de un objeto: solo letras, dígitos, '_' y '-' de ASCII, y empezando por una letra.
    std::string SuggestName(const std::string &object) {
      std::string name;
      for (const char c : object) {
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (letter || (c >= '0' && c <= '9') || c == '_' || c == '-') {
          name += c;
        } else if (c == ' ' && !name.empty() && name.back() != '_') {
          name += '_';
        }
      }
      if (name.empty() || !((name.front() >= 'a' && name.front() <= 'z') || (name.front() >= 'A' && name.front() <= 'Z'))) {
        name = "Prefab" + name;
      }
      return name.substr(0, SceneDocument::MAX_KEY);
    }
  } // namespace

  const PanelInfo &PrefabsPanel::Info() const {
    // Abajo, con Niveles y Contenido: desde ahí se arrastran a la vista.
    static const PanelInfo info{PREFABS_PANEL, Strings::PANEL_PREFABS, DockSlot::Bottom, WorkspaceBit(Workspace::Levels), ImVec2(240.f, 180.f), true};
    return info;
  }

  void PrefabsPanel::Draw(PanelContext &context) {
    Levels::LevelEditor &editor = *editor_;
    editor.Update();
    const bool open = editor.Session().IsOpen();
    if (const int requested = editor.TakePrefabRequest(); requested != 0 && open) {
      // La jerarquía pidió guardar ese objeto: el diálogo se abre aquí.
      if (const SceneDocument::Object *object = editor.Session().Edit().Document().Find(requested)) {
        object_ = requested;
        name_ = SuggestName(object->name);
        dialog_ = Dialog::Save;
        openDialog_ = true;
      }
    }
    const int primary = open ? editor.Session().Edit().Primary() : 0;
    const std::vector<std::string> &prefabs = editor.Prefabs();
    const bool chosen = !selected_.empty() && std::ranges::find(prefabs, selected_) != prefabs.end();

    ImGui::BeginDisabled(editor.Playing());
    WrapFor(Strings::PREFABS_SAVE);
    ImGui::BeginDisabled(primary == 0);
    if (ImGui::Button(Strings::PREFABS_SAVE)) {
      object_ = primary;
      name_ = SuggestName(editor.Session().Edit().Document().Find(primary)->name);
      dialog_ = Dialog::Save;
      openDialog_ = true;
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("prefabs.save");
    ImGui::SameLine();
    WrapFor(Strings::PREFABS_PLACE);
    ImGui::BeginDisabled(!chosen || !open);
    if (ImGui::Button(Strings::PREFABS_PLACE)) {
      // En el centro de la vista de edición, como un objeto nuevo de la jerarquía.
      const std::string name = selected_;
      editor.App().Defer([&editor, name] { (void)editor.PlacePrefab(name, {editor.camera.center.x, editor.camera.center.y}); });
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("prefabs.place");
    ImGui::SameLine();
    WrapFor(Strings::PREFABS_DELETE);
    ImGui::BeginDisabled(!chosen);
    if (ImGui::Button(Strings::PREFABS_DELETE)) {
      dialog_ = Dialog::Delete;
      openDialog_ = true;
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("prefabs.delete");
    ImGui::EndDisabled();

    if (prefabs.empty()) {
      Widgets::Hint(Strings::PREFABS_EMPTY);
    } else {
      Widgets::Hint(Strings::PREFABS_HINT);
      for (const std::string &name : prefabs) {
        if (ImGui::Selectable((name + "###prefab." + name).c_str(), selected_ == name)) {
          selected_ = name;
        }
        context.probe.MarkLastItem("prefabs.list." + name);
        if (open && !editor.Playing() && ImGui::BeginDragDropSource()) {
          ImGui::SetDragDropPayload(PREFAB_PAYLOAD, name.data(), name.size());
          ImGui::TextUnformatted(name.c_str());
          ImGui::EndDragDropSource();
        }
      }
    }
    if (!editor.Status().empty()) {
      (editor.StatusIsError() ? Widgets::Error : Widgets::Hint)(editor.Status());
    }
    DrawDialog(context);
  }

  void PrefabsPanel::DrawDialog(PanelContext &context) {
    Levels::LevelEditor &editor = *editor_;
    if (openDialog_) {
      ImGui::OpenPopup(PREFAB_POPUP);
      openDialog_ = false;
    }
    const char *title = dialog_ == Dialog::Delete ? Strings::PREFABS_DELETE : dialog_ == Dialog::Overwrite ? Strings::PREFABS_OVERWRITE : Strings::PREFABS_DIALOG_TITLE;
    if (!ImGui::BeginPopupModal((std::string(title) + PREFAB_POPUP).c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      return;
    }
    bool close = false;
    if (dialog_ == Dialog::Delete) {
      ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.f);
      ImGui::TextWrapped("%s", FormatText(Strings::PREFABS_DELETE_TEXT, selected_).c_str());
      ImGui::PopTextWrapPos();
      if (ImGui::Button(Strings::PREFABS_DELETE)) {
        if (editor.DeletePrefab(selected_)) {
          selected_.clear();
        }
        close = true;
      }
      context.probe.MarkLastItem("prefabs.dialog.accept");
    } else if (dialog_ == Dialog::Overwrite) {
      ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.f);
      ImGui::TextWrapped("%s", FormatText(Strings::PREFABS_EXISTS_TEXT, name_).c_str());
      ImGui::PopTextWrapPos();
      if (ImGui::Button(Strings::PREFABS_OVERWRITE)) {
        if (editor.SavePrefab(object_, name_, true)) {
          selected_ = name_;
        }
        close = true;
      }
      context.probe.MarkLastItem("prefabs.dialog.overwrite");
    } else {
      if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
      }
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.f);
      const bool enter = ImGui::InputText("##prefab-name", &name_, ImGuiInputTextFlags_EnterReturnsTrue);
      context.probe.MarkLastItem("prefabs.dialog.name");
      const bool valid = SceneDocument::IsLevelName(name_);
      if (!valid) {
        Widgets::Hint(Strings::LEVELS_NAME_HINT);
      }
      ImGui::BeginDisabled(!valid);
      const bool accept = ImGui::Button(Strings::PREFABS_ACCEPT) || (enter && valid);
      ImGui::EndDisabled();
      context.probe.MarkLastItem("prefabs.dialog.accept");
      if (accept) {
        if (editor.SavePrefab(object_, name_)) {
          selected_ = name_;
          close = true;
        } else if (editor.LastPrefabSave() == Levels::FileStatus::Exists) {
          dialog_ = Dialog::Overwrite; // el mismo diálogo pregunta ahora si se sustituye
        } else {
          close = true; // el motivo queda en la línea de estado y en la Consola
        }
      }
    }
    ImGui::SameLine();
    if (ImGui::Button(Strings::PREFABS_CANCEL) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
      close = true;
    }
    context.probe.MarkLastItem("prefabs.dialog.cancel");
    if (close) {
      dialog_ = Dialog::None;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
} // namespace AeEditor
