#include "CharacterLab/Strings.h"
#include "CharacterLab/Workspace.h"
#include "Panels.h"

#include "Editor/EditorApp.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <imgui.h>
#include <imgui-SFML.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <set>

namespace AeCharacterLab {
  namespace {
    constexpr int MAX_STAGE_ZOOM = 16; // «Ajustar» no pasa de aquí: un rig de 16 px se ve a 256
    // Sockets habituales (04 §12.1): los agarres de las manos, los de respaldo para escudos y armas guardadas y uno de accesorio.
    constexpr std::array<const char *, 5> COMMON_SOCKETS = {"hand.left", "hand.right", "back", "belt", "accessory"};
    constexpr std::array<int, 4> FIXED_ZOOMS = {1, 2, 4, 8}; // los zooms fijos del escenario: la escala del juego y sus ampliaciones (04 §18)
    constexpr std::size_t SHOWN_MARKS = 8; // las últimas marcas emitidas al reproducir que se enseñan
    constexpr float PICK_RADIUS = 8.f; // píxeles de pantalla alrededor de un socket que lo toman
    constexpr std::size_t SHOWN_PROBLEMS = 10; // los primeros problemas; el resto está en la Consola
    constexpr std::array<const char *, 3> PROJECTIONS = {"topdown", "isometric", "side-scroller"};
    constexpr std::array<CharacterView, CHARACTER_VIEW_COUNT> VIEWS = {CharacterView::N, CharacterView::NE, CharacterView::E, CharacterView::SE,
                                                                       CharacterView::S, CharacterView::SW, CharacterView::W, CharacterView::NW};

    std::string ViewText(CharacterView view) { return std::string(CharacterViewName(view)); }

    std::string Join(const std::vector<std::string> &values) {
      std::string text;
      for (const std::string &value : values) {
        text += (text.empty() ? "" : ", ") + value;
      }
      return text.empty() ? std::string(Strings::NO_VALUE) : text;
    }

    // Una viñeta cuyo texto se ajusta al ancho de la columna: los problemas del Character System son largos.
    void WrappedBullet(const std::string &text) {
      ImGui::Bullet();
      ImGui::SameLine();
      ImGui::PushTextWrapPos(0.f);
      ImGui::TextUnformatted(text.c_str());
      ImGui::PopTextWrapPos();
    }

    void ProblemList(const std::vector<std::string> &problems) {
      for (std::size_t i = 0; i < std::min(problems.size(), SHOWN_PROBLEMS); ++i) {
        WrappedBullet(problems[i]);
      }
      if (problems.size() > SHOWN_PROBLEMS) {
        ImGui::Text(Strings::MORE_PROBLEMS, static_cast<int>(problems.size() - SHOWN_PROBLEMS));
      }
    }

    // Los sockets en orden de árbol con su profundidad: cada uno detrás de su padre y los hermanos en el orden del rig.
    std::vector<std::pair<std::string, int>> TreeOrder(const RigDraft &rig) {
      std::vector<std::pair<std::string, int>> order;
      std::set<std::string> placed;
      const std::function<void(const std::string &, int)> visit = [&](const std::string &socket, int depth) {
        if (!placed.insert(socket).second) {
          return; // un ciclo: lo dice la validación
        }
        order.emplace_back(socket, depth);
        for (const std::string &child : rig.Children(socket)) {
          visit(child, depth + 1);
        }
      };
      for (const RigSocket &socket : rig.sockets) {
        if (socket.parent.empty() || !rig.SocketIndex(socket.parent)) {
          visit(socket.id, 0);
        }
      }
      for (const RigSocket &socket : rig.sockets) {
        if (!placed.contains(socket.id)) {
          visit(socket.id, 0);
        }
      }
      return order;
    }

    // Un socket y todos los que cuelgan de él: no puede ser su propio padre.
    bool InSubtree(const RigDraft &rig, const std::string &socket, const std::string &root) {
      std::set<std::string> seen;
      for (std::string at = socket; !at.empty();) {
        if (at == root) {
          return true;
        }
        if (!seen.insert(at).second) {
          return false;
        }
        const std::optional<std::size_t> index = rig.SocketIndex(at);
        at = index ? rig.sockets[*index].parent : std::string();
      }
      return false;
    }

    // De dónde sale la pose de una vista para una acción: propia, espejo de otra, sustituta o ninguna.
    std::string ViewState(const RigDraft &rig, const std::string &action, CharacterView view) {
      char line[96];
      if (const RigFrames *frames = rig.Pose(action, view)) {
        std::snprintf(line, sizeof(line), Strings::RIG_VIEW_OWN, static_cast<int>(frames->size()));
        return line;
      }
      if (const RigFallback *fallback = rig.FallbackOf(action, view)) {
        std::snprintf(line, sizeof(line), fallback->mirror ? Strings::RIG_VIEW_MIRROR : Strings::RIG_VIEW_FROM, ViewText(fallback->from).c_str());
        return line;
      }
      return Strings::RIG_VIEW_NONE;
    }
  } // namespace

  const AeEditor::PanelInfo &RigPanel::Info() const {
    static const AeEditor::PanelInfo info{RIG_PANEL, Strings::PANEL_RIG, AeEditor::DockSlot::Center, AeEditor::WorkspaceBit(AeEditor::Workspace::Characters),
                                          ImVec2(560.f, 360.f)};
    return info;
  }

  void RigPanel::Reset(const RigDocument *document) {
    socket_.clear();
    action_.clear();
    frame_ = 0;
    playing_ = false;
    zoom_ = 0;
    dragging_.reset();
    stageProblem_.clear();
    problem_.clear();
    plan_.reset();
    publishProblems_.clear();
    rename_.clear();
    jointChild_.clear();
    unionsRevision_ = ~std::uint64_t{0}; // otro rig puede tener la misma revisión: sus uniones se vuelven a calcular
    template_.plan.reset(); // el plan de plantilla era del rig anterior
    template_.problems.clear();
    piecesDefinition_.clear();
    DropActor();
    player_.Stop();
    playerFrame_ = -1;
    emitted_.clear();
    copied_.reset();
    freshClip_ = false;
    newMark_.clear();
    reviewDefinition_.clear();
    reviewFile_.clear();
    clipTemplate_.plan.reset();
    clipTemplate_.problems.clear();
    deriveTemplate_.clear();
    if (document == nullptr) {
      return;
    }
    const RigDraft &rig = document->Rig();
    if (!rig.actions.empty()) {
      action_ = rig.actions.begin()->first;
    }
    view_ = rig.projection == "side-scroller" ? CharacterView::E : CharacterView::S;
    for (const CharacterView view : VIEWS) {
      if (!action_.empty() && rig.Pose(action_, view) != nullptr) {
        view_ = view;
        break;
      }
    }
    socket_ = rig.sockets.empty() ? std::string() : rig.sockets.front().id;
  }

  void RigPanel::Draw(AeEditor::PanelContext &context) {
    Workbench &bench = lab_->Update();
    if (bench.Root().empty() || bench.Selected() == nullptr || !bench.Catalog().catalog) {
      catalog_.reset();
      if (bench.Root().empty()) {
        AeEditor::Widgets::Hint(Strings::NO_ROOT);
      } else if (bench.Selected() == nullptr) {
        AeEditor::Widgets::Hint(bench.Projects().empty() ? Strings::NO_PROJECTS : Strings::PROJECT_NONE);
      } else {
        AeEditor::Widgets::Warning(Strings::APPEARANCE_NO_CATALOG);
      }
      return;
    }
    // Otra versión del catálogo, como la que nace al publicar: un plan preparado contra la anterior ya no vale.
    if (bench.Catalog().catalog != catalog_) {
      catalog_ = bench.Catalog().catalog;
      plan_.reset();
      template_.plan.reset();
      apply_.plan.reset();
      clipTemplate_.plan.reset();
    }
    if (bench.RigSerial() != shownSerial_) {
      shownSerial_ = bench.RigSerial();
      Reset(bench.Rig());
    }
    Header(context, bench);
    RigDocument *document = bench.Rig();
    if (document == nullptr) {
      return;
    }
    // Deshacer y rehacer con el foco en el panel, como en el Lienzo; escribiendo en un campo, el atajo es del campo.
    if (!ImGui::GetIO().WantTextInput && !dragging_) {
      if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z)) {
        (void)document->Undo();
      }
      if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)) {
        (void)document->Redo();
      }
    }
    // Lo elegido sigue existiendo tras deshacer, renombrar o quitar.
    const RigDraft &rig = document->Rig();
    if (!socket_.empty() && !rig.SocketIndex(socket_)) {
      socket_ = rig.sockets.empty() ? std::string() : rig.sockets.front().id;
    }
    if (!action_.empty() && !rig.actions.contains(action_)) {
      action_ = rig.actions.empty() ? std::string() : rig.actions.begin()->first;
    }
    if (action_.empty() && !rig.actions.empty()) {
      action_ = rig.actions.begin()->first;
    }

    ImGui::BeginChild("##rig-controls", ImVec2(360.f * context.scale, 0.f), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);
    if (ImGui::BeginTabBar("##rig-steps")) {
      const auto tab = [&](const char *label, const char *probe, auto &&body) {
        const bool open = ImGui::BeginTabItem(label);
        context.probe.MarkLastItem(probe);
        if (open) {
          body();
          ImGui::EndTabItem();
        }
      };
      tab(Strings::RIG_TAB_SKELETON, "characterlab.rig.tab.skeleton", [&] { Skeleton(context, *document); });
      tab(Strings::RIG_TAB_LAYERS, "characterlab.rig.tab.layers", [&] { Layers(context, *document); });
      tab(Strings::RIG_TAB_ACTIONS, "characterlab.rig.tab.actions", [&] { Actions(context, bench, *document); });
      tab(Strings::RIG_TAB_TIMELINE, "characterlab.rig.tab.timeline", [&] { Timeline(context, bench, *document); });
      tab(Strings::RIG_TAB_JOINTS, "characterlab.rig.tab.joints", [&] { Joints(context, bench, *document); });
      tab(Strings::RIG_TAB_PUBLISH, "characterlab.rig.tab.publish", [&] { Publishing(context, bench); });
      ImGui::EndTabBar();
    }
    if (!problem_.empty()) {
      AeEditor::Widgets::Error(problem_);
      context.probe.MarkLastItem("characterlab.rig.problem");
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##rig-stage", ImVec2(0.f, 0.f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    Stage(context, bench, *document);
    ImGui::EndChild();
  }

  void RigPanel::Header(AeEditor::PanelContext &context, Workbench &bench) {
    char line[512];
    RigDocument *document = bench.Rig();
    // El rig que se edita: uno publicado del catálogo, que se abre como borrador, o un borrador del proyecto.
    std::vector<std::string> ids;
    for (const CharacterRig2D &rig : catalog_->Rigs()) {
      ids.push_back(rig.id);
    }
    for (const std::string &draft : bench.RigDrafts()) {
      if (std::ranges::find(ids, draft) == ids.end()) {
        ids.push_back(draft);
      }
    }
    ImGui::SetNextItemWidth(220.f * context.scale);
    if (ImGui::BeginCombo(Strings::RIG_CHOOSE, document != nullptr ? document->Rig().id.c_str() : Strings::RIG_NONE)) {
      for (const std::string &id : ids) {
        const bool published = catalog_->FindRig(id) != nullptr;
        const bool drafted = std::ranges::find(bench.RigDrafts(), id) != bench.RigDrafts().end();
        const std::string label = id + " " + (drafted ? (published ? Strings::RIG_TAG_EDITED : Strings::RIG_TAG_DRAFT) : Strings::RIG_TAG_PUBLISHED);
        if (ImGui::Selectable(label.c_str(), document != nullptr && document->Rig().id == id)) {
          problem_.clear();
          (void)bench.EditRig(id, problem_);
          creating_ = false;
        }
        context.probe.MarkLastItem("characterlab.rig.choose." + id);
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.rig.choose");
    ImGui::SameLine();
    if (ImGui::Button(Strings::RIG_NEW)) {
      creating_ = !creating_;
      problem_.clear();
    }
    context.probe.MarkLastItem("characterlab.rig.new");
    if (document != nullptr) {
      ImGui::SameLine();
      if (ImGui::Button(Strings::RIG_CLOSE)) {
        problem_.clear();
        (void)bench.CloseRig(problem_);
        return;
      }
      context.probe.MarkLastItem("characterlab.rig.close");
    }

    if (creating_) {
      // Un rig nuevo: su ID, el lienzo común de sus poses con los pies en él, cuatro u ocho direcciones y la proyección (04 §4).
      ImGui::SeparatorText(Strings::RIG_NEW_TITLE);
      ImGui::SetNextItemWidth(200.f * context.scale);
      (void)AeEditor::Widgets::InputString(Strings::RIG_ID, newId_, 0, "leg.v1");
      context.probe.MarkLastItem("characterlab.rig.new.id");
      AeEditor::Widgets::Hint(Strings::RIG_ID_RULE);
      ImGui::SetNextItemWidth(140.f * context.scale);
      ImGui::InputInt2(Strings::RIG_CANVAS, newCanvas_);
      context.probe.MarkLastItem("characterlab.rig.new.canvas");
      ImGui::SetNextItemWidth(140.f * context.scale);
      ImGui::InputInt2(Strings::RIG_FEET, newFeet_);
      context.probe.MarkLastItem("characterlab.rig.new.feet");
      ImGui::TextUnformatted(Strings::RIG_DIRECTIONS);
      ImGui::SameLine();
      ImGui::RadioButton("4", &newDirections_, 4);
      context.probe.MarkLastItem("characterlab.rig.new.directions.4");
      ImGui::SameLine();
      ImGui::RadioButton("8", &newDirections_, 8);
      context.probe.MarkLastItem("characterlab.rig.new.directions.8");
      ImGui::SetNextItemWidth(160.f * context.scale);
      if (ImGui::BeginCombo(Strings::RIG_PROJECTION, PROJECTIONS[static_cast<std::size_t>(newProjection_)])) {
        for (int i = 0; i < static_cast<int>(PROJECTIONS.size()); ++i) {
          if (ImGui::Selectable(PROJECTIONS[static_cast<std::size_t>(i)], i == newProjection_)) {
            newProjection_ = i;
          }
          context.probe.MarkLastItem(std::string("characterlab.rig.new.projection.") + PROJECTIONS[static_cast<std::size_t>(i)]);
        }
        ImGui::EndCombo();
      }
      context.probe.MarkLastItem("characterlab.rig.new.projection");
      if (ImGui::Button(Strings::CREATE)) {
        problem_.clear();
        if (bench.CreateRig(newId_, CharacterPoint{newCanvas_[0], newCanvas_[1]}, CharacterPoint{newFeet_[0], newFeet_[1]}, newDirections_,
                            PROJECTIONS[static_cast<std::size_t>(newProjection_)], problem_)) {
          creating_ = false;
          newId_.clear();
        }
      }
      context.probe.MarkLastItem("characterlab.rig.new.create");
      ImGui::SameLine();
      if (ImGui::Button(Strings::CANCEL)) {
        creating_ = false;
      }
      context.probe.MarkLastItem("characterlab.rig.new.cancel");
      if (!problem_.empty()) {
        AeEditor::Widgets::Error(problem_);
        context.probe.MarkLastItem("characterlab.rig.new.problem");
      }
      ImGui::Separator();
    }
    Library(context, bench);
    document = bench.Rig(); // derivar un rig de una plantilla abre su borrador
    if (document == nullptr) {
      if (!creating_) {
        AeEditor::Widgets::Hint(Strings::RIG_PICK);
        if (!problem_.empty()) {
          AeEditor::Widgets::Error(problem_);
          context.probe.MarkLastItem("characterlab.rig.problem");
        }
      }
      return;
    }
    // Lo abierto, deshacer y rehacer, y si está guardado.
    const RigDraft &rig = document->Rig();
    std::snprintf(line, sizeof(line), Strings::RIG_OPEN_LINE, rig.id.c_str(), rig.canvas.x, rig.canvas.y, rig.root.x, rig.root.y, rig.directions, rig.projection.c_str());
    ImGui::TextWrapped("%s", line);
    context.probe.MarkLastItem("characterlab.rig.open");
    ImGui::BeginDisabled(!document->CanUndo());
    if (ImGui::Button(Strings::UNDO)) {
      (void)document->Undo();
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.undo");
    if (document->CanUndo() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip(Strings::UNDO_STEP, document->UndoLabel().c_str());
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!document->CanRedo());
    if (ImGui::Button(Strings::REDO)) {
      (void)document->Redo();
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.redo");
    if (document->CanRedo() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip(Strings::REDO_STEP, document->RedoLabel().c_str());
    }
    ImGui::SameLine();
    if (!bench.RigProblem().empty()) {
      AeEditor::Widgets::Error(bench.RigProblem());
    } else {
      AeEditor::Widgets::Hint(bench.RigDirty() ? Strings::UNSAVED : Strings::SAVED);
    }
    context.probe.MarkLastItem("characterlab.rig.saved");
  }

  void RigPanel::Skeleton(AeEditor::PanelContext &context, RigDocument &document) {
    const RigDraft &rig = document.Rig();
    if (!rig.templateId.empty()) {
      // Un rig derivado (04 §12.2): su árbol es el de su plantilla; añadir, renombrar, mover de padre o quitar sockets se niega.
      char derived[256];
      std::snprintf(derived, sizeof(derived), Strings::RIG_DERIVED_FROM, rig.templateId.c_str());
      AeEditor::Widgets::Hint(derived);
      context.probe.MarkLastItem("characterlab.rig.derived");
    }
    // El árbol de sockets: un hueso va de cada socket a su padre.
    for (const auto &[socket, depth] : TreeOrder(rig)) {
      ImGui::Indent(static_cast<float>(depth) * 14.f * context.scale + 1.f);
      if (ImGui::Selectable(socket.c_str(), socket == socket_)) {
        socket_ = socket;
        rename_.clear();
        jointChild_.clear();
      }
      context.probe.MarkLastItem("characterlab.rig.tree." + socket);
      ImGui::Unindent(static_cast<float>(depth) * 14.f * context.scale + 1.f);
    }
    // Un hijo nuevo del elegido (o de la raíz), unos píxeles por encima de él en cada cuadro.
    ImGui::SeparatorText(Strings::RIG_NEW_SOCKET);
    ImGui::SetNextItemWidth(150.f * context.scale);
    (void)AeEditor::Widgets::InputString("##rig-new-socket", newSocket_, 0, Strings::RIG_SOCKET_NAME);
    context.probe.MarkLastItem("characterlab.rig.socket.name");
    ImGui::SameLine();
    ImGui::BeginDisabled(newSocket_.empty() || socket_.empty());
    if (ImGui::Button(Strings::RIG_ADD_CHILD)) {
      problem_.clear();
      if (document.AddSocket(newSocket_, socket_, problem_)) {
        socket_ = newSocket_;
        newSocket_.clear();
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.socket.add");
    // Los nombres habituales de agarres, respaldo y accesorio (04 §12.1): elegir uno lo escribe en el campo.
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.f * context.scale);
    if (ImGui::BeginCombo("##rig-common-sockets", Strings::RIG_COMMON_SOCKETS)) {
      for (const char *common : COMMON_SOCKETS) {
        if (rig.SocketIndex(common)) {
          continue;
        }
        if (ImGui::Selectable(common)) {
          newSocket_ = common;
        }
        context.probe.MarkLastItem(std::string("characterlab.rig.socket.common.") + common);
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.rig.socket.common");
    if (socket_.empty()) {
      return;
    }

    char line[256];
    ImGui::SeparatorText(socket_.c_str());
    // Los fragmentos de las piezas publicadas que van a este socket (04 §12.1): quitarlo o renombrarlo los dejaría sin sitio.
    std::string attached;
    for (const RigFragment &fragment : FragmentsOn(*catalog_, rig.id)) {
      if (fragment.socket == socket_) {
        attached += (attached.empty() ? "" : ", ") + fragment.part + "." + fragment.fragment;
      }
    }
    if (!attached.empty()) {
      ImGui::PushTextWrapPos(0.f);
      ImGui::Text(Strings::RIG_SOCKET_FRAGMENTS, attached.c_str());
      ImGui::PopTextWrapPos();
      context.probe.MarkLastItem("characterlab.rig.socket.fragments");
    }
    // Su posición en el cuadro del escenario: escribirla es un paso, como arrastrarlo.
    const RigFrames *frames = action_.empty() ? nullptr : rig.Pose(action_, view_);
    const std::optional<std::size_t> index = rig.SocketIndex(socket_);
    if (frames != nullptr && index && frame_ < static_cast<int>(frames->size())) {
      const CharacterPoint at = (*frames)[static_cast<std::size_t>(frame_)][*index];
      int position[2] = {at.x, at.y};
      std::snprintf(line, sizeof(line), Strings::RIG_POSITION, action_.c_str(), ViewText(view_).c_str(), frame_ + 1);
      ImGui::TextUnformatted(line);
      // Un campo por coordenada: tomarlo, escribir y soltarlo es un solo paso, como un arrastre, y respeta los rangos.
      for (int axis = 0; axis < 2; ++axis) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(64.f * context.scale);
        const bool changed = ImGui::InputInt(axis == 0 ? "x##rig-socket-x" : "y##rig-socket-y", &position[axis], 0, 0);
        if (ImGui::IsItemActivated()) {
          document.Begin(Strings::STEP_MOVE_SOCKET);
        }
        if (changed) {
          stageProblem_.clear();
          (void)document.MoveSocket(action_, view_, static_cast<std::size_t>(frame_), socket_, CharacterPoint{position[0], position[1]}, children_, &stageProblem_);
        }
        if (ImGui::IsItemDeactivated()) {
          document.End();
        }
        context.probe.MarkLastItem(axis == 0 ? "characterlab.rig.socket.x" : "characterlab.rig.socket.y");
      }
      if (!stageProblem_.empty()) {
        AeEditor::Widgets::Warning(stageProblem_);
      }
    } else {
      AeEditor::Widgets::Hint(Strings::RIG_NO_FRAME);
    }
    // Renombrar, cambiar de padre o quitar: el árbol nunca tiene ciclos y solo se quitan hojas.
    ImGui::SetNextItemWidth(150.f * context.scale);
    (void)AeEditor::Widgets::InputString("##rig-rename", rename_, 0, socket_.c_str());
    context.probe.MarkLastItem("characterlab.rig.socket.rename_name");
    ImGui::SameLine();
    ImGui::BeginDisabled(rename_.empty() || rename_ == socket_);
    if (ImGui::Button(Strings::RIG_RENAME)) {
      problem_.clear();
      if (document.RenameSocket(socket_, rename_, problem_)) {
        socket_ = rename_;
        rename_.clear();
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.socket.rename");
    const std::string parent = index ? rig.sockets[*index].parent : std::string();
    ImGui::SetNextItemWidth(150.f * context.scale);
    if (ImGui::BeginCombo(Strings::RIG_PARENT, parent.empty() ? Strings::RIG_NO_PARENT : parent.c_str())) {
      for (const RigSocket &candidate : rig.sockets) {
        if (InSubtree(rig, candidate.id, socket_)) {
          continue; // él mismo y lo que cuelga de él formarían un ciclo
        }
        if (ImGui::Selectable(candidate.id.c_str(), candidate.id == parent) && candidate.id != parent) {
          problem_.clear();
          (void)document.SetParent(socket_, candidate.id, problem_);
        }
        context.probe.MarkLastItem("characterlab.rig.socket.parent." + candidate.id);
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.rig.socket.parent");
    if (ImGui::Button(Strings::RIG_REMOVE_SOCKET)) {
      problem_.clear();
      (void)document.RemoveSocket(socket_, problem_);
    }
    context.probe.MarkLastItem("characterlab.rig.socket.remove");
  }

  void RigPanel::Layers(AeEditor::PanelContext &context, RigDocument &document) {
    const RigDraft &rig = document.Rig();
    // Las capas en que pintan las piezas; quitar una la saca también del orden de cada vista.
    for (const std::string &layer : rig.layers) {
      ImGui::PushID(layer.c_str());
      ImGui::TextUnformatted(layer.c_str());
      ImGui::SameLine();
      if (ImGui::SmallButton(Strings::RIG_REMOVE)) {
        (void)document.RemoveLayer(layer);
        ImGui::PopID();
        break; // la lista cambió
      }
      context.probe.MarkLastItem("characterlab.rig.layer.remove." + layer);
      ImGui::PopID();
    }
    ImGui::SetNextItemWidth(150.f * context.scale);
    (void)AeEditor::Widgets::InputString("##rig-new-layer", newLayer_, 0, Strings::RIG_LAYER_NAME);
    context.probe.MarkLastItem("characterlab.rig.layer.name");
    ImGui::SameLine();
    ImGui::BeginDisabled(newLayer_.empty());
    if (ImGui::Button(Strings::RIG_ADD_LAYER)) {
      problem_.clear();
      if (document.AddLayer(newLayer_, problem_)) {
        newLayer_.clear();
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.layer.add");

    // El orden de la vista del escenario, de atrás adelante; una capa que falta no se ve en esa vista.
    char line[128];
    std::snprintf(line, sizeof(line), Strings::RIG_ORDER, ViewText(view_).c_str());
    ImGui::SeparatorText(line);
    const std::optional<std::vector<std::string>> &order = rig.order[static_cast<std::size_t>(view_)];
    if (!order) {
      AeEditor::Widgets::Hint(Strings::RIG_NO_ORDER);
      if (ImGui::Button(Strings::RIG_GIVE_ORDER)) {
        problem_.clear();
        (void)document.SetOrder(view_, rig.layers, problem_);
      }
      context.probe.MarkLastItem("characterlab.rig.order.own");
      return;
    }
    std::vector<std::string> next = *order;
    bool changed = false;
    for (std::size_t i = 0; i < order->size(); ++i) {
      const std::string &layer = (*order)[i];
      ImGui::PushID(static_cast<int>(i));
      ImGui::BeginDisabled(i == 0);
      if (ImGui::ArrowButton("##up", ImGuiDir_Up)) {
        std::swap(next[i], next[i - 1]);
        changed = true;
      }
      ImGui::EndDisabled();
      context.probe.MarkLastItem("characterlab.rig.order." + layer + ".up");
      ImGui::SameLine();
      ImGui::BeginDisabled(i + 1 == order->size());
      if (ImGui::ArrowButton("##down", ImGuiDir_Down)) {
        std::swap(next[i], next[i + 1]);
        changed = true;
      }
      ImGui::EndDisabled();
      context.probe.MarkLastItem("characterlab.rig.order." + layer + ".down");
      ImGui::SameLine();
      ImGui::TextUnformatted(layer.c_str());
      ImGui::PopID();
    }
    // Las capas del rig que no están en esta vista, para añadirlas delante; y quitar una de la vista.
    for (const std::string &layer : rig.layers) {
      ImGui::PushID(layer.c_str());
      bool shown = std::ranges::find(*order, layer) != order->end();
      if (ImGui::Checkbox(layer.c_str(), &shown)) {
        if (shown) {
          next.push_back(layer);
        } else {
          std::erase(next, layer);
        }
        changed = true;
      }
      context.probe.MarkLastItem("characterlab.rig.order." + layer + ".shown");
      ImGui::PopID();
    }
    if (changed) {
      problem_.clear();
      (void)document.SetOrder(view_, next, problem_);
    }
    if (ImGui::Button(Strings::RIG_CLEAR_ORDER)) {
      problem_.clear();
      (void)document.SetOrder(view_, std::nullopt, problem_);
    }
    context.probe.MarkLastItem("characterlab.rig.order.clear");
  }

  void RigPanel::Actions(AeEditor::PanelContext &context, Workbench &bench, RigDocument &document) {
    const RigDraft &rig = document.Rig();
    char line[256];
    // Cada acción reproduce un clip, del catálogo o en edición con el rig; sus vistas tienen los cuadros de ese clip.
    for (const auto &[action, clip] : rig.actions) {
      const CharacterClip2D *found = bench.Clip(clip);
      std::snprintf(line, sizeof(line), Strings::RIG_ACTION_LINE, action.c_str(), clip.c_str(), found != nullptr ? found->frames : 0);
      if (ImGui::Selectable(line, action == action_)) {
        action_ = action;
        frame_ = 0;
      }
      context.probe.MarkLastItem("characterlab.rig.action." + action);
    }
    ImGui::SeparatorText(Strings::RIG_NEW_ACTION);
    ImGui::SetNextItemWidth(120.f * context.scale);
    (void)AeEditor::Widgets::InputString("##rig-new-action", newAction_, 0, Strings::RIG_ACTION_NAME);
    context.probe.MarkLastItem("characterlab.rig.action.name");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120.f * context.scale);
    if (ImGui::BeginCombo("##rig-clip", freshClip_ ? Strings::RIG_NEW_CLIP : (newClip_.empty() ? Strings::RIG_CLIP : newClip_.c_str()))) {
      // Un clip nuevo, que nace con la acción (5E.2), o uno que ya existe: publicado o en edición con el rig.
      if (ImGui::Selectable(Strings::RIG_NEW_CLIP, freshClip_)) {
        freshClip_ = true;
        newClip_.clear();
      }
      context.probe.MarkLastItem("characterlab.rig.action.clip.new");
      const auto offer = [&](const CharacterClip2D &clip) {
        std::snprintf(line, sizeof(line), Strings::RIG_CLIP_LINE, clip.id.c_str(), clip.frames);
        if (ImGui::Selectable(line, !freshClip_ && clip.id == newClip_)) {
          freshClip_ = false;
          newClip_ = clip.id;
          if (newAction_.empty()) {
            newAction_ = clip.id; // lo normal: la acción se llama como su clip
          }
        }
        context.probe.MarkLastItem("characterlab.rig.action.clip." + clip.id);
      };
      for (const CharacterClip2D &clip : catalog_->Clips()) {
        const auto edited = rig.clips.find(clip.id);
        offer(edited != rig.clips.end() ? edited->second : clip);
      }
      for (const auto &[id, clip] : rig.clips) {
        if (catalog_->FindClip(id) == nullptr) {
          offer(clip);
        }
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.rig.action.clip");
    if (freshClip_) {
      ImGui::SetNextItemWidth(70.f * context.scale);
      ImGui::InputInt(Strings::RIG_NEW_CLIP_FRAMES, &freshFrames_, 0, 0);
      freshFrames_ = std::clamp(freshFrames_, 1, MAX_RIG_FRAMES);
      context.probe.MarkLastItem("characterlab.rig.action.clip.frames");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(70.f * context.scale);
      ImGui::InputFloat(Strings::RIG_CLIP_FPS, &freshFps_, 0.f, 0.f, "%.4g");
      context.probe.MarkLastItem("characterlab.rig.action.clip.fps");
      AeEditor::Widgets::Hint(Strings::RIG_NEW_CLIP_HINT);
    } else {
      ImGui::SameLine();
    }
    ImGui::BeginDisabled(newAction_.empty() || (!freshClip_ && newClip_.empty()));
    if (ImGui::Button(Strings::RIG_ADD_ACTION)) {
      problem_.clear();
      bool added = false;
      // El clip nuevo se llama como la acción; si ese ID ya es de otro clip, como el de la misma acción en otra perspectiva (04 §11), lleva
      // además el del rig.
      const std::string freshId = bench.Clip(newAction_) == nullptr ? newAction_ : newAction_ + "." + rig.id;
      if (!freshClip_) {
        added = document.AddAction(newAction_, newClip_, problem_);
      } else if (bench.Clip(freshId) != nullptr) {
        std::snprintf(line, sizeof(line), Strings::RIG_CLIP_TAKEN, freshId.c_str());
        problem_ = line;
      } else {
        // El clip y la acción, en un solo paso: deshacerlo se lleva los dos.
        CharacterClip2D clip;
        clip.id = freshId;
        clip.frames = freshFrames_;
        clip.fps = freshFps_;
        document.Begin(Strings::STEP_NEW_ACTION);
        added = document.SetClip(clip, problem_) && document.AddAction(newAction_, clip.id, problem_);
        if (added) {
          document.End();
        } else {
          document.Rollback();
        }
      }
      if (added) {
        action_ = newAction_;
        frame_ = 0;
        newAction_.clear();
        newClip_.clear();
        freshClip_ = false;
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.action.add");
    // O una acción que deriva de una plantilla de clip del catálogo (5E.3, 04 §13.2): nace con su clip, sus poses y su movimiento.
    if (!catalog_->ClipTemplates().empty()) {
      ImGui::SetNextItemWidth(180.f * context.scale);
      if (ImGui::BeginCombo("##rig-clip-template", deriveTemplate_.empty() ? Strings::RIG_CLIP_DERIVE_PICK : deriveTemplate_.c_str())) {
        for (const CharacterClipTemplate2D &source : catalog_->ClipTemplates()) {
          char fps[32];
          std::snprintf(fps, sizeof(fps), "%.4g", static_cast<double>(source.clip.fps));
          std::snprintf(line, sizeof(line), Strings::RIG_CLIP_DERIVE_LINE, source.clip.id.c_str(), source.clip.frames, fps, static_cast<int>(source.sockets.size()));
          if (ImGui::Selectable(line, source.clip.id == deriveTemplate_)) {
            deriveTemplate_ = source.clip.id;
          }
          context.probe.MarkLastItem("characterlab.rig.action.template." + source.clip.id);
        }
        ImGui::EndCombo();
      }
      context.probe.MarkLastItem("characterlab.rig.action.template");
      ImGui::SameLine();
      ImGui::BeginDisabled(newAction_.empty() || deriveTemplate_.empty());
      if (ImGui::Button(Strings::RIG_CLIP_DERIVE)) {
        problem_.clear();
        // Su clip se llama como la acción; si ese ID ya es de otro clip del catálogo, lleva además el del rig.
        const std::string clipId = bench.Clip(newAction_) == nullptr ? newAction_ : newAction_ + "." + rig.id;
        if (bench.DeriveClip(deriveTemplate_, newAction_, clipId, problem_)) {
          action_ = newAction_;
          frame_ = 0;
          newAction_.clear();
          deriveTemplate_.clear();
        }
      }
      ImGui::EndDisabled();
      context.probe.MarkLastItem("characterlab.rig.action.derive");
      AeEditor::Widgets::Hint(Strings::RIG_CLIP_DERIVE_HINT);
    }
    if (action_.empty()) {
      return;
    }
    if (ImGui::Button(Strings::RIG_REMOVE_ACTION)) {
      problem_.clear();
      (void)document.RemoveAction(action_, problem_);
      return;
    }
    context.probe.MarkLastItem("characterlab.rig.action.remove");

    // Las vistas de la acción: dibujada, espejo de otra, sustituta o sin pose. La del escenario se cambia aquí.
    std::snprintf(line, sizeof(line), Strings::RIG_VIEWS, action_.c_str());
    ImGui::SeparatorText(line);
    for (const CharacterView view : VIEWS) {
      const std::string label = ViewText(view) + ": " + ViewState(rig, action_, view);
      if (ImGui::Selectable(label.c_str(), view == view_)) {
        view_ = view;
        frame_ = 0;
      }
      context.probe.MarkLastItem("characterlab.rig.view." + ViewText(view));
    }
    const std::string view = ViewText(view_);
    if (rig.Pose(action_, view_) == nullptr) {
      // Dibujar la vista: empieza con lo que se veía en ella (el espejo reflejado) o con otra vista dibujada.
      if (ImGui::Button(Strings::RIG_AUTHOR_VIEW)) {
        problem_.clear();
        const CharacterClip2D *clip = bench.Clip(rig.actions.at(action_));
        const RigFallback *fallback = rig.FallbackOf(action_, view_);
        if (clip == nullptr) {
          std::snprintf(line, sizeof(line), Strings::RIG_NO_CLIP, rig.actions.at(action_).c_str());
          problem_ = line;
        } else {
          (void)document.AuthorView(action_, view_, clip->frames, fallback != nullptr ? std::optional<CharacterView>(fallback->from) : std::nullopt, problem_,
                                    fallback != nullptr && fallback->mirror);
          frame_ = 0;
        }
      }
      context.probe.MarkLastItem("characterlab.rig.view.author");
    } else {
      if (ImGui::Button(Strings::RIG_REMOVE_VIEW)) {
        (void)document.RemoveView(action_, view_);
      }
      context.probe.MarkLastItem("characterlab.rig.view.remove");
    }
    // Alternativas de la vista, para todas las acciones: el espejo de su pareja o usar otra vista (04 §4).
    const CharacterView pair = MirrorCharacterView(view_);
    if (pair != view_) {
      std::snprintf(line, sizeof(line), Strings::RIG_MIRROR_OF, ViewText(pair).c_str());
      if (ImGui::Button(line)) {
        problem_.clear();
        (void)document.SetFallback(view_, pair, true, problem_);
      }
      context.probe.MarkLastItem("characterlab.rig.view.mirror");
      ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(110.f * context.scale);
    if (ImGui::BeginCombo("##rig-use", Strings::RIG_USE_VIEW)) {
      for (const CharacterView from : VIEWS) {
        if (from == view_) {
          continue;
        }
        if (ImGui::Selectable(ViewText(from).c_str())) {
          problem_.clear();
          (void)document.SetFallback(view_, from, false, problem_);
        }
        context.probe.MarkLastItem("characterlab.rig.view.use." + ViewText(from));
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.rig.view.use");
    if (std::ranges::any_of(rig.fallbacks, [&](const RigFallback &fallback) { return fallback.view == view_; })) {
      ImGui::SameLine();
      if (ImGui::Button(Strings::RIG_REMOVE_FALLBACK)) {
        (void)document.RemoveFallback(view_);
      }
      context.probe.MarkLastItem("characterlab.rig.view.unfallback");
    }
  }

  void RigPanel::Joints(AeEditor::PanelContext &context, Workbench &bench, RigDocument &document) {
    const RigDraft &rig = document.Rig();
    char line[256];
    AeEditor::Widgets::Hint(Strings::RIG_JOINTS_HINT);
    const std::vector<RigViolation> outside = RigViolations(rig);
    const RigFrames *frames = action_.empty() ? nullptr : rig.Pose(action_, view_);
    for (std::size_t j = 0; j < rig.joints.size(); ++j) {
      const RigJoint &joint = rig.joints[j];
      ImGui::PushID(static_cast<int>(j));
      std::snprintf(line, sizeof(line), Strings::RIG_JOINT_LINE, joint.socket.c_str(), joint.from.c_str(), joint.to.c_str());
      const bool open = ImGui::TreeNodeEx(line, ImGuiTreeNodeFlags_DefaultOpen);
      context.probe.MarkLastItem("characterlab.rig.joint." + std::to_string(j));
      if (open) {
        // Cuánto se dobla ahora, en el cuadro del escenario.
        if (frames != nullptr && frame_ < static_cast<int>(frames->size()) && rig.Admits(joint, action_)) {
          const std::optional<double> bend = JointBend(rig, joint, (*frames)[static_cast<std::size_t>(frame_)]);
          if (bend) {
            std::snprintf(line, sizeof(line), Strings::RIG_BEND, *bend);
            ImGui::TextUnformatted(line);
          } else {
            AeEditor::Widgets::Warning(Strings::RIG_DEGENERATE);
          }
        }
        // El rango de cada vista dibujada: escribirlo es un paso.
        for (const CharacterView view : VIEWS) {
          if (std::ranges::none_of(rig.poses, [view](const auto &action) { return !action.second[static_cast<std::size_t>(view)].empty(); })) {
            continue; // una vista reflejada o sustituta sigue los límites de la suya
          }
          const std::string name = ViewText(view);
          const std::optional<std::array<double, 2>> &range = joint.limits[static_cast<std::size_t>(view)];
          // Grados enteros, como los escriben los catálogos: el mínimo y el máximo, cada uno en su campo.
          int bounds[2] = {range ? static_cast<int>(std::lround((*range)[0])) : -180, range ? static_cast<int>(std::lround((*range)[1])) : 180};
          std::snprintf(line, sizeof(line), Strings::RIG_RANGE, name.c_str());
          ImGui::PushID(name.c_str());
          ImGui::TextUnformatted(line);
          for (int side = 0; side < 2; ++side) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(56.f * context.scale);
            const bool changed = ImGui::InputInt(side == 0 ? "##min" : "##max", &bounds[side], 0, 0);
            if (ImGui::IsItemActivated()) {
              document.Begin(Strings::STEP_JOINT_LIMITS); // de tomar el campo a soltarlo, un solo paso
            }
            if (changed) {
              problem_.clear();
              (void)document.SetLimits(j, view, std::array<double, 2>{static_cast<double>(bounds[0]), static_cast<double>(bounds[1])}, problem_);
            }
            if (ImGui::IsItemDeactivated()) {
              document.End();
            }
            context.probe.MarkLastItem("characterlab.rig.joint." + std::to_string(j) + ".range." + name + (side == 0 ? ".min" : ".max"));
          }
          ImGui::PopID();
          if (range) {
            ImGui::SameLine();
            if (ImGui::SmallButton((std::string(Strings::RIG_FREE) + "##" + name).c_str())) {
              (void)document.SetLimits(j, view, std::nullopt, problem_);
            }
            context.probe.MarkLastItem("characterlab.rig.joint." + std::to_string(j) + ".free." + name);
          } else {
            ImGui::SameLine();
            AeEditor::Widgets::Hint(Strings::RIG_UNLIMITED);
          }
        }
        if (ImGui::SmallButton(Strings::RIG_REMOVE_JOINT)) {
          (void)document.RemoveJoint(j);
          ImGui::TreePop();
          ImGui::PopID();
          break; // la lista cambió
        }
        context.probe.MarkLastItem("characterlab.rig.joint." + std::to_string(j) + ".remove");
        ImGui::TreePop();
      }
      ImGui::PopID();
    }
    // Una articulación nueva en el socket elegido, hacia uno de sus hijos.
    ImGui::SeparatorText(Strings::RIG_NEW_JOINT);
    const std::optional<std::size_t> index = socket_.empty() ? std::nullopt : rig.SocketIndex(socket_);
    if (!index || rig.sockets[*index].parent.empty() || rig.Children(socket_).empty()) {
      AeEditor::Widgets::Hint(Strings::RIG_JOINT_NEEDS);
    } else {
      std::snprintf(line, sizeof(line), Strings::RIG_JOINT_AT, socket_.c_str(), rig.sockets[*index].parent.c_str());
      ImGui::TextWrapped("%s", line);
      const std::vector<std::string> children = rig.Children(socket_);
      if (std::ranges::find(children, jointChild_) == children.end()) {
        jointChild_ = children.front();
      }
      ImGui::SetNextItemWidth(140.f * context.scale);
      if (ImGui::BeginCombo(Strings::RIG_JOINT_TOWARD, jointChild_.c_str())) {
        for (const std::string &child : children) {
          if (ImGui::Selectable(child.c_str(), child == jointChild_)) {
            jointChild_ = child;
          }
          context.probe.MarkLastItem("characterlab.rig.joint.child." + child);
        }
        ImGui::EndCombo();
      }
      context.probe.MarkLastItem("characterlab.rig.joint.child");
      ImGui::SameLine();
      if (ImGui::Button(Strings::RIG_ADD_JOINT)) {
        problem_.clear();
        (void)document.AddJoint(socket_, jointChild_, problem_);
      }
      context.probe.MarkLastItem("characterlab.rig.joint.add");
    }
    // Los cuadros fuera de rango, como los dirá la validación (R46).
    ImGui::SeparatorText(Strings::RIG_OUTSIDE_TITLE);
    if (outside.empty()) {
      AeEditor::Widgets::Hint(Strings::RIG_ALL_INSIDE);
    }
    for (std::size_t i = 0; i < std::min(outside.size(), SHOWN_PROBLEMS); ++i) {
      const RigViolation &violation = outside[i];
      if (violation.bend) {
        std::snprintf(line, sizeof(line), Strings::RIG_OUTSIDE, violation.action.c_str(), ViewText(violation.view).c_str(), static_cast<int>(violation.frame) + 1,
                      rig.joints[violation.joint].socket.c_str(), *violation.bend);
      } else {
        std::snprintf(line, sizeof(line), Strings::RIG_OUTSIDE_DEGENERATE, violation.action.c_str(), ViewText(violation.view).c_str(), static_cast<int>(violation.frame) + 1,
                      rig.joints[violation.joint].socket.c_str());
      }
      WrappedBullet(line);
    }
    context.probe.MarkLastItem("characterlab.rig.outside");
    if (outside.size() > SHOWN_PROBLEMS) {
      ImGui::Text(Strings::MORE_PROBLEMS, static_cast<int>(outside.size() - SHOWN_PROBLEMS));
    }
    // Las uniones que el borrador abre en las piezas publicadas (04 §18, 5D.3): los sockets desalineados, antes de validar.
    ImGui::SeparatorText(Strings::RIG_UNIONS_TITLE);
    const std::vector<OpenUnion> &open = Unions(bench, document);
    if (open.empty()) {
      AeEditor::Widgets::Hint(Strings::RIG_UNIONS_OK);
    }
    for (std::size_t i = 0; i < std::min(open.size(), SHOWN_PROBLEMS); ++i) {
      const OpenUnion &found = open[i];
      std::snprintf(line, sizeof(line), Strings::RIG_UNION_OPEN, found.action.c_str(), ViewText(found.view).c_str(), static_cast<int>(found.frame) + 1, found.part.c_str(),
                    found.fragment.c_str(), found.gap, found.socket.c_str());
      WrappedBullet(line);
      if (i == 0) {
        context.probe.MarkLastItem("characterlab.rig.unions.open");
      }
    }
    if (open.size() > SHOWN_PROBLEMS) {
      ImGui::Text(Strings::MORE_PROBLEMS, static_cast<int>(open.size() - SHOWN_PROBLEMS));
    }
  }

  void RigPanel::Publishing(AeEditor::PanelContext &context, Workbench &bench) {
    char line[512];
    // Validar: el rig va a un catálogo candidato fuera de Content/ y el Character System lo lee entero, con las definiciones que lo usan.
    if (ImGui::Button(Strings::RIG_VALIDATE)) {
      (void)bench.CheckRig();
    }
    context.probe.MarkLastItem("characterlab.rig.validate");
    const RigCheck &check = bench.RigChecked();
    if (bench.RigCheckCurrent()) {
      if (check.catalog) {
        AeEditor::Widgets::Hint(Strings::RIG_VALID);
        context.probe.MarkLastItem("characterlab.rig.valid");
      } else {
        AeEditor::Widgets::Error(Strings::RIG_INVALID);
        context.probe.MarkLastItem("characterlab.rig.invalid");
        ProblemList(check.problems);
      }
    } else if (check.catalog || !check.problems.empty()) {
      AeEditor::Widgets::Hint(Strings::RIG_STALE);
    }

    // Publicar: una versión nueva del catálogo con el rig; un rig publicado se sustituye con el mismo ID (04 §12.2).
    ImGui::Separator();
    ImGui::BeginDisabled(plan_.has_value());
    if (ImGui::Button(Strings::RIG_PUBLISH)) {
      publishProblems_.clear();
      publishMessage_.clear();
      plan_ = bench.PlanRigPublish(publishProblems_);
      scrollToPlan_ = true;
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.publish");
    if (plan_) {
      std::snprintf(line, sizeof(line), Strings::RIG_PLAN, plan_->rig.c_str(), plan_->to.catalogId.c_str(), plan_->to.catalogVersion.c_str(),
                    plan_->patch ? "PATCH" : "MINOR", plan_->from.catalogVersion.c_str());
      ImGui::TextWrapped("%s", line);
      context.probe.MarkLastItem("characterlab.rig.plan");
      if (plan_->rigEdit) {
        WrappedBullet(Strings::RIG_PLAN_EDIT);
      }
      if (!plan_->added.empty()) {
        std::snprintf(line, sizeof(line), Strings::RIG_ADDED, Join(plan_->added).c_str());
        WrappedBullet(line);
      }
      // Los clips y las piezas que cambian con él (5E.2).
      for (const std::string &note : plan_->notes) {
        std::snprintf(line, sizeof(line), Strings::RIG_PLAN_NOTE, note.c_str());
        WrappedBullet(line);
      }
      std::snprintf(line, sizeof(line), Strings::RIG_USERS, Join(plan_->users).c_str());
      WrappedBullet(line);
      ImGui::TextWrapped(Strings::PUBLISH_FILES, static_cast<int>(plan_->created.size()), static_cast<int>(plan_->copied.size()));
      for (const std::string &version : plan_->skipped) {
        std::snprintf(line, sizeof(line), Strings::PUBLISH_SKIPPED, version.c_str());
        AeEditor::Widgets::Hint(line);
      }
      if (plan_->resumed) {
        ImGui::TextWrapped(Strings::PUBLISH_RESUMED, plan_->to.catalogVersion.c_str());
      }
      ImGui::TextWrapped(Strings::PUBLISH_DESCRIPTOR, plan_->project.c_str());
      if (ImGui::Button(Strings::PUBLISH_CONFIRM)) {
        const AeProject::Catalog *generator = lab_->App().View().Catalog();
        if (generator == nullptr) {
          publishResult_ = {};
          publishMessage_ = Strings::PUBLISH_NO_GENERATOR;
        } else {
          publishResult_ = bench.PublishRig(*generator, *plan_);
          if (publishResult_.ok) {
            std::snprintf(line, sizeof(line), Strings::PUBLISHED, plan_->to.catalogId.c_str(), plan_->to.catalogVersion.c_str(), plan_->project.c_str());
            publishMessage_ = line;
          } else {
            publishMessage_ = publishResult_.message;
          }
          lab_->App().View().Refresh(); // el descriptor cambió: el catálogo se vuelve a abrir con la versión nueva
        }
        plan_.reset();
        scrollToPlan_ = true;
      }
      context.probe.MarkLastItem("characterlab.rig.confirm");
      ImGui::SameLine();
      if (ImGui::Button(Strings::CANCEL)) {
        plan_.reset();
      }
      context.probe.MarkLastItem("characterlab.rig.cancel");
    }
    if (!publishProblems_.empty()) {
      AeEditor::Widgets::Error(Strings::PUBLISH_FAILED);
      context.probe.MarkLastItem("characterlab.rig.problems");
      ProblemList(publishProblems_);
    }
    if (!publishMessage_.empty()) {
      if (publishResult_.ok) {
        ImGui::TextWrapped("%s", publishMessage_.c_str());
      } else {
        AeEditor::Widgets::Error(Strings::PUBLISH_FAILED);
        ImGui::TextWrapped("%s", publishMessage_.c_str());
      }
      context.probe.MarkLastItem("characterlab.rig.result");
    }
    if (const RigDocument *document = bench.Rig()) {
      TemplateSave(context, bench, *document);
    }
    if (scrollToPlan_) {
      ImGui::SetScrollHereY(1.f);
      scrollToPlan_ = false;
    }
  }

  void RigPanel::Stage(AeEditor::PanelContext &context, Workbench &bench, RigDocument &document) {
    const RigDraft &rig = document.Rig();
    char line[256];
    if (rig.actions.empty() || action_.empty()) {
      AeEditor::Widgets::Hint(Strings::RIG_NO_ACTION);
      return;
    }
    // Acción, vista y cuadro del escenario.
    ImGui::SetNextItemWidth(130.f * context.scale);
    if (ImGui::BeginCombo(Strings::RIG_STAGE_ACTION, action_.c_str())) {
      for (const auto &[action, clip] : rig.actions) {
        if (ImGui::Selectable(action.c_str(), action == action_)) {
          action_ = action;
          frame_ = 0;
        }
        context.probe.MarkLastItem("characterlab.rig.stage.action." + action);
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.rig.stage.action");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(80.f * context.scale);
    if (ImGui::BeginCombo(Strings::RIG_STAGE_VIEW, ViewText(view_).c_str())) {
      for (const CharacterView view : VIEWS) {
        if (ImGui::Selectable(ViewText(view).c_str(), view == view_)) {
          view_ = view;
          frame_ = 0;
        }
        context.probe.MarkLastItem("characterlab.rig.stage.view." + ViewText(view));
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.rig.stage.view");

    // La pose del cuadro: la propia, o la de su alternativa, que se ve y no se edita.
    const RigFrames *own = rig.Pose(action_, view_);
    const RigFallback *fallback = own == nullptr ? rig.FallbackOf(action_, view_) : nullptr;
    const RigFrames *source = own != nullptr ? own : (fallback != nullptr ? rig.Pose(action_, fallback->from) : nullptr);
    const bool mirrored = own == nullptr && fallback != nullptr && fallback->mirror;
    const int frames = source != nullptr ? static_cast<int>(source->size()) : 0;
    frame_ = frames > 0 ? std::clamp(frame_, 0, frames - 1) : 0;
    const CharacterClip2D *clip = bench.Clip(rig.actions.contains(action_) ? rig.actions.at(action_) : std::string());
    // Cuadro anterior, siguiente y reproducir, en su fila: con el panel estrecho no quedan tapados detrás de los desplegables.
    ImGui::BeginDisabled(frames < 2);
    if (ImGui::ArrowButton("##rig-prev", ImGuiDir_Left)) {
      frame_ = (frame_ + frames - 1) % frames;
    }
    context.probe.MarkLastItem("characterlab.rig.stage.prev");
    ImGui::SameLine();
    if (ImGui::ArrowButton("##rig-next", ImGuiDir_Right)) {
      frame_ = (frame_ + 1) % frames;
    }
    context.probe.MarkLastItem("characterlab.rig.stage.next");
    ImGui::SameLine();
    if (ImGui::Button(playing_ ? Strings::PREVIEW_PAUSE : Strings::PREVIEW_PLAY)) {
      playing_ = !playing_;
      // Una reproducción única que ya terminó vuelve a empezar.
      if (playing_ && clip != nullptr && !clip->loop && frame_ >= frames - 1) {
        frame_ = 0;
      }
    }
    context.probe.MarkLastItem("characterlab.rig.stage.play");
    if (playing_) {
      context.probe.MarkLastItem("characterlab.rig.stage.playing"); // el mismo botón, mientras reproduce
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    std::snprintf(line, sizeof(line), Strings::RIG_FRAME, frames > 0 ? frame_ + 1 : 0, frames);
    ImGui::TextUnformatted(line);
    context.probe.MarkLastItem("characterlab.rig.stage.frame");
    context.probe.MarkLastItem("characterlab.rig.stage.frame." + std::to_string(frames > 0 ? frame_ + 1 : 0)); // qué cuadro enseña, para las pruebas
    // Reproducir con el reloj del runtime (04 §13.1): el animador de un actor del juego, con la frecuencia, el modo y las marcas del clip.
    if (playing_ && frames > 1 && !dragging_ && clip != nullptr) {
      if (!player_.Started() || player_.Clip() != *clip || playerFrame_ != frame_) {
        // Desde el cuadro del escenario: el reloj vuelve a empezar y avanza hasta él.
        if (player_.Start(*clip) && frame_ > 0) {
          (void)player_.Advance((static_cast<float>(frame_) + 0.001f) / clip->fps);
        }
        emitted_.clear();
      } else {
        const SampledStep step = player_.Advance(ImGui::GetIO().DeltaTime);
        frame_ = std::clamp(step.frame, 0, frames - 1);
        emitted_.insert(emitted_.end(), step.marks.begin(), step.marks.end());
        if (emitted_.size() > SHOWN_MARKS) {
          emitted_.erase(emitted_.begin(), emitted_.end() - static_cast<std::ptrdiff_t>(SHOWN_MARKS));
        }
        if (step.finished) {
          playing_ = false;
        }
      }
      playerFrame_ = frame_;
    } else if (frames < 2 || clip == nullptr) {
      playing_ = false;
    }
    ImGui::BeginDisabled(own == nullptr || frames < 2);
    if (ImGui::Button(Strings::RIG_COPY_PREVIOUS)) {
      (void)document.CopyFrame(action_, view_, static_cast<std::size_t>((frame_ + frames - 1) % frames), static_cast<std::size_t>(frame_));
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.stage.copy");
    ImGui::SameLine();
    ImGui::Checkbox(Strings::RIG_WITH_CHILDREN, &children_);
    context.probe.MarkLastItem("characterlab.rig.stage.children");
    ImGui::SameLine();
    ImGui::Checkbox(Strings::RIG_ONION, &onion_);
    context.probe.MarkLastItem("characterlab.rig.stage.onion");
    // Las piezas publicadas sobre el rig en edición (5D.3, 04 §12.2), compuestas por el motor con el candidato de la última validación.
    ImGui::Checkbox(Strings::RIG_SHOW_PIECES, &pieces_);
    context.probe.MarkLastItem("characterlab.rig.stage.pieces");
    const bool composed = pieces_ && source != nullptr && Pieces(bench, rig);
    if (!pieces_ && actor_) {
      DropActor();
    }
    if (pieces_ && piecesUsers_.size() > 1) {
      ImGui::SameLine();
      ImGui::SetNextItemWidth(140.f * context.scale);
      if (ImGui::BeginCombo(Strings::RIG_PIECES_OF, piecesDefinition_.c_str())) {
        for (const std::string &definition : piecesUsers_) {
          if (ImGui::Selectable(definition.c_str(), definition == piecesDefinition_)) {
            piecesDefinition_ = definition;
          }
          context.probe.MarkLastItem("characterlab.rig.stage.pieces.definition." + definition);
        }
        ImGui::EndCombo();
      }
      context.probe.MarkLastItem("characterlab.rig.stage.pieces.definition");
    }
    const bool stale = pieces_ && !bench.RigCheckCurrent();
    if (stale) {
      ImGui::SameLine();
      if (ImGui::SmallButton(Strings::RIG_PIECES_VALIDATE)) {
        (void)bench.CheckRig();
      }
      context.probe.MarkLastItem("characterlab.rig.stage.pieces.validate");
    }
    ImGui::SameLine();
    ImGui::RadioButton(Strings::ZOOM_FIT, &zoom_, 0);
    context.probe.MarkLastItem("characterlab.rig.stage.zoom_fit");
    for (const int zoom : FIXED_ZOOMS) {
      char label[32];
      std::snprintf(label, sizeof(label), Strings::ZOOM, zoom);
      ImGui::SameLine();
      ImGui::RadioButton(label, &zoom_, zoom);
    }
    if (source == nullptr) {
      std::snprintf(line, sizeof(line), Strings::RIG_NO_POSE, ViewText(view_).c_str(), action_.c_str());
      AeEditor::Widgets::Hint(line);
      return;
    }
    // La pista o el aviso del arrastre, en un hueco de alto fijo: si el aviso empujara el lienzo, el socket se separaría del ratón a mitad de arrastre.
    ImGui::BeginChild("##rig-stage-note", ImVec2(0.f, ImGui::GetTextLineHeightWithSpacing() * 2.f), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    if (!stageProblem_.empty()) {
      AeEditor::Widgets::Warning(stageProblem_);
      context.probe.MarkLastItem("characterlab.rig.stage.problem");
    } else if (pieces_ && !composed) {
      // Por qué no se ven las piezas: falta validar, el rig no valida o ninguna definición lo usa todavía.
      AeEditor::Widgets::Hint(stale ? Strings::RIG_PIECES_STALE : (!bench.RigChecked().catalog ? Strings::RIG_PIECES_INVALID : Strings::RIG_PIECES_NONE));
      context.probe.MarkLastItem("characterlab.rig.stage.pieces.note");
    } else if (own == nullptr) {
      std::snprintf(line, sizeof(line), Strings::RIG_SHOWS_FALLBACK, ViewText(view_).c_str(), action_.c_str(), ViewState(rig, action_, view_).c_str());
      AeEditor::Widgets::Hint(line);
    } else {
      AeEditor::Widgets::Hint(Strings::RIG_DRAG_HINT);
    }
    ImGui::EndChild();

    // El lienzo común con los pies en su raíz (04 §4), a un zoom entero que deja ver la línea de estado de debajo.
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float below = ImGui::GetTextLineHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    const int width = std::max(1, rig.canvas.x);
    const int height = std::max(1, rig.canvas.y);
    const int zoom = zoom_ > 0 ? zoom_
                               : std::clamp(static_cast<int>(std::floor(std::min(room.x / static_cast<float>(width), (room.y - below) / static_cast<float>(height)))), 1,
                                            MAX_STAGE_ZOOM);
    const float scale = static_cast<float>(zoom);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size(static_cast<float>(width) * scale, static_cast<float>(height) * scale);
    ImGui::InvisibleButton("##rig-stage-input", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    context.probe.MarkLastItem("characterlab.rig.stage");
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList &draw = *ImGui::GetWindowDrawList();
    const auto screen = [&](CharacterPoint point) {
      return ImVec2(origin.x + (static_cast<float>(point.x) + 0.5f) * scale, origin.y + (static_cast<float>(point.y) + 0.5f) * scale);
    };
    draw.AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(56, 56, 60, 255));
    if (zoom >= 4) {
      for (int x = 8; x < width; x += 8) {
        draw.AddLine(ImVec2(origin.x + static_cast<float>(x) * scale, origin.y), ImVec2(origin.x + static_cast<float>(x) * scale, origin.y + size.y), IM_COL32(255, 255, 255, 18));
      }
      for (int y = 8; y < height; y += 8) {
        draw.AddLine(ImVec2(origin.x, origin.y + static_cast<float>(y) * scale), ImVec2(origin.x + size.x, origin.y + static_cast<float>(y) * scale), IM_COL32(255, 255, 255, 18));
      }
    }
    draw.AddRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(120, 120, 128, 255));
    if (composed) {
      // El actor compuesto por el motor, bajo los huesos: la imagen ocupa el lienzo y no participa en el ratón.
      const ImVec2 after = ImGui::GetCursorScreenPos();
      ImGui::SetCursorScreenPos(origin);
      ImGui::Image(target_, sf::Vector2f(size.x, size.y));
      ImGui::SetCursorScreenPos(after);
      context.probe.Mark("characterlab.rig.stage.composed", origin, ImVec2(origin.x + size.x, origin.y + size.y));
    }
    const ImVec2 feet = screen(rig.root);
    const float arm = std::max(3.f, scale * 2.f);
    draw.AddLine(ImVec2(feet.x - arm, feet.y), ImVec2(feet.x + arm, feet.y), IM_COL32(255, 60, 200, 255), 1.5f);
    draw.AddLine(ImVec2(feet.x, feet.y - arm), ImVec2(feet.x, feet.y + arm), IM_COL32(255, 60, 200, 255), 1.5f);

    // Los puntos de un cuadro, reflejados sobre el lienzo si la vista es el espejo de otra.
    const auto pointsOf = [&](std::size_t frame) {
      std::vector<CharacterPoint> points = (*source)[frame];
      if (mirrored) {
        for (CharacterPoint &point : points) {
          point.x = rig.canvas.x - point.x;
        }
      }
      return points;
    };
    const std::vector<CharacterPoint> points = pointsOf(static_cast<std::size_t>(frame_));
    const auto bones = [&](const std::vector<CharacterPoint> &at, ImU32 color, float thickness, const std::set<std::string> *hot) {
      for (std::size_t s = 0; s < rig.sockets.size() && s < at.size(); ++s) {
        const std::optional<std::size_t> parent = rig.SocketIndex(rig.sockets[s].parent);
        if (parent && *parent < at.size()) {
          const bool red = hot != nullptr && (hot->contains(rig.sockets[s].id) || hot->contains(rig.sockets[*parent].id + ">" + rig.sockets[s].id));
          draw.AddLine(screen(at[*parent]), screen(at[s]), red ? IM_COL32(255, 70, 70, 255) : color, thickness);
        }
      }
    };
    if (onion_ && frames > 1) {
      bones(pointsOf(static_cast<std::size_t>((frame_ + frames - 1) % frames)), IM_COL32(170, 170, 255, 70), 1.f, nullptr);
    }
    // Los huesos de una articulación fuera de su rango en este cuadro, en rojo (R46).
    std::set<std::string> hot;
    if (own != nullptr) {
      for (const RigViolation &violation : RigViolations(rig)) {
        if (violation.action == action_ && violation.view == view_ && violation.frame == static_cast<std::size_t>(frame_)) {
          const RigJoint &joint = rig.joints[violation.joint];
          hot.insert(joint.from + ">" + joint.socket);
          hot.insert(joint.socket + ">" + joint.to);
        }
      }
    }
    bones(points, own != nullptr ? IM_COL32(235, 235, 235, 255) : IM_COL32(160, 160, 170, 255), std::max(1.f, scale * 0.5f), &hot);
    const float radius = std::max(2.5f, scale * 0.9f);
    for (std::size_t s = 0; s < rig.sockets.size() && s < points.size(); ++s) {
      const ImVec2 at = screen(points[s]);
      const bool chosen = rig.sockets[s].id == socket_;
      draw.AddCircleFilled(at, chosen ? radius * 1.5f : radius, chosen ? IM_COL32(255, 210, 0, 255) : IM_COL32(0, 220, 255, 230));
      if (zoom >= 3) {
        draw.AddText(ImVec2(at.x + radius + 2.f, at.y - ImGui::GetTextLineHeight() * 0.5f), IM_COL32(230, 230, 230, 200), rig.sockets[s].id.c_str());
      }
      context.probe.Mark("characterlab.rig.stage.socket." + rig.sockets[s].id, ImVec2(at.x - radius, at.y - radius), ImVec2(at.x + radius, at.y + radius));
    }
    // Las uniones abiertas de este cuadro (04 §18): del extremo del dibujo al socket que debía tocar, en rojo.
    if (own != nullptr) {
      for (const OpenUnion &open : Unions(bench, document)) {
        if (open.action != action_ || open.view != view_ || open.frame != static_cast<std::size_t>(frame_)) {
          continue;
        }
        const ImVec2 end = screen(open.end);
        const ImVec2 target = screen(open.target);
        draw.AddLine(end, target, IM_COL32(255, 70, 70, 255), std::max(1.5f, scale * 0.4f));
        draw.AddRectFilled(ImVec2(end.x - radius, end.y - radius), ImVec2(end.x + radius, end.y + radius), IM_COL32(255, 70, 70, 255));
        draw.AddCircle(target, radius * 2.f, IM_COL32(255, 70, 70, 255), 0, 2.f);
        context.probe.Mark("characterlab.rig.stage.union." + open.socket, ImVec2(target.x - radius, target.y - radius), ImVec2(target.x + radius, target.y + radius));
      }
    }

    // Arrastrar un socket: tomarlo es elegirlo; moverlo respeta los rangos; soltarlo cierra el paso; el botón derecho lo cancela.
    const ImGuiIO &io = ImGui::GetIO();
    const CharacterPoint pixel{static_cast<int>(std::floor((io.MousePos.x - origin.x) / scale)), static_cast<int>(std::floor((io.MousePos.y - origin.y) / scale))};
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !dragging_) {
      float best = PICK_RADIUS * PICK_RADIUS + radius * radius;
      std::optional<std::string> picked;
      for (std::size_t s = 0; s < rig.sockets.size() && s < points.size(); ++s) {
        const ImVec2 at = screen(points[s]);
        const float dx = at.x - io.MousePos.x;
        const float dy = at.y - io.MousePos.y;
        if (dx * dx + dy * dy <= best) {
          best = dx * dx + dy * dy;
          picked = rig.sockets[s].id;
        }
      }
      if (picked) {
        socket_ = *picked;
        rename_.clear();
        jointChild_.clear();
        if (own != nullptr) {
          stageProblem_.clear();
          playing_ = false;
          document.Begin(Strings::STEP_MOVE_SOCKET);
          dragging_ = *picked;
        }
      }
    }
    if (dragging_) {
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        document.Rollback();
        dragging_.reset();
      } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        document.End();
        dragging_.reset();
      } else if (io.MouseDelta.x != 0.f || io.MouseDelta.y != 0.f) {
        std::string why;
        if (document.MoveSocket(action_, view_, static_cast<std::size_t>(frame_), *dragging_, pixel, children_, &why)) {
          stageProblem_.clear();
        } else if (!why.empty()) {
          stageProblem_ = why; // se queda donde estaba: el último punto dentro del rango
        }
      }
    }
    // Debajo, el píxel bajo el puntero o, si no, dónde está el socket elegido.
    const std::optional<std::size_t> chosen = socket_.empty() ? std::nullopt : rig.SocketIndex(socket_);
    if (hovered) {
      std::snprintf(line, sizeof(line), Strings::RIG_HOVER, pixel.x, pixel.y);
      ImGui::TextUnformatted(line);
    } else if (chosen && *chosen < points.size()) {
      std::snprintf(line, sizeof(line), Strings::RIG_AT, socket_.c_str(), points[*chosen].x, points[*chosen].y);
      ImGui::TextUnformatted(line);
    }
    context.probe.MarkLastItem("characterlab.rig.stage.status");
  }
} // namespace AeCharacterLab
