#include "Editor/Panels/LevelPanels.h"

#include "Editor/EditorApp.h"
#include "Editor/Levels/LevelEditor.h"
#include "Editor/Strings.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>

namespace AeEditor {
  namespace {
    constexpr const char *ASK_POPUP = "###ae-level-ask";
    constexpr const char *DIALOG_POPUP = "###ae-level-dialog";
    constexpr const char *OBJECT_PAYLOAD = "AE_LEVEL_OBJECT"; // arrastrar un objeto de la jerarquía

    std::string Printf(const char *pattern, const std::string &a, const std::string &b = {}) {
      const int size = std::snprintf(nullptr, 0, pattern, a.c_str(), b.c_str());
      std::string text(static_cast<std::size_t>(std::max(size, 0)) + 1, '\0');
      std::snprintf(text.data(), text.size(), pattern, a.c_str(), b.c_str());
      text.resize(static_cast<std::size_t>(std::max(size, 0)));
      return text;
    }

    void Status(Levels::LevelEditor &editor) {
      if (editor.Status().empty()) {
        return;
      }
      ImGui::Separator();
      if (editor.StatusIsError()) {
        Widgets::Error(editor.Status());
      } else {
        Widgets::Hint(editor.Status());
      }
    }

    // La capa de un objeto nuevo: la del elegido o, si no hay, la que se dibuja encima de todas.
    std::string LayerForNew(const SceneDocument &document, int primary) {
      if (const SceneDocument::Object *object = document.Find(primary)) {
        return object->layer;
      }
      const auto top = std::ranges::max_element(document.layers, {}, &SceneDocument::Layer::order);
      return top == document.layers.end() ? std::string() : top->id;
    }
  } // namespace

  std::shared_ptr<Levels::LevelEditor> AddLevelPanels(EditorApp &app) {
    auto editor = std::make_shared<Levels::LevelEditor>(app);
    app.AddPanel(std::make_unique<LevelsPanel>(editor));
    app.AddPanel(std::make_unique<HierarchyPanel>(editor));
    app.AddPanel(std::make_unique<InspectorPanel>(editor));
    app.AddPanel(std::make_unique<LevelViewPanel>(editor));
    return editor;
  }

  void WrapFor(const char *label) {
    const float width = ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.f;
    if (ImGui::GetContentRegionAvail().x < width) {
      ImGui::NewLine();
    }
  }

  void LevelShortcuts(Levels::LevelEditor &editor) {
    if (ImGui::GetIO().WantTextInput || !editor.Session().IsOpen() || editor.Playing()) {
      return; // escribiendo en un campo, Ctrl+Z es del campo
    }
    Levels::LevelEdit &edit = editor.Session().Edit();
    const std::string &project = editor.Session().Project();
    // Con la ruta por defecto, el atajo solo llega al panel que tiene el foco: nunca al juego ni a otro panel.
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z)) {
      if (edit.Previewing()) {
        edit.CancelPreview();
      } else {
        (void)edit.Undo();
      }
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)) {
      (void)edit.Redo();
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S)) {
      (void)editor.Save();
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_C)) {
      (void)edit.Copy(edit.Selection(), project);
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_V)) {
      editor.Report(edit.Paste(project, std::nullopt));
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D)) {
      editor.Report(edit.Duplicate(edit.Selection()));
    }
    if (ImGui::Shortcut(ImGuiKey_Delete)) {
      editor.Report(edit.Delete(edit.Selection()));
    }
  }

  const PanelInfo &LevelsPanel::Info() const {
    // Abajo, junto a la Consola: la lista de niveles y la jerarquía se ven a la vez.
    static const PanelInfo info{LEVELS_PANEL, Strings::PANEL_LEVELS, DockSlot::Bottom, WorkspaceBit(Workspace::Levels), ImVec2(240.f, 220.f), true};
    return info;
  }

  void LevelsPanel::Draw(PanelContext &context) {
    Levels::LevelEditor &editor = *editor_;
    editor.Update();
    if (editor.Projects().empty()) {
      Widgets::Hint(Strings::LEVELS_NO_PROJECTS);
      DrawQuestion(context);
      return;
    }
    const auto &projects = editor.Projects();
    const auto current = std::ranges::find(projects, editor.Project(), &Levels::LevelProject::id);
    const std::string title = current == projects.end() ? editor.Project() : current->title + "  (" + current->id + ")";
    if (projects.size() > 1) {
      ImGui::SetNextItemWidth(-1.f);
      if (ImGui::BeginCombo("##level-game", title.c_str())) {
        for (const Levels::LevelProject &project : projects) {
          if (ImGui::Selectable((project.title + "  (" + project.id + ")").c_str(), project.id == editor.Project())) {
            editor.RequestProject(project.id);
          }
          context.probe.MarkLastItem("level.game." + project.id);
        }
        ImGui::EndCombo();
      }
      context.probe.MarkLastItem("level.game");
    } else {
      ImGui::TextDisabled("%s: %s", Strings::LEVELS_GAME, title.c_str());
    }

    const std::vector<std::string> &levels = editor.Levels();
    const bool chosen = std::ranges::find(levels, selected_) != levels.end();
    const Levels::LevelSession &session = editor.Session();
    const bool chosenOpen = chosen && session.IsOpen() && session.Project() == editor.Project() && session.Level() == selected_;

    // Arriba lo del nivel abierto, que es lo que más se usa: el panel vive abajo y suele ser bajo.
    if (session.IsOpen()) {
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(Printf(Strings::LEVELS_CURRENT, session.Project() + "/" + session.Level()).c_str());
      ImGui::SameLine();
      if (session.Dirty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.35f, 1.f), "%s", Strings::LEVELS_UNSAVED);
      } else {
        ImGui::TextDisabled("%s", Strings::LEVELS_ALL_SAVED);
      }
      ImGui::SameLine();
      if (ImGui::Button(Strings::LEVELS_SAVE)) {
        (void)editor.Save();
      }
      context.probe.MarkLastItem("level.save");
      ImGui::SameLine();
      if (ImGui::Button(Strings::LEVELS_RELOAD)) {
        editor.Reload();
      }
      context.probe.MarkLastItem("level.reload");
      const SceneDocument::Problems &problems = editor.Problems();
      if (!problems.empty()) {
        ImGui::SameLine();
        char header[64];
        std::snprintf(header, sizeof(header), Strings::LEVELS_PROBLEMS, static_cast<int>(problems.size()));
        if (ImGui::Button((std::string(header) + "###level-problems").c_str())) {
          ImGui::OpenPopup("##level-problems");
        }
        context.probe.MarkLastItem("level.problems");
        if (ImGui::BeginPopup("##level-problems")) {
          ImGui::PushTextWrapPos(ImGui::GetFontSize() * 40.f);
          for (const SceneDocument::Problem &problem : problems) {
            ImGui::TextColored(problem.warning ? ImVec4(0.95f, 0.78f, 0.35f, 1.f) : ImVec4(0.96f, 0.45f, 0.42f, 1.f), "%s",
                               SceneDocument::Describe(problem).c_str());
          }
          ImGui::PopTextWrapPos();
          ImGui::EndPopup();
        }
      }
      if (editor.ChangedOutside()) {
        ImGui::AlignTextToFramePadding();
        Widgets::Warning(Strings::LEVELS_CHANGED_OUTSIDE);
        ImGui::SameLine();
        if (ImGui::Button(Strings::LEVELS_OVERWRITE)) {
          (void)editor.Save(true);
        }
        context.probe.MarkLastItem("level.overwrite");
      }
    }

    const auto action = [&](const char *label, const char *probe, bool enabled, Dialog dialog, std::string name) {
      WrapFor(label);
      ImGui::BeginDisabled(!enabled);
      if (ImGui::Button(label)) {
        dialog_ = dialog;
        name_ = std::move(name);
        openDialog_ = true;
      }
      ImGui::EndDisabled();
      context.probe.MarkLastItem(probe);
      ImGui::SameLine();
    };
    // Un nombre que no esté ya en la lista: «Nivel2», «Nivel3»...
    std::string fresh = "Nivel1";
    for (int n = 1; std::ranges::find(levels, fresh) != levels.end(); fresh = "Nivel" + std::to_string(++n)) {
    }
    action(Strings::LEVELS_NEW, "level.new", true, Dialog::New, fresh);
    action(Strings::LEVELS_DUPLICATE, "level.duplicate", chosen, Dialog::Duplicate, selected_ + "Copia");
    action(Strings::LEVELS_RENAME, "level.rename", chosen && !(chosenOpen && session.Dirty()), Dialog::Rename, selected_);
    action(Strings::LEVELS_DELETE, "level.delete", chosen, Dialog::Delete, selected_);
    WrapFor(Strings::LEVELS_OPEN);
    ImGui::BeginDisabled(!chosen || chosenOpen);
    if (ImGui::Button(Strings::LEVELS_OPEN)) {
      editor.RequestOpen(selected_);
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("level.open");
    Status(editor);

    // La lista ocupa lo que queda, con un mínimo de tres filas.
    const float row = ImGui::GetTextLineHeightWithSpacing();
    const float height = std::max(ImGui::GetContentRegionAvail().y, row * 3.f + ImGui::GetStyle().FramePadding.y * 2.f);
    if (ImGui::BeginChild("##levels", ImVec2(0.f, height), ImGuiChildFlags_Borders)) {
      if (levels.empty()) {
        Widgets::Hint(Strings::LEVELS_EMPTY);
      }
      for (const std::string &level : levels) {
        const bool open = session.IsOpen() && session.Project() == editor.Project() && session.Level() == level;
        const std::string label = open ? Printf(session.Dirty() ? Strings::LEVELS_DIRTY_MARK : Strings::LEVELS_OPEN_MARK, level) : level;
        if (ImGui::Selectable((label + "##" + level).c_str(), selected_ == level, ImGuiSelectableFlags_AllowDoubleClick)) {
          selected_ = level;
          if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            editor.RequestOpen(level);
          }
        }
        context.probe.MarkLastItem("level.list." + level);
      }
    }
    ImGui::EndChild();
    DrawDialog(context);
    DrawQuestion(context);
  }

  void LevelsPanel::DrawDialog(PanelContext &context) {
    Levels::LevelEditor &editor = *editor_;
    if (openDialog_) {
      ImGui::OpenPopup(DIALOG_POPUP);
      openDialog_ = false;
    }
    const std::string title = dialog_ == Dialog::New         ? std::string(Strings::LEVELS_NEW_TITLE)
                              : dialog_ == Dialog::Duplicate ? Printf(Strings::LEVELS_DUPLICATE_TITLE, selected_)
                              : dialog_ == Dialog::Rename    ? Printf(Strings::LEVELS_RENAME_TITLE, selected_)
                                                             : std::string(Strings::LEVELS_DELETE);
    if (!ImGui::BeginPopupModal((title + DIALOG_POPUP).c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      return;
    }
    bool close = false;
    if (dialog_ == Dialog::Delete) {
      ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.f);
      ImGui::TextWrapped("%s", Printf(Strings::LEVELS_DELETE_TEXT, selected_, editor.Project()).c_str());
      ImGui::PopTextWrapPos();
      if (ImGui::Button(Strings::LEVELS_DELETE)) {
        if (editor.DeleteLevel(selected_)) {
          selected_.clear();
        }
        close = true;
      }
      context.probe.MarkLastItem("level.dialog.accept");
    } else {
      if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
      }
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.f);
      const bool enter = ImGui::InputTextWithHint("##level-name", Strings::LEVELS_NAME_HINT, &name_, ImGuiInputTextFlags_EnterReturnsTrue);
      context.probe.MarkLastItem("level.dialog.name");
      const bool valid = SceneDocument::IsLevelName(name_);
      if (!valid) {
        Widgets::Hint(Strings::LEVELS_NAME_HINT);
      }
      ImGui::BeginDisabled(!valid);
      const bool accept = ImGui::Button(Strings::LEVELS_ACCEPT) || (enter && valid);
      ImGui::EndDisabled();
      context.probe.MarkLastItem("level.dialog.accept");
      if (accept) {
        bool done = false;
        if (dialog_ == Dialog::New) {
          done = editor.CreateLevel(name_);
        } else if (dialog_ == Dialog::Duplicate) {
          done = editor.DuplicateLevel(selected_, name_);
        } else if (dialog_ == Dialog::Rename) {
          done = editor.RenameLevel(selected_, name_);
        }
        if (done) {
          selected_ = name_;
        }
        close = true;
      }
    }
    ImGui::SameLine();
    if (ImGui::Button(Strings::LEVELS_CANCEL) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
      close = true;
    }
    context.probe.MarkLastItem("level.dialog.cancel");
    if (close) {
      dialog_ = Dialog::None;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }

  void LevelsPanel::DrawQuestion(PanelContext &context) {
    Levels::LevelEditor &editor = *editor_;
    if (editor.Asking() != Levels::Pending::None && !ImGui::IsPopupOpen(ASK_POPUP)) {
      ImGui::OpenPopup(ASK_POPUP);
    }
    if (!ImGui::BeginPopupModal((std::string(Strings::LEVELS_ASK_TITLE) + ASK_POPUP).c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      return;
    }
    ImGui::TextUnformatted(Printf(Strings::LEVELS_ASK_TEXT, editor.Session().Level()).c_str());
    if (ImGui::Button(Strings::LEVELS_ASK_SAVE)) {
      editor.Answer(true, false);
    }
    context.probe.MarkLastItem("level.ask.save");
    ImGui::SameLine();
    if (ImGui::Button(Strings::LEVELS_ASK_DISCARD)) {
      editor.Answer(false, true);
    }
    context.probe.MarkLastItem("level.ask.discard");
    ImGui::SameLine();
    if (ImGui::Button(Strings::LEVELS_CANCEL)) {
      editor.Answer(false, false);
    }
    context.probe.MarkLastItem("level.ask.cancel");
    if (editor.Asking() == Levels::Pending::None) {
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }

  const PanelInfo &HierarchyPanel::Info() const {
    static const PanelInfo info{HIERARCHY_PANEL, Strings::PANEL_HIERARCHY, DockSlot::Left, WorkspaceBit(Workspace::Levels), ImVec2(240.f, 220.f), true};
    return info;
  }

  void HierarchyPanel::Create(bool child) {
    Levels::LevelEditor &editor = *editor_;
    Levels::LevelEdit &edit = editor.Session().Edit();
    const SceneDocument &document = edit.Document();
    // Nace en el centro de la vista, en la rejilla si se ajusta.
    SceneDocument::Vector position{editor.camera.center.x, editor.camera.center.y};
    if (editor.snap) {
      position = {Levels::Snap(position[0], document.grid[0]), Levels::Snap(position[1], document.grid[1])};
    }
    const std::optional<int> parent = child && edit.Primary() != 0 ? std::optional<int>(edit.Primary()) : std::nullopt;
    char name[64];
    std::snprintf(name, sizeof(name), Strings::HIERARCHY_NEW_NAME, document.nextId);
    editor.Report(edit.Create(name, LayerForNew(document, edit.Primary()), parent, position));
  }

  void HierarchyPanel::Draw(PanelContext &context) {
    Levels::LevelEditor &editor = *editor_;
    editor.Update();
    if (!editor.Session().IsOpen()) {
      Widgets::Hint(Strings::LEVELS_NO_LEVEL);
      return;
    }
    Levels::LevelEdit &edit = editor.Session().Edit();
    if (renaming_ != 0 && !edit.Document().Find(renaming_)) {
      renaming_ = 0; // se deshizo o se eliminó mientras se renombraba
    }
    ImGui::BeginDisabled(editor.Playing());
    const bool any = !edit.Selection().empty();
    const auto button = [&](const char *label, const char *probe, bool enabled) {
      WrapFor(label);
      ImGui::BeginDisabled(!enabled);
      const bool pressed = ImGui::Button(label);
      ImGui::EndDisabled();
      context.probe.MarkLastItem(probe);
      ImGui::SameLine();
      return pressed;
    };
    std::function<void()> action; // lo que cambia el documento se hace después de dibujar el árbol, que lo recorre
    if (button(Strings::HIERARCHY_CREATE, "level.hierarchy.create", true)) {
      action = [this] { Create(false); };
    }
    if (button(Strings::HIERARCHY_CREATE_CHILD, "level.hierarchy.create_child", any)) {
      action = [this] { Create(true); };
    }
    if (button(Strings::HIERARCHY_DUPLICATE, "level.hierarchy.duplicate", any)) {
      action = [&editor, &edit] { editor.Report(edit.Duplicate(edit.Selection())); };
    }
    if (button(Strings::HIERARCHY_DELETE, "level.hierarchy.delete", any)) {
      action = [&editor, &edit] { editor.Report(edit.Delete(edit.Selection())); };
    }
    if (button(Strings::HIERARCHY_UP, "level.hierarchy.up", any)) {
      action = [&editor, &edit] { editor.Report(edit.MoveAmongSiblings(edit.Primary(), -1)); };
    }
    if (button(Strings::HIERARCHY_DOWN, "level.hierarchy.down", any)) {
      action = [&editor, &edit] { editor.Report(edit.MoveAmongSiblings(edit.Primary(), 1)); };
    }
    ImGui::NewLine();
    ImGui::Separator();

    // Hijos de cada objeto en orden de documento; 0 reúne los que no tienen padre.
    std::map<int, std::vector<int>> children;
    const SceneDocument &document = edit.Document();
    for (const SceneDocument::Object &object : document.objects) {
      children[object.parent && document.Find(*object.parent) ? *object.parent : 0].push_back(object.id);
    }
    if (ImGui::BeginChild("##tree")) {
      if (const auto roots = children.find(0); roots != children.end()) {
        const std::vector<int> ids = roots->second;
        for (const int id : ids) {
          DrawNode(context, id, children, 0);
        }
      }
      // Lo que queda debajo del árbol recibe un objeto arrastrado para dejarlo sin padre.
      const ImVec2 rest = ImGui::GetContentRegionAvail();
      ImGui::InvisibleButton("##drop-root", ImVec2(std::max(rest.x, 1.f), std::max(rest.y, ImGui::GetTextLineHeight() * 2.f)));
      context.probe.MarkLastItem("level.hierarchy.root");
      if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload(OBJECT_PAYLOAD)) {
          const int dragged = *static_cast<const int *>(payload->Data);
          action = [&editor, &edit, dragged] { editor.Report(edit.SetParent(dragged, std::nullopt)); };
        }
        ImGui::EndDragDropTarget();
      }
      if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().KeyCtrl && !ImGui::GetIO().KeyShift) {
        edit.ClearSelection();
      }
    }
    ImGui::EndChild();
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !editor.Playing()) {
      LevelShortcuts(editor);
      if (renaming_ == 0 && edit.Primary() != 0 && !ImGui::GetIO().WantTextInput && ImGui::Shortcut(ImGuiKey_F2)) {
        renaming_ = edit.Primary();
        rename_ = edit.Document().Find(renaming_)->name;
        focusRename_ = true;
      }
    }
    ImGui::EndDisabled();
    if (action) {
      action();
    }
    Status(editor);
  }

  void HierarchyPanel::DrawNode(PanelContext &context, int id, const std::map<int, std::vector<int>> &children, int depth) {
    Levels::LevelEditor &editor = *editor_;
    Levels::LevelEdit &edit = editor.Session().Edit();
    const SceneDocument::Object *object = edit.Document().Find(id);
    if (!object || depth > 64) {
      return;
    }
    const std::string name = object->name;
    const auto found = children.find(id);
    const bool leaf = found == children.end();
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
    if (edit.IsSelected(id)) {
      flags |= ImGuiTreeNodeFlags_Selected;
    }
    if (leaf) {
      flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    }
    const bool renaming = renaming_ == id;
    const bool open = ImGui::TreeNodeEx(reinterpret_cast<void *>(static_cast<std::intptr_t>(id)), flags | (renaming ? ImGuiTreeNodeFlags_AllowOverlap : 0),
                                        "%s", renaming ? "" : name.c_str());
    context.probe.MarkLastItem("level.hierarchy." + std::to_string(id));
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) {
      const ImGuiIO &io = ImGui::GetIO();
      if (io.KeyCtrl) {
        edit.ToggleSelection(id);
      } else if (io.KeyShift) {
        edit.AddToSelection(id);
      } else {
        edit.Select({id});
      }
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !renaming) {
      renaming_ = id;
      rename_ = name;
      focusRename_ = true;
    }
    if (ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload(OBJECT_PAYLOAD, &id, sizeof(id));
      ImGui::TextUnformatted(name.c_str());
      ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget()) {
      if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload(OBJECT_PAYLOAD)) {
        const int dragged = *static_cast<const int *>(payload->Data);
        editor.App().Defer([&editor, dragged, id] { editor.Report(editor.Session().Edit().SetParent(dragged, id)); });
      }
      ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem()) {
      const std::string &project = editor.Session().Project();
      if (ImGui::MenuItem(Strings::HIERARCHY_RENAME)) {
        renaming_ = id;
        rename_ = name;
        focusRename_ = true;
      }
      if (ImGui::MenuItem(Strings::HIERARCHY_DUPLICATE)) {
        editor.App().Defer([&editor, id] { editor.Report(editor.Session().Edit().Duplicate({id})); });
      }
      if (ImGui::MenuItem(Strings::HIERARCHY_COPY)) {
        (void)edit.Copy(edit.IsSelected(id) ? edit.Selection() : std::vector<int>{id}, project);
      }
      if (ImGui::MenuItem(Strings::HIERARCHY_PASTE_INSIDE, nullptr, false, edit.CanPaste(project))) {
        editor.App().Defer([&editor, id] { editor.Report(editor.Session().Edit().Paste(editor.Session().Project(), id)); });
      }
      if (ImGui::MenuItem(Strings::HIERARCHY_UNPARENT, nullptr, false, object->parent.has_value())) {
        editor.App().Defer([&editor, id] { editor.Report(editor.Session().Edit().SetParent(id, std::nullopt)); });
      }
      if (ImGui::MenuItem(Strings::HIERARCHY_DELETE)) {
        editor.App().Defer([&editor, id] { editor.Report(editor.Session().Edit().Delete({id})); });
      }
      ImGui::EndPopup();
    }
    if (renaming) {
      ImGui::SameLine();
      if (focusRename_) {
        ImGui::SetKeyboardFocusHere();
        focusRename_ = false;
      }
      ImGui::SetNextItemWidth(-1.f);
      const bool enter = ImGui::InputText("##rename", &rename_, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
      context.probe.MarkLastItem("level.hierarchy.rename");
      if (enter || ImGui::IsItemDeactivatedAfterEdit()) {
        const std::string chosen = rename_;
        renaming_ = 0;
        editor.App().Defer([&editor, id, chosen] { editor.Report(editor.Session().Edit().Rename(id, chosen)); });
      } else if (ImGui::IsItemDeactivated()) {
        renaming_ = 0; // Esc o un clic fuera sin cambiar nada
      }
    }
    if (open && !leaf) {
      for (const int child : found->second) {
        DrawNode(context, child, children, depth + 1);
      }
      ImGui::TreePop();
    }
  }
} // namespace AeEditor
