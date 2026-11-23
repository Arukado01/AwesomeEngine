#include "CharacterLab/Strings.h"
#include "CharacterLab/Workspace.h"
#include "Panels.h"

#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <imgui-SFML.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace AeCharacterLab {
  namespace {
    constexpr std::array<int, 10> ZOOMS = {1, 2, 3, 4, 6, 8, 12, 16, 24, 32}; // pasos enteros de la rueda y los botones (04 §9.1: 1×–32×)
    constexpr float CHECKER = 16.f; // lado de los cuadros del fondo transparente, en píxeles de pantalla
    constexpr ImU32 LIGHT = IM_COL32(204, 204, 204, 255);
    constexpr ImU32 DARK = IM_COL32(153, 153, 153, 255);
    constexpr int GRID_FROM_ZOOM = 8; // por debajo, la cuadrícula de píxel taparía el dibujo

    struct ToolButton {
      Tool tool;
      const char *label;
      const char *key;
      const char *probe;
    };

    constexpr ToolButton TOOL_BUTTONS[] = {
        {Tool::Pencil, Strings::TOOL_PENCIL, "B", "pencil"},     {Tool::Eraser, Strings::TOOL_ERASER, "E", "eraser"},
        {Tool::Fill, Strings::TOOL_FILL, "G", "fill"},           {Tool::Line, Strings::TOOL_LINE, "L", "line"},
        {Tool::Rectangle, Strings::TOOL_RECTANGLE, "U", "rectangle"}, {Tool::Ellipse, Strings::TOOL_ELLIPSE, "O", "ellipse"},
        {Tool::Picker, Strings::TOOL_PICKER, "I", "picker"},     {Tool::SelectRectangle, Strings::TOOL_SELECT, "M", "select"},
        {Tool::SelectLasso, Strings::TOOL_LASSO, "Q", "lasso"},  {Tool::Move, Strings::TOOL_MOVE, "V", "move"}};

    struct TransformItem {
      Transform transform;
      const char *label;
      const char *probe;
    };

    constexpr TransformItem TRANSFORMS[] = {{Transform::RotateRight, Strings::ROTATE_RIGHT, "rotate_right"},
                                            {Transform::RotateLeft, Strings::ROTATE_LEFT, "rotate_left"},
                                            {Transform::RotateHalf, Strings::ROTATE_HALF, "rotate_half"},
                                            {Transform::FlipHorizontal, Strings::FLIP_HORIZONTAL, "flip_horizontal"},
                                            {Transform::FlipVertical, Strings::FLIP_VERTICAL, "flip_vertical"},
                                            {Transform::ScaleDouble, Strings::SCALE_DOUBLE, "scale_double"},
                                            {Transform::ScaleTriple, Strings::SCALE_TRIPLE, "scale_triple"},
                                            {Transform::ScaleHalf, Strings::SCALE_HALF, "scale_half"}};

    int NextZoom(int zoom, int direction) {
      if (direction > 0) {
        for (const int step : ZOOMS) {
          if (step > zoom) {
            return step;
          }
        }
        return ZOOMS.back();
      }
      for (auto step = ZOOMS.rbegin(); step != ZOOMS.rend(); ++step) {
        if (*step < zoom) {
          return *step;
        }
      }
      return ZOOMS.front();
    }

    // Fondo a cuadros bajo el dibujo, solo en la parte visible; los cuadros se alinean con la esquina del lienzo.
    void Checkerboard(ImDrawList &draw, ImVec2 min, ImVec2 max, ImVec2 clipMin, ImVec2 clipMax) {
      const ImVec2 from(std::max(min.x, clipMin.x), std::max(min.y, clipMin.y));
      const ImVec2 to(std::min(max.x, clipMax.x), std::min(max.y, clipMax.y));
      if (from.x >= to.x || from.y >= to.y) {
        return;
      }
      draw.AddRectFilled(from, to, LIGHT);
      const int firstColumn = static_cast<int>(std::floor((from.x - min.x) / CHECKER));
      const int firstRow = static_cast<int>(std::floor((from.y - min.y) / CHECKER));
      for (int row = firstRow; min.y + static_cast<float>(row) * CHECKER < to.y; ++row) {
        for (int column = firstColumn; min.x + static_cast<float>(column) * CHECKER < to.x; ++column) {
          if ((row + column) % 2 != 0) {
            const ImVec2 a(std::max(min.x + static_cast<float>(column) * CHECKER, from.x), std::max(min.y + static_cast<float>(row) * CHECKER, from.y));
            const ImVec2 b(std::min(min.x + static_cast<float>(column + 1) * CHECKER, to.x), std::min(min.y + static_cast<float>(row + 1) * CHECKER, to.y));
            draw.AddRectFilled(a, b, DARK);
          }
        }
      }
    }

    // Un botón que solo hace algo si se puede, con su marca para las pruebas.
    bool Action(AeEditor::PanelContext &context, const char *label, const char *probe, bool enabled) {
      ImGui::BeginDisabled(!enabled);
      const bool pressed = ImGui::Button(label);
      ImGui::EndDisabled();
      context.probe.MarkLastItem(probe);
      return pressed && enabled;
    }
  } // namespace

  const AeEditor::PanelInfo &CanvasPanel::Info() const {
    static const AeEditor::PanelInfo info{CANVAS_PANEL, Strings::PANEL_CANVAS, AeEditor::DockSlot::Center,
                                          AeEditor::WorkspaceBit(AeEditor::Workspace::Characters), ImVec2(320.f, 240.f)};
    return info;
  }

  void CanvasPanel::Draw(AeEditor::PanelContext &context) {
    Workbench &bench = lab_->Update();
    DrawingDocument *document = bench.Document();
    if (document == nullptr) {
      shownSerial_.reset();
      zoom_ = 0;
      AeEditor::Widgets::Hint(Strings::NO_DRAWING);
      return;
    }
    Painter &painter = lab_->Tools();
    if (shownSerial_ != bench.DocumentSerial()) {
      zoom_ = 0; // otro dibujo: se ajusta al panel
    }
    HistoryShortcuts(*document, painter);
    EditShortcuts(*document, painter);
    Toolbar(context, *document, painter, bench);
    Canvas(context, *document, painter, bench);
  }

  void CanvasPanel::Toolbar(AeEditor::PanelContext &context, DrawingDocument &document, Painter &painter, Workbench &) {
    // Herramientas, con la actual resaltada y su tecla en la ayuda emergente.
    for (const ToolButton &button : TOOL_BUTTONS) {
      const bool current = painter.Current() == button.tool;
      if (current) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
      }
      if (ImGui::Button(button.label)) {
        painter.Use(button.tool, &document);
      }
      if (current) {
        ImGui::PopStyleColor();
      }
      context.probe.MarkLastItem(std::string("characterlab.tool.") + button.probe);
      ImGui::SetItemTooltip(Strings::TOOL_HINT, button.label, button.key);
      ImGui::SameLine();
    }
    ImGui::NewLine();

    // Opciones de la herramienta y espejo del dibujo.
    const Tool tool = painter.Current();
    if (tool == Tool::Pencil || tool == Tool::Eraser) {
      int brush = painter.Brush();
      ImGui::SetNextItemWidth(110.f * context.scale);
      if (ImGui::SliderInt(Strings::BRUSH_LABEL, &brush, 1, MAX_BRUSH, Strings::BRUSH_SIZE)) {
        painter.SetBrush(brush);
      }
      context.probe.MarkLastItem("characterlab.brush");
      ImGui::SameLine();
    }
    if (tool == Tool::Rectangle || tool == Tool::Ellipse) {
      bool filled = painter.Filled();
      if (ImGui::Checkbox(Strings::FILLED, &filled)) {
        painter.SetFilled(filled);
      }
      context.probe.MarkLastItem("characterlab.filled");
      ImGui::SameLine();
    }
    // Espejo: cada casilla es un paso; antes se asienta lo que flota, para no meter el cambio en la transacción de un levantamiento.
    Symmetry mirror = document.Mirror();
    if (ImGui::Checkbox(Strings::MIRROR_HORIZONTAL, &mirror.horizontal)) {
      lab_->Settle();
      (void)document.SetSymmetry(mirror);
    }
    context.probe.MarkLastItem("characterlab.mirror.horizontal");
    if (mirror.horizontal) {
      AxisField(context, document, true);
    }
    ImGui::SameLine();
    mirror = document.Mirror();
    if (ImGui::Checkbox(Strings::MIRROR_VERTICAL, &mirror.vertical)) {
      lab_->Settle();
      (void)document.SetSymmetry(mirror);
    }
    context.probe.MarkLastItem("characterlab.mirror.vertical");
    if (mirror.vertical) {
      AxisField(context, document, false);
    }

    // Zoom y rejillas.
    const auto zoomAroundCenter = [&](int next) {
      if (zoom_ > 0 && next != zoom_) {
        panX_ = panX_ * static_cast<float>(next) / static_cast<float>(zoom_); // el centro del panel se queda donde estaba
        panY_ = panY_ * static_cast<float>(next) / static_cast<float>(zoom_);
        zoom_ = next;
      }
    };
    if (ImGui::Button(Strings::ZOOM_OUT)) {
      zoomAroundCenter(NextZoom(zoom_, -1));
    }
    context.probe.MarkLastItem("characterlab.zoom.out");
    ImGui::SameLine();
    if (ImGui::Button(Strings::ZOOM_IN)) {
      zoomAroundCenter(NextZoom(zoom_, 1));
    }
    context.probe.MarkLastItem("characterlab.zoom.in");
    ImGui::SameLine();
    if (ImGui::Button(Strings::ZOOM_FIT)) {
      zoom_ = 0;
    }
    context.probe.MarkLastItem("characterlab.zoom.fit");
    ImGui::SameLine();
    ImGui::TextDisabled(Strings::ZOOM, std::max(zoom_, 1));
    ImGui::SameLine();
    ImGui::Checkbox(Strings::GRID, &grid_);
    context.probe.MarkLastItem("characterlab.grid");
    ImGui::SameLine();
    ImGui::Checkbox(Strings::GRID8, &grid8_);
    context.probe.MarkLastItem("characterlab.grid8");

    // Deshacer y rehacer: con algo a medias, deshacer primero lo cancela.
    if (Action(context, Strings::UNDO, "characterlab.undo", painter.Busy() || document.CanUndo())) {
      if (painter.Busy()) {
        painter.Cancel(document);
      } else {
        document.Undo();
      }
    }
    if (document.CanUndo() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip(Strings::UNDO_STEP, document.UndoLabel().c_str());
    }
    ImGui::SameLine();
    if (Action(context, Strings::REDO, "characterlab.redo", !painter.Busy() && document.CanRedo())) {
      document.Redo();
    }
    if (document.CanRedo() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip(Strings::REDO_STEP, document.RedoLabel().c_str());
    }

    // Selección y portapapeles.
    const bool selected = painter.CurrentSelection().has_value();
    const bool floating = painter.CurrentFloating().has_value();
    ImGui::SameLine();
    if (Action(context, Strings::SELECTION_ALL, "characterlab.select.all", true)) {
      (void)painter.SelectAll(document);
    }
    ImGui::SameLine();
    if (Action(context, Strings::SELECTION_NONE, "characterlab.select.none", selected || floating)) {
      painter.Deselect(document);
    }
    ImGui::SameLine();
    if (Action(context, Strings::COPY, "characterlab.copy", selected || floating)) {
      (void)painter.Copy(document);
    }
    ImGui::SameLine();
    if (Action(context, Strings::CUT, "characterlab.cut", (selected || floating) && document.CanPaint())) {
      (void)painter.Cut(document);
    }
    ImGui::SameLine();
    if (Action(context, Strings::PASTE, "characterlab.paste", painter.HasClipboard() && document.CanPaint())) {
      (void)painter.Paste(document);
    }
    ImGui::SameLine();
    if (Action(context, Strings::DUPLICATE, "characterlab.duplicate", selected && !floating && document.CanPaint())) {
      (void)painter.Duplicate(document);
    }
    ImGui::SameLine();
    if (Action(context, Strings::DELETE_SELECTION, "characterlab.delete", (selected || floating) && document.CanPaint())) {
      (void)painter.Delete(document);
    }
    ImGui::SameLine();
    if (Action(context, Strings::COMMIT, "characterlab.commit", floating)) {
      (void)painter.Commit(document);
    }
    ImGui::SameLine();
    if (Action(context, Strings::TRANSFORM, "characterlab.transform", document.CanPaint())) {
      ImGui::OpenPopup("##transform");
    }
    if (ImGui::BeginPopup("##transform")) {
      for (const TransformItem &item : TRANSFORMS) {
        if (ImGui::MenuItem(item.label)) {
          (void)painter.TransformSelection(document, item.transform); // sin selección, la capa entera
        }
        context.probe.MarkLastItem(std::string("characterlab.transform.") + item.probe);
      }
      ImGui::EndPopup();
    }

    // Avisos y posición del puntero.
    if (!document.CanPaint()) {
      AeEditor::Widgets::Warning(Strings::LOCKED_HINT);
    } else if (floating) {
      AeEditor::Widgets::Hint(Strings::FLOATING_HINT);
    }
    if (hover_) {
      ImGui::TextDisabled("%d, %d", hover_->x, hover_->y);
    } else {
      ImGui::TextDisabled(" ");
    }
  }

  void CanvasPanel::AxisField(AeEditor::PanelContext &context, DrawingDocument &document, bool horizontal) {
    ImGui::SameLine();
    Symmetry mirror = document.Mirror();
    int &axis2 = horizontal ? mirror.axisX2 : mirror.axisY2;
    float axis = static_cast<float>(axis2) / 2.f;
    ImGui::SetNextItemWidth(110.f * context.scale);
    // Sin EnterReturnsTrue: Dear ImGui no lo admite en un campo numérico y en Debug su comprobación cerraba el editor.
    const bool changed = ImGui::InputFloat(horizontal ? Strings::AXIS_X : Strings::AXIS_Y, &axis, 0.5f, 1.f, "%.1f");
    if (ImGui::IsItemActivated()) {
      lab_->Settle();
      document.Begin(Strings::STEP_SYMMETRY); // de tomar el campo, o pulsar + o -, a soltarlo: un solo paso
    }
    if (changed) {
      axis2 = std::clamp(static_cast<int>(std::lround(axis * 2.f)), 0, 2 * (horizontal ? document.Width() : document.Height()));
      (void)document.SetSymmetry(mirror);
    }
    if (ImGui::IsItemDeactivated()) {
      document.End();
    }
    context.probe.MarkLastItem(horizontal ? "characterlab.mirror.axis_x" : "characterlab.mirror.axis_y");
  }

  void CanvasPanel::Canvas(AeEditor::PanelContext &context, DrawingDocument &document, Painter &painter, Workbench &bench) {
    const ImVec2 size = ImGui::GetContentRegionAvail();
    if (size.x < 8.f || size.y < 8.f) {
      return;
    }
    ImGui::BeginChild("##canvas-area", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoMove);
    const ImVec2 areaMin = ImGui::GetCursorScreenPos();
    const ImVec2 areaMax(areaMin.x + size.x, areaMin.y + size.y);
    const int width = document.Width();
    const int height = document.Height();
    if (zoom_ == 0) {
      zoom_ = std::clamp(std::min(static_cast<int>(size.x) / width, static_cast<int>(size.y) / height), 1, ZOOMS.back()); // el mayor entero que cabe
      panX_ = 0.f;
      panY_ = 0.f;
    }

    // La textura: composición, flotante encima y vista previa de la forma; solo se rehace si algo cambió.
    const sf::Vector2u pixels(static_cast<unsigned>(width), static_cast<unsigned>(height));
    if (shownSerial_ != bench.DocumentSerial() || shownRevision_ != document.Revision() || shownPainter_ != painter.Serial() || texture_.getSize() != pixels) {
      if (texture_.getSize() != pixels && !texture_.resize(pixels)) {
        AeEditor::Widgets::Error("CharacterLab could not create the canvas texture");
        ImGui::EndChild();
        return;
      }
      Bitmap display = document.Composite();
      if (const std::optional<Floating> &floating = painter.CurrentFloating()) {
        for (int y = 0; y < floating->pixels.Height(); ++y) {
          for (int x = 0; x < floating->pixels.Width(); ++x) {
            if (floating->pixels.At(x, y).a > 0) {
              display.Set(floating->origin.x + x, floating->origin.y + y, floating->pixels.At(x, y));
            }
          }
        }
      }
      for (const Point point : painter.Preview()) {
        display.Set(point.x, point.y, painter.PreviewColor());
      }
      texture_.update(display.Bytes());
      shownSerial_ = bench.DocumentSerial();
      shownRevision_ = document.Revision();
      shownPainter_ = painter.Serial();
    }

    const float zoom = static_cast<float>(zoom_);
    const ImVec2 origin(std::floor(areaMin.x + (size.x - static_cast<float>(width) * zoom) * 0.5f + panX_),
                        std::floor(areaMin.y + (size.y - static_cast<float>(height) * zoom) * 0.5f + panY_));
    const ImVec2 canvasMax(origin.x + static_cast<float>(width) * zoom, origin.y + static_cast<float>(height) * zoom);
    const auto screen = [&](float x, float y) { return ImVec2(origin.x + x * zoom, origin.y + y * zoom); };
    ImDrawList &draw = *ImGui::GetWindowDrawList();
    Checkerboard(draw, origin, canvasMax, areaMin, areaMax);
    ImGui::SetCursorScreenPos(origin);
    ImGui::Image(texture_, sf::Vector2f(static_cast<float>(width) * zoom, static_cast<float>(height) * zoom));
    context.probe.MarkLastItem("characterlab.canvas.image");

    // Rejillas: de píxel desde zoom 8 y cada 8 píxeles si se pide, solo en lo visible.
    const int firstX = std::max(0, static_cast<int>(std::floor((areaMin.x - origin.x) / zoom)));
    const int lastX = std::min(width, static_cast<int>(std::ceil((areaMax.x - origin.x) / zoom)));
    const int firstY = std::max(0, static_cast<int>(std::floor((areaMin.y - origin.y) / zoom)));
    const int lastY = std::min(height, static_cast<int>(std::ceil((areaMax.y - origin.y) / zoom)));
    for (int x = firstX; x <= lastX; ++x) {
      const bool major = grid8_ && x % 8 == 0;
      if (major || (grid_ && zoom_ >= GRID_FROM_ZOOM)) {
        draw.AddLine(screen(static_cast<float>(x), static_cast<float>(firstY)), screen(static_cast<float>(x), static_cast<float>(lastY)),
                     major ? IM_COL32(0, 0, 0, 110) : IM_COL32(0, 0, 0, 40));
      }
    }
    for (int y = firstY; y <= lastY; ++y) {
      const bool major = grid8_ && y % 8 == 0;
      if (major || (grid_ && zoom_ >= GRID_FROM_ZOOM)) {
        draw.AddLine(screen(static_cast<float>(firstX), static_cast<float>(y)), screen(static_cast<float>(lastX), static_cast<float>(y)),
                     major ? IM_COL32(0, 0, 0, 110) : IM_COL32(0, 0, 0, 40));
      }
    }

    // Ejes del espejo, selección, flotante y lazo.
    const Symmetry &mirror = document.Mirror();
    if (mirror.horizontal) {
      const float x = static_cast<float>(mirror.axisX2) / 2.f;
      draw.AddLine(screen(x, 0.f), screen(x, static_cast<float>(height)), IM_COL32(0, 160, 255, 200), 1.5f);
    }
    if (mirror.vertical) {
      const float y = static_cast<float>(mirror.axisY2) / 2.f;
      draw.AddLine(screen(0.f, y), screen(static_cast<float>(width), y), IM_COL32(0, 160, 255, 200), 1.5f);
    }
    if (const std::optional<Floating> &floating = painter.CurrentFloating()) {
      draw.AddRect(screen(static_cast<float>(floating->origin.x), static_cast<float>(floating->origin.y)),
                   screen(static_cast<float>(floating->origin.x + floating->pixels.Width()), static_cast<float>(floating->origin.y + floating->pixels.Height())),
                   IM_COL32(255, 200, 0, 255), 0.f, 0, 2.f);
    } else if (const std::optional<Selection> &selection = painter.CurrentSelection()) {
      if (outlineSerial_ != painter.Serial()) {
        outline_ = selection->Outline();
        outlineSerial_ = painter.Serial();
      }
      for (const auto &[from, to] : outline_) {
        const ImVec2 a = screen(static_cast<float>(from.x), static_cast<float>(from.y));
        const ImVec2 b = screen(static_cast<float>(to.x), static_cast<float>(to.y));
        draw.AddLine(a, b, IM_COL32(0, 0, 0, 255), 2.f);
        draw.AddLine(a, b, IM_COL32(255, 255, 255, 255), 1.f);
      }
    }
    const std::vector<Point> &lasso = painter.LassoPath();
    for (std::size_t i = 1; i < lasso.size(); ++i) {
      draw.AddLine(screen(static_cast<float>(lasso[i - 1].x) + 0.5f, static_cast<float>(lasso[i - 1].y) + 0.5f),
                   screen(static_cast<float>(lasso[i].x) + 0.5f, static_cast<float>(lasso[i].y) + 0.5f), IM_COL32(255, 255, 255, 255), 1.5f);
    }

    // Entrada: botón izquierdo y derecho para las herramientas, central para desplazar y rueda para el zoom.
    ImGui::SetCursorScreenPos(areaMin);
    ImGui::InvisibleButton("##canvas-input", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    context.probe.MarkLastItem("characterlab.canvas.area");
    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    const ImGuiIO &io = ImGui::GetIO();
    const Point pixel{static_cast<int>(std::floor((io.MousePos.x - origin.x) / zoom)), static_cast<int>(std::floor((io.MousePos.y - origin.y) / zoom))};
    hover_ = hovered && pixel.x >= 0 && pixel.y >= 0 && pixel.x < width && pixel.y < height ? std::optional<Point>(pixel) : std::nullopt;
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      painter.Press(document, pixel, false);
    } else if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
      painter.Press(document, pixel, true);
    } else if (painter.Pressed()) {
      if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) || ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
        painter.Release(document, pixel);
      } else if (io.MouseDelta.x != 0.f || io.MouseDelta.y != 0.f) {
        painter.Drag(document, pixel);
      }
    }
    if ((hovered || active) && ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.f)) {
      panX_ += io.MouseDelta.x;
      panY_ += io.MouseDelta.y;
    }
    if (hovered && io.MouseWheel != 0.f) {
      const int next = NextZoom(zoom_, io.MouseWheel > 0.f ? 1 : -1);
      if (next != zoom_) {
        // El píxel bajo el puntero se queda bajo el puntero.
        const float px = (io.MousePos.x - origin.x) / zoom;
        const float py = (io.MousePos.y - origin.y) / zoom;
        panX_ = io.MousePos.x - px * static_cast<float>(next) - (areaMin.x + (size.x - static_cast<float>(width * next)) * 0.5f);
        panY_ = io.MousePos.y - py * static_cast<float>(next) - (areaMin.y + (size.y - static_cast<float>(height * next)) * 0.5f);
        zoom_ = next;
      }
    }
    ImGui::EndChild();
  }
} // namespace AeCharacterLab
