#include "Editor/EditorApp.h"
#include "Editor/GameView.h"
#include "Editor/Levels/LevelEditor.h"
#include "Editor/Panels/GamePanel.h"
#include "Editor/Panels/LevelPanels.h"
#include "Editor/Strings.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"
#include "Scene/Document/DocumentScene.h"

#include <imgui-SFML.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <string_view>

namespace AeEditor {
  namespace {
    using Levels::Handle;
    using Levels::Tool;

    constexpr float GIZMO_LENGTH = 70.f; // largo de los manipuladores, en píxeles a escala 1
    constexpr float GRAB = 6.f; // distancia a la que se agarra un manipulador
    constexpr float HANDLE = 6.f; // medio lado del asa de un objeto sin imagen ni caja
    constexpr float WHEEL_STEP = 1.15f; // zoom por cada paso de la rueda
    constexpr float MIN_GRID_PIXELS = 8.f; // la rejilla se aclara a pasos dobles antes de quedar más densa que esto
    constexpr int MAX_GRID_LINES = 600; // por eje: una rejilla absurda no congela el editor
    const sf::Color BACKGROUND(38, 38, 44); // lo que no cubre el nivel: no es parte del juego

    constexpr ImU32 GRID_COLOR = IM_COL32(255, 255, 255, 22);
    constexpr ImU32 AXIS_COLOR = IM_COL32(255, 255, 255, 70);
    constexpr ImU32 CAMERA_COLOR = IM_COL32(110, 200, 255, 220);
    constexpr ImU32 CAMERA_DIM = IM_COL32(110, 200, 255, 110);
    constexpr ImU32 POINT_COLOR = IM_COL32(220, 220, 235, 200);
    constexpr ImU32 SELECTED_COLOR = IM_COL32(255, 205, 80, 230);
    constexpr ImU32 PRIMARY_COLOR = IM_COL32(255, 150, 40, 255);
    constexpr ImU32 COLLIDER_COLOR = IM_COL32(120, 230, 140, 200); // caja sólida
    constexpr ImU32 TRIGGER_COLOR = IM_COL32(255, 90, 90, 235); // caja disparadora: rojo, que no usa la selección, y un relleno, porque no bloquea
    constexpr ImU32 TRIGGER_FILL = IM_COL32(255, 90, 90, 45);
    constexpr ImU32 MARKER_COLOR = IM_COL32(235, 110, 235, 235); // marcador: su punto o su caja, con su tipo escrito al lado
    constexpr ImU32 X_COLOR = IM_COL32(235, 85, 80, 255);
    constexpr ImU32 Y_COLOR = IM_COL32(110, 210, 95, 255);
    constexpr ImU32 RING_COLOR = IM_COL32(95, 155, 245, 255);
    constexpr ImU32 HOT_COLOR = IM_COL32(255, 235, 90, 255);
    constexpr ImU32 BOX_FILL = IM_COL32(90, 150, 255, 40);
    constexpr ImU32 BOX_EDGE = IM_COL32(120, 175, 255, 200);

    ImVec2 Add(ImVec2 a, sf::Vector2f b) { return ImVec2(a.x + b.x, a.y + b.y); }

    void Arrow(ImDrawList &draw, ImVec2 from, ImVec2 to, ImU32 color, float thickness) {
      draw.AddLine(from, to, color, thickness);
      const float dx = to.x - from.x;
      const float dy = to.y - from.y;
      const float length = std::sqrt(dx * dx + dy * dy);
      if (length < 1.f) {
        return;
      }
      const ImVec2 unit(dx / length, dy / length);
      const float head = thickness * 5.f;
      draw.AddTriangleFilled(to, ImVec2(to.x - unit.x * head - unit.y * head * 0.5f, to.y - unit.y * head + unit.x * head * 0.5f),
                             ImVec2(to.x - unit.x * head + unit.y * head * 0.5f, to.y - unit.y * head - unit.x * head * 0.5f), color);
    }

    // El rectángulo de la cámara primaria si se puede tocar: su capa se ve y no está bloqueada.
    std::optional<sf::FloatRect> EditableCamera(Levels::LevelEditor &editor) {
      const DocumentWorld &still = editor.Still();
      const DocumentWorld::Instance *camera = still.PrimaryCamera();
      if (!camera) {
        return std::nullopt;
      }
      const SceneDocument::Layer *layer = still.Document().FindLayer(camera->object.layer);
      if (!layer || !layer->visible || layer->locked) {
        return std::nullopt;
      }
      return Levels::CameraRect(*camera);
    }
  } // namespace

  void DrawLevelImage(Levels::LevelEditor &editor, sf::RenderTarget &target, const sf::View &view) {
    // El dibujo del motor, el mismo del juego: lo del editor va encima, en la lista de Dear ImGui, nunca en esta imagen.
    target.clear(BACKGROUND);
    target.setView(view);
    // Una textura ausente no detiene nada: en su lugar se ve el sustituto, y Problemas dice cuál falta.
    const auto texture = [&editor](const DocumentWorld::Instance &instance) -> const sf::Texture * {
      const auto *sprite = instance.object.Find<SceneDocument::Sprite>();
      if (!sprite) {
        return nullptr;
      }
      const sf::Texture *image = editor.Texture(sprite->texture);
      return image ? image : &editor.Placeholder(sprite->texture);
    };
    DocumentScene::DrawWorld(editor.Still(), texture, nullptr, target);
  }

  const PanelInfo &LevelViewPanel::Info() const {
    // En el centro, como la vista de juego, y a todo el panel: la imagen no lleva márgenes.
    static const PanelInfo info{LEVEL_VIEW_PANEL, Strings::PANEL_LEVEL_VIEW, DockSlot::Center, WorkspaceBit(Workspace::Levels), ImVec2(320.f, 240.f), true, true};
    return info;
  }

  void LevelViewPanel::Draw(PanelContext &context) {
    Levels::LevelEditor &editor = *editor_;
    editor.Update();
    const ImGuiStyle &style = ImGui::GetStyle();
    // El panel no tiene márgenes: la barra se separa del borde a mano, desde donde empieza el contenido (bajo las pestañas).
    const ImVec2 start = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(start.x + style.WindowPadding.x, start.y + style.FramePadding.y));
    DrawToolbar(context);
    ImGui::SetCursorPosX(start.x);
    if (editor.Playing()) {
      if (editor.App().IsPanelOpen(GAME_PANEL)) {
        ImGui::Indent(style.WindowPadding.x);
        Widgets::Hint(Strings::LEVELS_GAME_ELSEWHERE);
        ImGui::Unindent(style.WindowPadding.x);
      } else {
        DrawGameView(editor.App(), context.probe); // una vista a la vez: jugando, la del juego
      }
      return;
    }
    if (!editor.Session().IsOpen()) {
      ImGui::Indent(style.WindowPadding.x);
      Widgets::Hint(Strings::LEVELS_NO_LEVEL);
      ImGui::Unindent(style.WindowPadding.x);
      return;
    }
    DrawCanvas(context);
  }

  void LevelViewPanel::DrawToolbar(PanelContext &context) {
    Levels::LevelEditor &editor = *editor_;
    const bool open = editor.Session().IsOpen();
    ImGui::BeginDisabled(editor.Playing() || !open);
    const auto tool = [&](const char *label, Tool which, const char *probe) {
      WrapFor(label);
      const bool active = editor.tool == which;
      if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
      }
      if (ImGui::Button(label)) {
        editor.tool = which;
      }
      if (active) {
        ImGui::PopStyleColor();
      }
      context.probe.MarkLastItem(probe);
      ImGui::SameLine();
    };
    tool(Strings::VIEW_SELECT, Tool::Select, "level.tool.select");
    tool(Strings::VIEW_MOVE, Tool::Move, "level.tool.move");
    tool(Strings::VIEW_ROTATE, Tool::Rotate, "level.tool.rotate");
    tool(Strings::VIEW_SCALE, Tool::Scale, "level.tool.scale");
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    // Las casillas miden su texto y el cuadro: se reserva el cuadro con un texto algo más largo.
    WrapFor((std::string(Strings::VIEW_GRID) + "  ").c_str());
    ImGui::Checkbox(Strings::VIEW_GRID, &editor.showGrid);
    context.probe.MarkLastItem("level.grid");
    ImGui::SameLine();
    WrapFor((std::string(Strings::VIEW_SNAP) + "  ").c_str());
    ImGui::Checkbox(Strings::VIEW_SNAP, &editor.snap);
    context.probe.MarkLastItem("level.snap");
    ImGui::SameLine();
    WrapFor(Strings::VIEW_FRAME);
    if (ImGui::Button(Strings::VIEW_FRAME)) {
      editor.FrameAgain();
    }
    context.probe.MarkLastItem("level.frame");
    ImGui::SameLine();
    const Levels::LevelEdit *edit = open ? &editor.Session().Edit() : nullptr;
    WrapFor(Strings::VIEW_UNDO);
    ImGui::BeginDisabled(!edit || !edit->CanUndo());
    if (ImGui::Button(Strings::VIEW_UNDO)) {
      (void)editor.Session().Edit().Undo();
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("level.undo");
    ImGui::SameLine();
    WrapFor(Strings::VIEW_REDO);
    ImGui::BeginDisabled(!edit || !edit->CanRedo());
    if (ImGui::Button(Strings::VIEW_REDO)) {
      (void)editor.Session().Edit().Redo();
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("level.redo");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    WrapFor(editor.Playing() ? Strings::LEVELS_STOP : Strings::LEVELS_PLAY);
    if (editor.Playing()) {
      if (ImGui::Button(Strings::LEVELS_STOP)) {
        editor.Stop();
      }
      context.probe.MarkLastItem("level.stop");
    } else {
      const std::string blocker = editor.PlayBlocker();
      ImGui::BeginDisabled(!blocker.empty());
      if (ImGui::Button(Strings::LEVELS_PLAY)) {
        (void)editor.Play();
      }
      ImGui::EndDisabled();
      context.probe.MarkLastItem("level.play");
      if (!blocker.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", blocker.c_str());
      }
    }
    if (open) {
      ImGui::SameLine();
      const Levels::LevelSession &session = editor.Session();
      ImGui::TextDisabled("%s%s", session.Level().c_str(), session.Dirty() ? " *" : "");
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", Strings::VIEW_HELP);
      }
    }
  }

  void LevelViewPanel::DrawCanvas(PanelContext &context) {
    Levels::LevelEditor &editor = *editor_;
    Levels::LevelEdit &edit = editor.Session().Edit();
    scale_ = context.scale;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    // Píxeles enteros: la textura mide lo mismo que el hueco y se ve 1:1.
    const sf::Vector2f size(std::max(1.f, std::floor(available.x)), std::max(1.f, std::floor(available.y)));
    if (editor.NeedsFraming()) {
      editor.camera = Levels::FrameLevel(edit.Document(), size, editor.DesignSize());
      editor.Framed();
    }
    const sf::Vector2u pixels(static_cast<unsigned>(size.x), static_cast<unsigned>(size.y));
    if (texture_.getSize() != pixels && !texture_.resize(pixels)) {
      return; // sin textura no hay nada que enseñar este frame
    }
    DrawLevelImage(editor, texture_, editor.camera.View(size));
    texture_.display();
    ImGui::Image(texture_, size);
    ImGui::SetCursorScreenPos(origin);
    ImGui::InvisibleButton("##level-canvas", ImVec2(size.x, size.y),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    context.probe.MarkLastItem("level.view");
    const bool hovered = ImGui::IsItemHovered();

    const ImGuiIO &io = ImGui::GetIO();
    const sf::Vector2f mouse(io.MousePos.x - origin.x, io.MousePos.y - origin.y);
    mouse_ = mouse;
    canvasSize_ = size;
    if (ImGui::BeginDragDropTarget()) {
      AcceptDrop(mouse, size);
      ImGui::EndDragDropTarget();
    }
    if (hovered && io.MouseWheel != 0.f) {
      editor.camera.ZoomAt(mouse, size, std::pow(WHEEL_STEP, io.MouseWheel));
    }
    if (hovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) || ImGui::IsMouseClicked(ImGuiMouseButton_Right))) {
      panning_ = true;
    }
    if (panning_) {
      if (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
        editor.camera.Pan({io.MouseDelta.x, io.MouseDelta.y}, size);
      } else {
        panning_ = false;
      }
    }
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      Press(mouse, size, io.KeyCtrl, io.KeyShift, context.scale);
    }
    if (manipulation_ || boxing_ || cameraDrag_) {
      if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        Drag(mouse, editor.snap != io.KeyAlt); // Alt invierte el ajuste mientras se arrastra
      } else {
        Release(mouse, size);
      }
    }
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
      LevelShortcuts(editor);
      if (!io.WantTextInput) {
        if (ImGui::Shortcut(ImGuiKey_Q)) {
          editor.tool = Tool::Select;
        }
        if (ImGui::Shortcut(ImGuiKey_W)) {
          editor.tool = Tool::Move;
        }
        if (ImGui::Shortcut(ImGuiKey_E)) {
          editor.tool = Tool::Rotate;
        }
        if (ImGui::Shortcut(ImGuiKey_R)) {
          editor.tool = Tool::Scale;
        }
        if (ImGui::Shortcut(ImGuiKey_F)) {
          editor.FrameAgain();
        }
        if (ImGui::Shortcut(ImGuiKey_Escape)) {
          if ((manipulation_ && dragging_) || (cameraDrag_ && cameraDrag_->moved)) {
            edit.CancelPreview(); // el arrastre a medias vuelve atrás
          } else {
            edit.ClearSelection();
          }
          manipulation_.reset();
          cameraDrag_.reset();
          dragging_ = false;
          boxing_ = false;
        }
      }
    }

    ImDrawList &draw = *ImGui::GetWindowDrawList();
    draw.PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);
    DrawOverlay(draw, origin, size, context.scale);
    draw.PopClipRect();
  }

  void LevelViewPanel::AcceptDrop(sf::Vector2f mouse, sf::Vector2f size) {
    Levels::LevelEditor &editor = *editor_;
    const sf::Vector2f world = editor.camera.ToWorld(mouse, size);
    // Se aplica después del dibujo, como las órdenes de los demás paneles.
    if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload(TEXTURE_PAYLOAD)) {
      const std::string asset(static_cast<const char *>(payload->Data), static_cast<std::size_t>(payload->DataSize));
      constexpr std::string_view FOLDER = "Textures/"; // la ruta de la imagen es relativa a esa carpeta de Content/
      if (asset.starts_with(FOLDER)) {
        const std::string texture = asset.substr(FOLDER.size());
        editor.App().Defer([&editor, texture, world] { (void)editor.DropTexture(texture, {world.x, world.y}); });
      }
    }
    if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload(PREFAB_PAYLOAD)) {
      const std::string name(static_cast<const char *>(payload->Data), static_cast<std::size_t>(payload->DataSize));
      editor.App().Defer([&editor, name, world] { (void)editor.PlacePrefab(name, {world.x, world.y}); });
    }
  }

  void LevelViewPanel::Press(sf::Vector2f mouse, sf::Vector2f size, bool ctrl, bool shift, float scale) {
    Levels::LevelEditor &editor = *editor_;
    Levels::LevelEdit &edit = editor.Session().Edit();
    const SceneDocument &document = edit.Document();
    // Primero los manipuladores de lo elegido, que se dibujan encima de todo.
    if (edit.Primary() != 0 && editor.tool != Tool::Select) {
      const Levels::Gizmo gizmo = Levels::GizmoFor(document, edit.Primary(), editor.camera, size, GIZMO_LENGTH * scale);
      if (const Handle handle = Levels::HandleAt(editor.tool, gizmo, mouse, GRAB * scale); handle != Handle::None) {
        manipulation_.emplace(document, edit.SelectedRoots(), edit.Primary(), editor.tool, handle, editor.camera, size, mouse);
        dragging_ = false;
        return;
      }
    }
    // Después, las esquinas de la cámara primaria: cambian lo que verá el juego.
    if (const std::optional<sf::FloatRect> rect = EditableCamera(editor)) {
      if (Levels::CameraCornerAt(*rect, editor.camera, size, mouse, GRAB * scale) >= 0) {
        cameraDrag_ = CameraDrag{editor.Still().PrimaryCamera()->Id(), *rect, mouse, false};
        return;
      }
    }
    const int picked = Levels::Pick(editor.Still(), editor.Sizes(), editor.camera, size, mouse, {1.f, HANDLE * scale});
    if (picked != 0) {
      if (ctrl) {
        edit.ToggleSelection(picked); // Ctrl solo cambia la selección
        return;
      }
      if (shift || edit.IsSelected(picked)) {
        edit.AddToSelection(picked); // sigue lo elegido y este pasa a ser el principal
      } else {
        edit.Select({picked});
      }
      // Arrastrar lo que se acaba de pulsar lo mueve, con la herramienta que sea.
      manipulation_.emplace(edit.Document(), edit.SelectedRoots(), picked, editor.tool, Handle::Free, editor.camera, size, mouse);
      dragging_ = false;
      return;
    }
    boxing_ = true;
    boxAdds_ = ctrl || shift;
    boxStart_ = mouse;
  }

  void LevelViewPanel::Drag(sf::Vector2f mouse, bool snap) {
    Levels::LevelEdit &edit = editor_->Session().Edit();
    if (cameraDrag_) {
      if (!cameraDrag_->moved) {
        const sf::Vector2f moved = mouse - cameraDrag_->pressed;
        if (std::sqrt(moved.x * moved.x + moved.y * moved.y) < Levels::DRAG_THRESHOLD) {
          return;
        }
        edit.BeginPreview();
        cameraDrag_->moved = true;
      }
      const SceneDocument::Vector resized =
          Levels::CameraSizeAt(cameraDrag_->start, editor_->camera.ToWorld(mouse, canvasSize_), snap, edit.Document().grid);
      const int id = cameraDrag_->id;
      (void)edit.Preview([id, resized](SceneDocument &document, std::string &) {
        SceneDocument::Object *object = document.Find(id);
        SceneDocument::Camera *camera = object ? object->Find<SceneDocument::Camera>() : nullptr;
        if (!camera) {
          return false;
        }
        camera->size = resized;
        return true;
      });
      return;
    }
    if (boxing_ || !manipulation_) {
      return; // el recuadro se dibuja con la posición del ratón de este frame
    }
    if (!dragging_) {
      if (!manipulation_->Dragged(mouse)) {
        return; // todavía es un clic
      }
      edit.BeginPreview();
      dragging_ = true;
    }
    const auto transforms = manipulation_->At(mouse, snap);
    (void)edit.Preview([&transforms](SceneDocument &document, std::string &) {
      for (const auto &[id, transform] : transforms) {
        if (SceneDocument::Object *object = document.Find(id)) {
          object->transform = transform;
        }
      }
      return true;
    });
  }

  void LevelViewPanel::Release(sf::Vector2f mouse, sf::Vector2f size) {
    Levels::LevelEditor &editor = *editor_;
    Levels::LevelEdit &edit = editor.Session().Edit();
    if (cameraDrag_) {
      if (cameraDrag_->moved) {
        editor.Report(edit.CommitPreview("Resize camera"));
      }
      cameraDrag_.reset();
      return;
    }
    if (boxing_) {
      boxing_ = false;
      const sf::Vector2f extent = mouse - boxStart_;
      if (std::fabs(extent.x) < Levels::DRAG_THRESHOLD && std::fabs(extent.y) < Levels::DRAG_THRESHOLD) {
        if (!boxAdds_) {
          edit.ClearSelection(); // un clic en el vacío
        }
        return;
      }
      const std::vector<int> picked = Levels::PickBox(editor.Still(), editor.Sizes(), editor.camera, size, sf::FloatRect(boxStart_, extent), {1.f, HANDLE * scale_});
      if (boxAdds_) {
        for (const int id : picked) {
          edit.AddToSelection(id);
        }
      } else {
        edit.Select(picked);
      }
      return;
    }
    if (manipulation_ && dragging_) {
      const Handle handle = manipulation_->GetHandle();
      const bool scaling = handle == Handle::Uniform || (manipulation_->GetTool() == Tool::Scale && (handle == Handle::AxisX || handle == Handle::AxisY));
      editor.Report(edit.CommitPreview(handle == Handle::Ring ? "Rotate" : scaling ? "Scale" : "Move"));
    }
    manipulation_.reset();
    dragging_ = false;
  }

  void LevelViewPanel::DrawOverlay(ImDrawList &draw, ImVec2 origin, sf::Vector2f size, float scale) {
    Levels::LevelEditor &editor = *editor_;
    const Levels::LevelEdit &edit = editor.Session().Edit();
    const SceneDocument &document = edit.Document();
    const Levels::ViewCamera &camera = editor.camera;
    const auto screen = [&](sf::Vector2f world) { return Add(origin, camera.ToScreen(world, size)); };

    if (editor.showGrid) {
      // A pasos de la rejilla del nivel; lejos, a pasos dobles para que no se vuelva una mancha.
      float stepX = static_cast<float>(document.grid[0]);
      float stepY = static_cast<float>(document.grid[1]);
      while (stepX * camera.zoom < MIN_GRID_PIXELS * scale) {
        stepX *= 2.f;
      }
      while (stepY * camera.zoom < MIN_GRID_PIXELS * scale) {
        stepY *= 2.f;
      }
      const sf::Vector2f low = camera.ToWorld({0.f, 0.f}, size);
      const sf::Vector2f high = camera.ToWorld(size, size);
      int lines = 0;
      for (float x = std::floor(low.x / stepX) * stepX; x <= high.x && lines < MAX_GRID_LINES; x += stepX, ++lines) {
        draw.AddLine(screen({x, low.y}), screen({x, high.y}), std::fabs(x) < stepX * 0.5f ? AXIS_COLOR : GRID_COLOR);
      }
      lines = 0;
      for (float y = std::floor(low.y / stepY) * stepY; y <= high.y && lines < MAX_GRID_LINES; y += stepY, ++lines) {
        draw.AddLine(screen({low.x, y}), screen({high.x, y}), std::fabs(y) < stepY * 0.5f ? AXIS_COLOR : GRID_COLOR);
      }
    }

    const DocumentWorld &still = editor.Still();
    const Levels::TextureSize sizes = editor.Sizes();
    for (const DocumentWorld::Instance *instance : still.DrawOrder()) {
      // Las cajas, los marcadores y el marco de cada cámara (lo que verá el juego con ella), de los objetos de las capas visibles.
      for (const Levels::Outline &outline : Levels::OutlinesOf(*instance)) {
        const ImVec2 a = screen(outline.corners[0]);
        const ImVec2 b = screen(outline.corners[1]);
        const ImVec2 c = screen(outline.corners[2]);
        const ImVec2 d = screen(outline.corners[3]);
        switch (outline.kind) {
        case Levels::Outline::Kind::Solid:
          draw.AddQuad(a, b, c, d, COLLIDER_COLOR, 1.f);
          break;
        case Levels::Outline::Kind::Trigger:
          draw.AddQuadFilled(a, b, c, d, TRIGGER_FILL);
          draw.AddQuad(a, b, c, d, TRIGGER_COLOR, 1.5f);
          break;
        case Levels::Outline::Kind::MarkerBox:
          draw.AddQuad(a, b, c, d, MARKER_COLOR, 1.5f);
          draw.AddText(ImVec2(a.x + 3.f, a.y + 2.f), MARKER_COLOR, outline.label.c_str());
          break;
        case Levels::Outline::Kind::MarkerPoint: {
          const float arm = HANDLE * scale + 3.f;
          draw.AddLine(ImVec2(a.x - arm, a.y), ImVec2(a.x + arm, a.y), MARKER_COLOR, 1.5f);
          draw.AddLine(ImVec2(a.x, a.y - arm), ImVec2(a.x, a.y + arm), MARKER_COLOR, 1.5f);
          draw.AddText(ImVec2(a.x + arm + 2.f, a.y - arm - 2.f), MARKER_COLOR, outline.label.c_str());
          break;
        }
        case Levels::Outline::Kind::Camera:
        case Levels::Outline::Kind::PrimaryCamera: {
          const ImU32 color = outline.kind == Levels::Outline::Kind::PrimaryCamera ? CAMERA_COLOR : CAMERA_DIM;
          draw.AddQuad(a, b, c, d, color, 1.5f);
          draw.AddText(ImVec2(a.x + 4.f, a.y + 2.f), color, Strings::VIEW_CAMERA);
          break;
        }
        }
      }
      // Lo que no tiene imagen ni caja se ve como un rombo, que es también por donde se elige.
      const Levels::Shape shape = Levels::ShapeOf(*instance, sizes);
      if (!shape.area) {
        const ImVec2 at = screen(shape.corners[0]);
        const float half = HANDLE * scale;
        draw.AddQuad(ImVec2(at.x, at.y - half), ImVec2(at.x + half, at.y), ImVec2(at.x, at.y + half), ImVec2(at.x - half, at.y), POINT_COLOR, 1.5f);
      }
    }

    for (const int id : edit.Selection()) {
      const DocumentWorld::Instance *instance = still.Find(id);
      if (!instance) {
        continue;
      }
      const ImU32 color = id == edit.Primary() ? PRIMARY_COLOR : SELECTED_COLOR;
      const Levels::Shape shape = Levels::ShapeOf(*instance, sizes);
      if (shape.area) {
        draw.AddQuad(screen(shape.corners[0]), screen(shape.corners[1]), screen(shape.corners[2]), screen(shape.corners[3]), color, 2.f);
      } else {
        const ImVec2 at = screen(shape.corners[0]);
        const float half = HANDLE * scale + 2.f;
        draw.AddRect(ImVec2(at.x - half, at.y - half), ImVec2(at.x + half, at.y + half), color, 0.f, 0, 2.f);
      }
    }

    // Las esquinas de la cámara primaria se arrastran para cambiar lo que verá el juego.
    if (const std::optional<sf::FloatRect> rect = EditableCamera(editor)) {
      const int hot = cameraDrag_ ? -2 : Levels::CameraCornerAt(*rect, camera, size, mouse_, GRAB * scale);
      const std::array<sf::Vector2f, 4> corners{rect->position, sf::Vector2f(rect->position.x + rect->size.x, rect->position.y), rect->position + rect->size,
                                                sf::Vector2f(rect->position.x, rect->position.y + rect->size.y)};
      const float half = GRAB * scale * 0.8f;
      for (std::size_t i = 0; i < corners.size(); ++i) {
        const ImVec2 at = screen(corners[i]);
        const ImU32 color = cameraDrag_ || hot == static_cast<int>(i) ? HOT_COLOR : CAMERA_COLOR;
        draw.AddRectFilled(ImVec2(at.x - half, at.y - half), ImVec2(at.x + half, at.y + half), color);
      }
    }

    if (edit.Primary() != 0 && editor.tool != Tool::Select && document.Find(edit.Primary())) {
      const Levels::Gizmo gizmo = Levels::GizmoFor(document, edit.Primary(), camera, size, GIZMO_LENGTH * scale);
      const Handle hot = manipulation_ ? manipulation_->GetHandle() : Levels::HandleAt(editor.tool, gizmo, mouse_, GRAB * scale);
      const ImVec2 pivot = Add(origin, gizmo.pivot);
      const float thickness = 2.f * scale;
      const float half = GRAB * scale;
      const auto square = [&](ImVec2 at, ImU32 color) { draw.AddRectFilled(ImVec2(at.x - half, at.y - half), ImVec2(at.x + half, at.y + half), color); };
      switch (editor.tool) {
      case Tool::Move:
        Arrow(draw, pivot, ImVec2(pivot.x + gizmo.length, pivot.y), hot == Handle::AxisX ? HOT_COLOR : X_COLOR, thickness);
        Arrow(draw, pivot, ImVec2(pivot.x, pivot.y + gizmo.length), hot == Handle::AxisY ? HOT_COLOR : Y_COLOR, thickness);
        square(pivot, hot == Handle::Free ? HOT_COLOR : IM_COL32(255, 255, 255, 150));
        break;
      case Tool::Rotate:
        draw.AddCircle(pivot, gizmo.length, hot == Handle::Ring ? HOT_COLOR : RING_COLOR, 64, thickness);
        break;
      case Tool::Scale: {
        const float angle = gizmo.angle * std::numbers::pi_v<float> / 180.f;
        const ImVec2 tipX(pivot.x + std::cos(angle) * gizmo.length, pivot.y + std::sin(angle) * gizmo.length);
        const ImVec2 tipY(pivot.x - std::sin(angle) * gizmo.length, pivot.y + std::cos(angle) * gizmo.length);
        draw.AddLine(pivot, tipX, X_COLOR, thickness);
        draw.AddLine(pivot, tipY, Y_COLOR, thickness);
        square(tipX, hot == Handle::AxisX ? HOT_COLOR : X_COLOR);
        square(tipY, hot == Handle::AxisY ? HOT_COLOR : Y_COLOR);
        square(pivot, hot == Handle::Uniform ? HOT_COLOR : IM_COL32(255, 255, 255, 150));
        break;
      }
      case Tool::Select:
        break;
      }
    }

    if (boxing_) {
      const ImVec2 from = Add(origin, boxStart_);
      const ImVec2 to = Add(origin, mouse_);
      draw.AddRectFilled(ImVec2(std::min(from.x, to.x), std::min(from.y, to.y)), ImVec2(std::max(from.x, to.x), std::max(from.y, to.y)), BOX_FILL);
      draw.AddRect(ImVec2(std::min(from.x, to.x), std::min(from.y, to.y)), ImVec2(std::max(from.x, to.x), std::max(from.y, to.y)), BOX_EDGE);
    }
  }
} // namespace AeEditor
