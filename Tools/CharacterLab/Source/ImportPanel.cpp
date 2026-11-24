#include "CharacterLab/ImportSheet.h"
#include "CharacterLab/Strings.h"
#include "CharacterLab/Workspace.h"
#include "Panels.h"

#include "Editor/EditorApp.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <imgui.h>
#include <imgui-SFML.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>

namespace AeCharacterLab {
  namespace {
    constexpr float ZOOMS[] = {0.125f, 0.25f, 0.5f, 1.f, 2.f, 3.f, 4.f, 6.f, 8.f, 12.f, 16.f};
    constexpr std::size_t SHOWN_PROBLEMS = 10; // los primeros problemas de la validación; el resto está en la Consola
    constexpr int MAX_GRID_LINES = 20000; // celdas de la rejilla propuesta que se dibujan a la vez

    float NextZoom(float zoom, int step) {
      std::size_t index = 0;
      while (index + 1 < std::size(ZOOMS) && ZOOMS[index] < zoom) {
        ++index;
      }
      const auto next = static_cast<std::ptrdiff_t>(index) + step;
      return ZOOMS[static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(next, 0, static_cast<std::ptrdiff_t>(std::size(ZOOMS)) - 1))];
    }

    std::string Join(const std::vector<std::string> &values) {
      std::string text;
      for (const std::string &value : values) {
        text += (text.empty() ? "" : ", ") + value;
      }
      return text;
    }

    // «a, b ,c» da a, b y c: sin espacios en los extremos ni elementos vacíos.
    std::vector<std::string> SplitList(const std::string &text) {
      std::vector<std::string> values;
      std::size_t start = 0;
      while (start <= text.size()) {
        const std::size_t end = std::min(text.find(',', start), text.size());
        std::string value = text.substr(start, end - start);
        const auto first = value.find_first_not_of(" \t");
        const auto last = value.find_last_not_of(" \t");
        if (first != std::string::npos) {
          values.push_back(value.substr(first, last - first + 1));
        }
        start = end + 1;
      }
      return values;
    }

    const char *RoleLabel(FieldRole role) {
      switch (role) {
      case FieldRole::Frame:
        return Strings::ROLE_FRAME;
      case FieldRole::Action:
        return Strings::ROLE_ACTION;
      case FieldRole::View:
        return Strings::ROLE_VIEW;
      case FieldRole::Variant:
        return Strings::ROLE_VARIANT;
      case FieldRole::Fragment:
        return Strings::ROLE_FRAGMENT;
      case FieldRole::Pick:
        return Strings::ROLE_PICK;
      case FieldRole::Ignore:
        break;
      }
      return Strings::ROLE_IGNORE;
    }

    bool Named(FieldRole role) { return role == FieldRole::Action || role == FieldRole::View || role == FieldRole::Variant || role == FieldRole::Fragment; }

    // El valor común de las celdas elegidas, o «(varios)».
    template <typename Value> std::string Common(const ImportSheet &sheet, const std::vector<std::size_t> &selection, Value value) {
      if (selection.empty()) {
        return {};
      }
      const std::string first = value(sheet.Cells()[selection.front()]);
      for (const std::size_t index : selection) {
        if (value(sheet.Cells()[index]) != first) {
          return Strings::VARIOUS;
        }
      }
      return first.empty() ? std::string(Strings::NO_VALUE) : first;
    }

    // Dos enteros seguidos de un campo, como el origen o la celda de la rejilla, con su mínimo y su máximo.
    bool Pair(const char *label, int &a, int &b, int low, int high) {
      int values[2] = {a, b};
      if (!ImGui::InputInt2(label, values)) {
        return false;
      }
      a = std::clamp(values[0], low, high);
      b = std::clamp(values[1], low, high);
      return true;
    }
  } // namespace

  const AeEditor::PanelInfo &ImportPanel::Info() const {
    static const AeEditor::PanelInfo info{IMPORT_PANEL, Strings::PANEL_IMPORT, AeEditor::DockSlot::Center,
                                          AeEditor::WorkspaceBit(AeEditor::Workspace::Characters), ImVec2(520.f, 320.f)};
    return info;
  }

  std::vector<std::size_t> ImportPanel::Selection() const {
    std::vector<std::size_t> indices;
    for (std::size_t i = 0; i < selected_.size(); ++i) {
      if (selected_[i] != 0) {
        indices.push_back(i);
      }
    }
    return indices;
  }

  void ImportPanel::Refresh(Workbench &bench, ImportSheet &sheet) {
    if (editSerial_ != bench.SheetSerial()) {
      // Otra hoja: vista ajustada, sin selección y con las copias de edición de la nueva.
      editSerial_ = bench.SheetSerial();
      zoom_ = 0.f;
      panX_ = 0.f;
      panY_ = 0.f;
      selected_.clear();
      anchor_.reset();
      dragFrom_.reset();
      grid_ = sheet.Grid();
      cutTab_ = static_cast<int>(sheet.Mode());
      pivotEdit_ = sheet.DefaultPivot();
      variantsText_ = Join(sheet.Part().variants);
      channelsText_ = Join(sheet.Part().channels);
      layoutEdit_ = sheet.Layout();
      valuesText_.clear();
      problem_.clear();
      note_.clear();
      lookRevision_ = ~std::uint64_t{0};
      // La columna de controles, en la que se llama por primera vez, empieza arriba: tras publicar se quedaba en el resultado, y la
      // hoja nueva se abría con sus pestañas fuera de la vista (recorrido de 5B.5).
      ImGui::SetScrollY(0.f);
    }
    if (selected_.size() != sheet.Cells().size()) {
      selected_.assign(sheet.Cells().size(), 0); // otro corte: las celdas son otras
      anchor_.reset();
    }
    const std::size_t fields = layoutEdit_.columns.size() + layoutEdit_.rows.size();
    if (valuesText_.size() != fields) {
      valuesText_.clear();
      for (const auto *axis : {&layoutEdit_.columns, &layoutEdit_.rows}) {
        for (const LayoutField &field : *axis) {
          valuesText_.push_back(Join(field.values));
        }
      }
    }
    if (lookRevision_ != sheet.Revision()) {
      // Estado de cada celda para dibujarla: si tiene arte, si está etiquetada y su región ya recortada.
      lookRevision_ = sheet.Revision();
      looks_.assign(sheet.Cells().size(), CellLook{});
      for (std::size_t i = 0; i < sheet.Cells().size(); ++i) {
        const ImportCell &cell = sheet.Cells()[i];
        CellLook &look = looks_[i];
        look.region = sheet.RegionOf(i);
        look.visible = cell.blank ? OpaqueBounds(sheet.Image(), cell.rect).has_value() : look.region.has_value();
        look.labeled = cell.label.Complete();
      }
    }
  }

  void ImportPanel::Draw(AeEditor::PanelContext &context) {
    Workbench &bench = lab_->Update();
    if (bench.Root().empty()) {
      AeEditor::Widgets::Hint(Strings::NO_ROOT);
      return;
    }
    if (bench.Selected() == nullptr) {
      AeEditor::Widgets::Hint(bench.Projects().empty() ? Strings::NO_PROJECTS : Strings::PROJECT_NONE);
      return;
    }
    ImGui::BeginChild("##import-controls", ImVec2(360.f * context.scale, 0.f), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);
    Sheets(context, bench);
    ImportSheet *sheet = bench.Sheet(); // después de Sheets: puede haber abierto o cerrado otra hoja
    if (sheet != nullptr) {
      Refresh(bench, *sheet);
      // Una pestaña por etapa: caben en una columna estrecha y la validación queda debajo; si no cabe, la columna se desplaza.
      if (ImGui::BeginTabBar("##import-steps")) {
        const auto tab = [&](const char *label, const char *probe, auto &&body) {
          const bool open = ImGui::BeginTabItem(label);
          context.probe.MarkLastItem(probe);
          if (open) {
            body();
            ImGui::EndTabItem();
          }
        };
        tab(Strings::CUT_SECTION, "characterlab.tab.cut", [&] { Cut(context, *sheet); });
        tab(Strings::PIVOT_SECTION, "characterlab.tab.pivot", [&] { Pivot(context, *sheet); });
        tab(Strings::PART_SECTION, "characterlab.tab.part", [&] { Part(context, bench, *sheet); });
        tab(Strings::LABELS_SECTION, "characterlab.tab.labels", [&] { Labels(context, bench, *sheet); });
        tab(Strings::LAYOUT_SECTION, "characterlab.tab.layout", [&] { Layout(context, *sheet); });
        ImGui::EndTabBar();
      }
      Validate(context, bench);
      Publishing(context, bench);
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##import-sheet", ImVec2(0.f, 0.f), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoMove);
    sheet = bench.Sheet();
    if (sheet != nullptr) {
      Refresh(bench, *sheet); // las acciones de los controles pueden haber cambiado las celdas
      View(context, *sheet);
    } else {
      AeEditor::Widgets::Hint(Strings::SHEET_NONE);
    }
    ImGui::EndChild();
  }

  void ImportPanel::Sheets(AeEditor::PanelContext &context, Workbench &bench) {
    ImGui::SeparatorText(Strings::SHEETS);
    if (bench.Imports().empty()) {
      AeEditor::Widgets::Hint(Strings::NO_SHEETS);
    }
    for (const std::string &name : bench.Imports()) {
      const bool isOpen = bench.Sheet() != nullptr && bench.SheetName() == name;
      if (ImGui::Selectable(name.c_str(), isOpen) && !isOpen) {
        problem_.clear();
        note_.clear();
        (void)bench.OpenImport(name, problem_); // si falla, la hoja anterior sigue abierta y aquí se dice por qué
      }
      context.probe.MarkLastItem("characterlab.sheet." + name);
    }
    if (ImGui::Button(Strings::SHEET_IMPORT)) {
      problem_.clear();
      note_.clear();
      if (const auto file = lab_->App().PickFile(ImGui::GetWindowViewport()->PlatformHandle, Strings::PICK_SHEET)) {
        (void)bench.CreateImport(*file, problem_);
      }
    }
    context.probe.MarkLastItem("characterlab.sheet.import");
    ImGui::SameLine();
    ImGui::BeginDisabled(bench.Sheet() == nullptr);
    if (ImGui::Button(Strings::SHEET_CLOSE)) {
      problem_.clear();
      note_.clear();
      (void)bench.CloseImport(problem_);
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.sheet.close");
    if (const ImportSheet *sheet = bench.Sheet()) {
      ImGui::TextWrapped(Strings::SHEET_OPEN, bench.SheetName().c_str(), sheet->Image().Width(), sheet->Image().Height(),
                         static_cast<int>(sheet->Cells().size()));
      AeEditor::Widgets::Hint(bench.SheetDirty() ? Strings::UNSAVED : Strings::SAVED);
      context.probe.MarkLastItem("characterlab.sheet.status");
      if (!bench.SheetProblem().empty()) {
        AeEditor::Widgets::Error(bench.SheetProblem());
      }
    }
    if (!problem_.empty()) {
      AeEditor::Widgets::Error(problem_);
    }
    if (!note_.empty()) {
      ImGui::TextWrapped("%s", note_.c_str());
    }
  }

  void ImportPanel::Cut(AeEditor::PanelContext &context, ImportSheet &sheet) {
    const char *tabs[] = {Strings::CUT_WHOLE, Strings::CUT_GRID, Strings::CUT_MANUAL, Strings::CUT_ALPHA};
    for (int i = 0; i < 4; ++i) {
      if (i > 0) {
        ImGui::SameLine();
      }
      ImGui::RadioButton(tabs[i], &cutTab_, i);
      context.probe.MarkLastItem("characterlab.cut." + std::string(CutModeName(static_cast<CutMode>(i))));
    }
    const int width = sheet.Image().Width();
    const int height = sheet.Image().Height();
    switch (cutTab_) {
    case 0:
      if (ImGui::Button(Strings::CUT_WHOLE_APPLY)) {
        problem_.clear();
        (void)sheet.CutWhole();
      }
      context.probe.MarkLastItem("characterlab.cut.whole.apply");
      break;
    case 1: {
      // La rejilla propuesta se ve en la hoja mientras se ajusta; las celdas incompletas, en rojo, se quedan fuera al cortar.
      (void)Pair(Strings::GRID_ORIGIN, grid_.originX, grid_.originY, 0, std::max(width, height) - 1);
      context.probe.MarkLastItem("characterlab.grid.origin");
      (void)Pair(Strings::GRID_CELL, grid_.cellWidth, grid_.cellHeight, 1, std::max(width, height));
      context.probe.MarkLastItem("characterlab.grid.cell");
      (void)Pair(Strings::GRID_SPACING, grid_.spacingX, grid_.spacingY, 0, std::max(width, height));
      context.probe.MarkLastItem("characterlab.grid.spacing");
      (void)Pair(Strings::GRID_COUNT, grid_.columns, grid_.rows, 1, 16384);
      context.probe.MarkLastItem("characterlab.grid.count");
      if (ImGui::Button(Strings::GRID_FIT)) {
        grid_ = FitGrid(width, height, grid_);
      }
      context.probe.MarkLastItem("characterlab.grid.fit");
      const int incomplete = IncompleteCells(grid_, width, height);
      ImGui::TextWrapped(Strings::GRID_SUMMARY, grid_.columns * grid_.rows - incomplete, incomplete);
      if (ImGui::Button(Strings::CUT_GRID_APPLY)) {
        problem_.clear();
        (void)sheet.CutGrid(grid_, problem_);
      }
      context.probe.MarkLastItem("characterlab.cut.grid.apply");
      break;
    }
    case 2:
      AeEditor::Widgets::Hint(Strings::CUT_MANUAL_HINT);
      break;
    default:
      if (ImGui::Button(Strings::CUT_ALPHA_APPLY)) {
        problem_.clear();
        (void)sheet.CutAlpha(problem_);
      }
      context.probe.MarkLastItem("characterlab.cut.alpha.apply");
      break;
    }

    // Retoques de las celdas elegidas.
    const std::vector<std::size_t> selection = Selection();
    ImGui::Separator();
    ImGui::Text(Strings::CELLS_SELECTED, static_cast<int>(selection.size()), static_cast<int>(sheet.Cells().size()));
    ImGui::SameLine();
    if (ImGui::SmallButton(Strings::CELLS_ALL)) {
      std::ranges::fill(selected_, std::uint8_t{1});
    }
    context.probe.MarkLastItem("characterlab.cells.all");
    ImGui::SameLine();
    if (ImGui::SmallButton(Strings::CELLS_NONE)) {
      std::ranges::fill(selected_, std::uint8_t{0});
    }
    context.probe.MarkLastItem("characterlab.cells.none");
    AeEditor::Widgets::Hint(Strings::CELLS_HINT);
    ImGui::BeginDisabled(selection.size() < 2);
    if (ImGui::Button(Strings::CELL_MERGE)) {
      problem_.clear();
      (void)sheet.MergeCells(selection, problem_);
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.cells.merge");
    ImGui::SameLine();
    ImGui::BeginDisabled(selection.empty());
    if (ImGui::Button(Strings::CELL_DISCARD)) {
      (void)sheet.SetKept(selection, false);
    }
    context.probe.MarkLastItem("characterlab.cells.discard");
    ImGui::SameLine();
    if (ImGui::Button(Strings::CELL_KEEP)) {
      (void)sheet.SetKept(selection, true);
    }
    context.probe.MarkLastItem("characterlab.cells.keep");
    ImGui::SameLine();
    if (ImGui::Button(Strings::CELL_REMOVE)) {
      (void)sheet.RemoveCells(selection);
    }
    context.probe.MarkLastItem("characterlab.cells.remove");
    if (ImGui::Button(Strings::CELL_BLANK)) {
      (void)sheet.SetBlank(selection, true);
    }
    context.probe.MarkLastItem("characterlab.cells.blank");
    ImGui::SameLine();
    if (ImGui::Button(Strings::CELL_FILLED)) {
      (void)sheet.SetBlank(selection, false);
    }
    context.probe.MarkLastItem("characterlab.cells.filled");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(Strings::CELL_DISCARD_EMPTY)) {
      char line[128];
      std::snprintf(line, sizeof(line), Strings::CELLS_DISCARDED, static_cast<int>(sheet.DiscardEmpty()));
      note_ = line;
    }
    context.probe.MarkLastItem("characterlab.cells.discard_empty");
    ImGui::Checkbox(Strings::CELL_SPLIT_VERTICAL, &splitVertical_);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.f * context.scale);
    ImGui::InputInt(Strings::CELL_SPLIT_AT, &splitAt_);
    context.probe.MarkLastItem("characterlab.cells.split_at");
    ImGui::SameLine();
    ImGui::BeginDisabled(selection.size() != 1);
    if (ImGui::Button(Strings::CELL_SPLIT)) {
      problem_.clear();
      (void)sheet.SplitCell(selection.front(), splitVertical_, splitAt_, problem_);
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.cells.split");
  }

  void ImportPanel::Pivot(AeEditor::PanelContext &context, ImportSheet &sheet) {
    bool trim = sheet.Trim();
    if (ImGui::Checkbox(Strings::TRIM, &trim)) {
      (void)sheet.SetTrim(trim);
    }
    context.probe.MarkLastItem("characterlab.trim");
    Point pivot = sheet.DefaultPivot();
    if (Pair(Strings::PIVOT_SHEET, pivot.x, pivot.y, -4096, 4096)) {
      (void)sheet.SetDefaultPivot(pivot);
    }
    context.probe.MarkLastItem("characterlab.pivot.sheet");
    const std::vector<std::size_t> selection = Selection();
    (void)Pair(Strings::PIVOT_OWN, pivotEdit_.x, pivotEdit_.y, -4096, 4096);
    context.probe.MarkLastItem("characterlab.pivot.own");
    ImGui::BeginDisabled(selection.empty());
    if (ImGui::Button(Strings::PIVOT_APPLY)) {
      (void)sheet.SetPivot(selection, pivotEdit_);
    }
    context.probe.MarkLastItem("characterlab.pivot.apply");
    ImGui::SameLine();
    if (ImGui::Button(Strings::PIVOT_RESET)) {
      (void)sheet.SetPivot(selection, std::nullopt);
    }
    context.probe.MarkLastItem("characterlab.pivot.reset");
    ImGui::EndDisabled();
    AeEditor::Widgets::Hint(Strings::PIVOT_HINT);
  }

  void ImportPanel::Part(AeEditor::PanelContext &context, Workbench &bench, ImportSheet &sheet) {
    // Cada cambio se aplica en el momento: la copia sale de la hoja en cada frame.
    PartSpec part = sheet.Part();
    bool changed = false;
    changed |= AeEditor::Widgets::InputString(Strings::PART_ID, part.id);
    context.probe.MarkLastItem("characterlab.part.id");
    changed |= AeEditor::Widgets::InputString(Strings::PART_SLOT, part.slot);
    context.probe.MarkLastItem("characterlab.part.slot");
    changed |= AeEditor::Widgets::InputString(Strings::PART_FAMILY, part.family);
    context.probe.MarkLastItem("characterlab.part.family");
    const CharacterCatalog2D *catalog = bench.Catalog().catalog.get();
    if (ImGui::BeginCombo(Strings::PART_RIG, part.rig.empty() ? Strings::NO_VALUE : part.rig.c_str())) {
      for (const CharacterRig2D &rig : catalog != nullptr ? catalog->Rigs() : std::vector<CharacterRig2D>{}) {
        if (ImGui::Selectable(rig.id.c_str(), rig.id == part.rig)) {
          part.rig = rig.id;
          changed = true;
        }
        context.probe.MarkLastItem("characterlab.part.rig." + rig.id);
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.part.rig");
    if (AeEditor::Widgets::InputString(Strings::PART_VARIANTS, variantsText_)) {
      part.variants = SplitList(variantsText_);
      changed = true;
    }
    context.probe.MarkLastItem("characterlab.part.variants");
    if (AeEditor::Widgets::InputString(Strings::PART_CHANNELS, channelsText_)) {
      part.channels = SplitList(channelsText_);
      changed = true;
    }
    context.probe.MarkLastItem("characterlab.part.channels");
    AeEditor::Widgets::Hint(Strings::PART_LIST_HINT);
    changed |= ImGui::Checkbox(Strings::PART_MIRROR, &part.mirror);
    context.probe.MarkLastItem("characterlab.part.mirror");

    // Fragmentos: capa y socket del rig elegido y canal de la pieza. Dos líneas por fragmento: en la columna estrecha de la mesa, cuatro
    // controles en una sola dejaban el canal fuera de la vista (recorrido de 5B.5).
    ImGui::SeparatorText(Strings::FRAGMENTS);
    const CharacterRig2D *rig = catalog != nullptr ? catalog->FindRig(part.rig) : nullptr;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float half = std::max(60.f * context.scale, (ImGui::GetContentRegionAvail().x - spacing) / 2.f);
    std::optional<std::size_t> removed;
    // Cada desplegable dice qué es, «Capa: cabeza» o «Canal: (ninguno)»: solo con el valor, el del canal no se reconocía (recorrido de 5B.5).
    const auto shown = [](const char *field, const std::string &value) { return std::string(field) + ": " + (value.empty() ? Strings::NO_VALUE : value); };
    for (std::size_t i = 0; i < part.fragments.size(); ++i) {
      FragmentSpec &fragment = part.fragments[i];
      ImGui::PushID(static_cast<int>(i));
      // Cada fragmento con su título: sin él, la segunda línea de uno quedaba pegada a la primera del siguiente y parecía suya
      // (recorrido de 5B.5: el canal elegido para el pelo acababa en la cara).
      char title[48];
      std::snprintf(title, sizeof(title), Strings::FRAGMENT_TITLE, i + 1);
      ImGui::SeparatorText(title);
      ImGui::SetNextItemWidth(half);
      changed |= AeEditor::Widgets::InputString("##id", fragment.id, 0, Strings::FRAGMENT_ID);
      context.probe.MarkLastItem("characterlab.fragment." + std::to_string(i) + ".id");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(half);
      if (ImGui::BeginCombo("##layer", shown(Strings::FRAGMENT_LAYER, fragment.layer).c_str())) {
        for (const std::string &layer : rig != nullptr ? rig->layers : std::vector<std::string>{}) {
          if (ImGui::Selectable(layer.c_str(), layer == fragment.layer)) {
            fragment.layer = layer;
            changed = true;
          }
          context.probe.MarkLastItem("characterlab.fragment." + std::to_string(i) + ".layer." + layer);
        }
        ImGui::EndCombo();
      }
      context.probe.MarkLastItem("characterlab.fragment." + std::to_string(i) + ".layer");
      // Segunda línea, sangrada bajo la primera: socket, canal y Quitar.
      const float indent = ImGui::GetStyle().IndentSpacing * 0.5f;
      ImGui::Indent(indent);
      const float removeWidth = ImGui::CalcTextSize(Strings::FRAGMENT_REMOVE).x + ImGui::GetStyle().FramePadding.x * 2.f;
      const float third = std::max(50.f * context.scale, (ImGui::GetContentRegionAvail().x - removeWidth - spacing * 2.f) / 2.f);
      ImGui::SetNextItemWidth(third);
      if (ImGui::BeginCombo("##socket", shown(Strings::FRAGMENT_SOCKET, fragment.socket).c_str())) {
        for (const CharacterSocket2D &socket : rig != nullptr ? rig->sockets : std::vector<CharacterSocket2D>{}) {
          if (ImGui::Selectable(socket.id.c_str(), socket.id == fragment.socket)) {
            fragment.socket = socket.id;
            changed = true;
          }
          context.probe.MarkLastItem("characterlab.fragment." + std::to_string(i) + ".socket." + socket.id);
        }
        ImGui::EndCombo();
      }
      context.probe.MarkLastItem("characterlab.fragment." + std::to_string(i) + ".socket");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(third);
      if (ImGui::BeginCombo("##channel", shown(Strings::FRAGMENT_CHANNEL, fragment.channel).c_str())) {
        if (ImGui::Selectable(Strings::FRAGMENT_NO_CHANNEL, fragment.channel.empty())) {
          fragment.channel.clear();
          changed = true;
        }
        context.probe.MarkLastItem("characterlab.fragment." + std::to_string(i) + ".channel.none");
        for (const std::string &channel : part.channels) {
          if (ImGui::Selectable(channel.c_str(), channel == fragment.channel)) {
            fragment.channel = channel;
            changed = true;
          }
          context.probe.MarkLastItem("characterlab.fragment." + std::to_string(i) + ".channel." + channel);
        }
        ImGui::EndCombo();
      }
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", Strings::FRAGMENT_CHANNEL_HINT);
      }
      context.probe.MarkLastItem("characterlab.fragment." + std::to_string(i) + ".channel");
      ImGui::SameLine();
      if (ImGui::SmallButton(Strings::FRAGMENT_REMOVE)) {
        removed = i;
      }
      ImGui::Unindent(indent);
      ImGui::PopID();
    }
    if (removed) {
      part.fragments.erase(part.fragments.begin() + static_cast<std::ptrdiff_t>(*removed));
      changed = true;
    }
    ImGui::BeginDisabled(part.fragments.size() >= MAX_PART_FRAGMENTS);
    if (ImGui::Button(Strings::FRAGMENT_ADD)) {
      FragmentSpec fragment;
      fragment.id = "fragment" + std::to_string(part.fragments.size() + 1);
      fragment.layer = rig != nullptr && !rig->layers.empty() ? rig->layers.front() : std::string();
      fragment.socket = rig != nullptr && !rig->sockets.empty() ? rig->sockets.front().id : std::string();
      part.fragments.push_back(std::move(fragment));
      changed = true;
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.fragment.add");
    if (changed) {
      (void)sheet.SetPart(std::move(part));
    }
  }

  void ImportPanel::Labels(AeEditor::PanelContext &context, Workbench &bench, ImportSheet &sheet) {
    const std::vector<std::size_t> selection = Selection();
    const PartSpec &part = sheet.Part();
    const CharacterCatalog2D *catalog = bench.Catalog().catalog.get();
    const CharacterRig2D *rig = catalog != nullptr ? catalog->FindRig(part.rig) : nullptr;
    ImGui::BeginDisabled(selection.empty());
    // Cada lista pone su valor en todas las celdas elegidas al elegirlo.
    const std::string fragmentNow = Common(sheet, selection, [](const ImportCell &cell) { return cell.label.fragment; });
    if (ImGui::BeginCombo(Strings::LABEL_FRAGMENT, fragmentNow.c_str())) {
      if (ImGui::Selectable(Strings::FIRST_FRAGMENT)) {
        (void)sheet.SetFragment(selection, "");
      }
      for (const FragmentSpec &fragment : part.fragments) {
        if (ImGui::Selectable(fragment.id.c_str())) {
          (void)sheet.SetFragment(selection, fragment.id);
        }
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.label.fragment");
    const std::string variantNow = Common(sheet, selection, [](const ImportCell &cell) { return cell.label.variant; });
    if (ImGui::BeginCombo(Strings::LABEL_VARIANT, variantNow.c_str())) {
      if (ImGui::Selectable(Strings::NO_VALUE)) {
        (void)sheet.SetVariant(selection, "");
      }
      for (const std::string &variant : part.variants) {
        if (ImGui::Selectable(variant.c_str())) {
          (void)sheet.SetVariant(selection, variant);
        }
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.label.variant");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 80.f * context.scale);
    (void)AeEditor::Widgets::InputString("##variant-new", variantEdit_, 0, Strings::LABEL_VARIANT);
    context.probe.MarkLastItem("characterlab.label.variant_text");
    ImGui::SameLine();
    if (ImGui::Button((std::string(Strings::LABEL_SET) + "##variant").c_str())) {
      (void)sheet.SetVariant(selection, variantEdit_);
    }
    context.probe.MarkLastItem("characterlab.label.variant_set");
    const std::string actionNow = Common(sheet, selection, [](const ImportCell &cell) { return cell.label.action; });
    if (ImGui::BeginCombo(Strings::LABEL_ACTION, actionNow.c_str())) {
      if (ImGui::Selectable(Strings::NO_VALUE)) {
        (void)sheet.SetAction(selection, "");
      }
      if (rig != nullptr) {
        for (const auto &[action, clip] : rig->actions) {
          if (ImGui::Selectable(action.c_str())) {
            (void)sheet.SetAction(selection, action);
          }
          context.probe.MarkLastItem("characterlab.label.action." + action);
        }
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.label.action");
    const std::string viewNow = Common(sheet, selection, [](const ImportCell &cell) {
      return cell.label.view ? std::string(CharacterViewName(*cell.label.view)) : std::string();
    });
    if (ImGui::BeginCombo(Strings::LABEL_VIEW, viewNow.c_str())) {
      if (ImGui::Selectable(Strings::NO_VALUE)) {
        (void)sheet.SetView(selection, std::nullopt);
      }
      for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
        const auto view = static_cast<CharacterView>(v);
        if (ImGui::Selectable(std::string(CharacterViewName(view)).c_str())) {
          (void)sheet.SetView(selection, view);
        }
        context.probe.MarkLastItem("characterlab.label.view." + std::string(CharacterViewName(view)));
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.label.view");
    // El botón dice lo que hace y el primer cuadro va a su lado: «[Numerar desde] [0]».
    if (ImGui::Button(Strings::LABEL_NUMBER)) {
      (void)sheet.Number(selection, numberFrom_);
    }
    context.probe.MarkLastItem("characterlab.label.number");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120.f * context.scale);
    ImGui::InputInt("##number-from", &numberFrom_);
    numberFrom_ = std::clamp(numberFrom_, 0, 255);
    context.probe.MarkLastItem("characterlab.label.number_from");
    if (ImGui::Button(Strings::LABEL_CLEAR)) {
      (void)sheet.ClearLabels(selection);
    }
    context.probe.MarkLastItem("characterlab.label.clear");
    ImGui::EndDisabled();
    // Sin celdas elegidas, los controles están apagados: la pista dice cómo elegirlas.
    AeEditor::Widgets::Hint(selection.empty() ? Strings::LABEL_PICK : Strings::LABEL_HINT);
    if (selection.size() == 1) {
      const ImportCell &cell = sheet.Cells()[selection.front()];
      std::string what = !cell.kept                ? std::string(Strings::CELL_OUT)
                         : !cell.label.Complete() ? std::string(Strings::CELL_UNLABELED)
                                                  : RegionId(cell.label.fragment.empty() && !part.fragments.empty() ? part.fragments.front().id
                                                                                                                     : cell.label.fragment,
                                                             cell.label);
      if (!cell.label.variant.empty()) {
        what += " (" + cell.label.variant + ")";
      }
      ImGui::TextWrapped(Strings::CELL_INFO, static_cast<int>(selection.front()), cell.rect.x, cell.rect.y, cell.rect.width, cell.rect.height, what.c_str());
      context.probe.MarkLastItem("characterlab.cell.info");
    }
  }

  void ImportPanel::Layout(AeEditor::PanelContext &context, ImportSheet &sheet) {
    AeEditor::Widgets::Hint(Strings::LAYOUT_HINT);
    std::size_t text = 0; // campo de valuesText_ que toca: columnas y luego filas
    bool structure = false; // se añadió o se quitó un campo: los textos se rehacen
    int id = 0;
    for (auto *axis : {&layoutEdit_.columns, &layoutEdit_.rows}) {
      ImGui::SeparatorText(axis == &layoutEdit_.columns ? Strings::LAYOUT_COLUMNS : Strings::LAYOUT_ROWS);
      std::optional<std::size_t> removed;
      for (std::size_t i = 0; i < axis->size(); ++i, ++text) {
        LayoutField &field = (*axis)[i];
        ImGui::PushID(id++);
        (void)AeEditor::Widgets::InputString(Strings::FIELD_NAME, field.name);
        ImGui::SetNextItemWidth(140.f * context.scale);
        if (ImGui::InputInt(Strings::FIELD_COUNT, &field.count)) {
          field.count = std::clamp(field.count, 1, 4096);
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(130.f * context.scale);
        if (ImGui::BeginCombo(Strings::FIELD_ROLE, RoleLabel(field.role))) {
          for (int r = 0; r <= static_cast<int>(FieldRole::Ignore); ++r) {
            const auto role = static_cast<FieldRole>(r);
            if (ImGui::Selectable(RoleLabel(role), role == field.role)) {
              field.role = role;
            }
          }
          ImGui::EndCombo();
        }
        if (Named(field.role) && text < valuesText_.size()) {
          if (AeEditor::Widgets::InputString(Strings::FIELD_VALUES, valuesText_[text])) {
            field.values = SplitList(valuesText_[text]);
          }
        }
        if (field.role == FieldRole::Pick) {
          ImGui::SetNextItemWidth(140.f * context.scale);
          if (ImGui::InputInt(Strings::FIELD_PICK, &field.pick)) {
            field.pick = std::clamp(field.pick, 0, field.count - 1);
          }
        }
        if (ImGui::SmallButton(Strings::FRAGMENT_REMOVE)) {
          removed = i;
        }
        ImGui::Separator();
        ImGui::PopID();
      }
      if (removed) {
        axis->erase(axis->begin() + static_cast<std::ptrdiff_t>(*removed));
        structure = true;
      }
      ImGui::PushID(id++);
      ImGui::BeginDisabled(axis->size() >= MAX_LAYOUT_FIELDS);
      if (ImGui::Button(Strings::LAYOUT_ADD)) {
        LayoutField field;
        field.name = axis == &layoutEdit_.columns ? "c" + std::to_string(axis->size()) : "f" + std::to_string(axis->size());
        axis->push_back(std::move(field));
        structure = true;
      }
      ImGui::EndDisabled();
      context.probe.MarkLastItem(axis == &layoutEdit_.columns ? "characterlab.layout.add_column" : "characterlab.layout.add_row");
      ImGui::PopID();
    }
    if (structure) {
      valuesText_.clear(); // Refresh los rehace en el próximo frame a partir de los valores guardados
    }
    const std::string problem = sheet.CheckLayout(layoutEdit_);
    if (!problem.empty()) {
      AeEditor::Widgets::Warning(problem);
    }
    ImGui::BeginDisabled(!problem.empty());
    if (ImGui::Button(Strings::LAYOUT_APPLY)) {
      problem_.clear();
      (void)sheet.SetLayout(layoutEdit_);
      (void)sheet.ApplyLayout(problem_);
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.layout.apply");
  }

  void ImportPanel::Validate(AeEditor::PanelContext &context, Workbench &bench) {
    ImGui::Separator();
    const ImportSheet *sheet = bench.Sheet();
    // Un plan solo vale para la hoja, la revisión y la validación con las que se preparó; lo dicho de otra hoja ya no sirve.
    if (plan_ && (sheet == nullptr || planSerial_ != bench.SheetSerial() || planRevision_ != sheet->Revision() || !bench.CheckCurrent())) {
      plan_.reset();
    }
    if (publishSerial_ != bench.SheetSerial()) {
      publishSerial_ = bench.SheetSerial();
      publishProblems_.clear();
      publishMessage_.clear();
      publishResult_ = {};
    }
    if (ImGui::Button(Strings::VALIDATE)) {
      // Las celdas con acción y vista pero sin cuadro se numeran solas por pose, en orden de lectura: elegirlas y validar basta (5B.4).
      if (ImportSheet *editable = bench.Sheet()) {
        (void)editable->NumberUnframed();
      }
      if (bench.CheckSheet()) {
        lab_->App().ShowPanel(PREVIEW_PANEL); // «y previsualizar»: la Vista previa pasa delante, aunque comparta zona con otro panel
      }
    }
    context.probe.MarkLastItem("characterlab.validate");
    // Publicar va al lado de Validar: los dos quedan a la vista aunque la columna no quepa entera.
    if (sheet != nullptr && bench.CheckCurrent() && bench.Check().catalog && !plan_) {
      ImGui::SameLine();
      if (ImGui::Button(Strings::PUBLISH)) {
        publishProblems_.clear();
        publishMessage_.clear();
        publishResult_ = {};
        plan_ = bench.PlanSheetPublish(publishProblems_);
        planSerial_ = bench.SheetSerial();
        planRevision_ = sheet->Revision();
        scrollToPublish_ = true;
      }
      context.probe.MarkLastItem("characterlab.publish");
    }
    // Una hoja con el ID de una pieza publicada la edita (5C.3): se dice antes de publicar.
    if (sheet != nullptr && bench.Catalog().catalog && bench.Catalog().catalog->Model().FindPart(sheet->Part().id) != nullptr) {
      char line[256];
      std::snprintf(line, sizeof(line), Strings::PUBLISH_EDITS, sheet->Part().id.c_str());
      AeEditor::Widgets::Hint(line);
      context.probe.MarkLastItem("characterlab.publish.edits");
    }
    // Un pivote fuera de su celda casi siempre es un error: el motor dibujaría el arte lejos de los pies. Se avisa sin impedir validar.
    if (sheet != nullptr) {
      std::size_t astray = 0;
      std::size_t first = 0;
      for (std::size_t i = 0; i < sheet->Cells().size(); ++i) {
        const ImportCell &cell = sheet->Cells()[i];
        const Point pivot = sheet->PivotOf(i);
        if (cell.kept && (pivot.x < 0 || pivot.y < 0 || pivot.x >= cell.rect.width || pivot.y >= cell.rect.height)) {
          first = astray == 0 ? i : first;
          ++astray;
        }
      }
      if (astray > 0) {
        char line[256];
        if (astray == 1) {
          std::snprintf(line, sizeof(line), Strings::PIVOT_ASTRAY_ONE, static_cast<int>(first));
        } else {
          std::snprintf(line, sizeof(line), Strings::PIVOT_ASTRAY, static_cast<int>(astray));
        }
        AeEditor::Widgets::Warning(line);
        context.probe.MarkLastItem("characterlab.pivot_astray");
      }
    }
    if (!bench.Checked()) {
      return;
    }
    const CandidateCheck &check = bench.Check();
    if (check.catalog) {
      ImGui::TextWrapped(Strings::VALID, bench.Sheet()->Part().id.c_str(), static_cast<int>(check.regions));
    } else {
      AeEditor::Widgets::Error(Strings::INVALID);
      for (std::size_t i = 0; i < std::min(check.problems.size(), SHOWN_PROBLEMS); ++i) {
        ImGui::BulletText("%s", check.problems[i].c_str());
      }
      if (check.problems.size() > SHOWN_PROBLEMS) {
        ImGui::Text(Strings::MORE_PROBLEMS, static_cast<int>(check.problems.size() - SHOWN_PROBLEMS));
      }
    }
    context.probe.MarkLastItem("characterlab.validation");
    if (!bench.CheckCurrent()) {
      AeEditor::Widgets::Hint(Strings::STALE);
    }
  }

  void ImportPanel::Publishing(AeEditor::PanelContext &context, Workbench &bench) {
    if (plan_) {
      // Antes de escribir nada: qué versión nace, con qué atlas y qué archivos; la versión actual no cambia.
      ImGui::Separator();
      const ProjectEntry *project = bench.Selected();
      if (plan_->edit) {
        // Edita una pieza publicada con el mismo partId (5C.3): PATCH si conserva su contrato, MINOR si añade.
        ImGui::TextWrapped(Strings::PUBLISH_PLAN_EDIT, plan_->part.c_str(), plan_->to.catalogId.c_str(), plan_->to.catalogVersion.c_str(), plan_->patch ? "PATCH" : "MINOR",
                           plan_->from.catalogVersion.c_str(), plan_->width, plan_->height, static_cast<int>(plan_->regions), static_cast<int>(plan_->blocks));
      } else {
        ImGui::TextWrapped(Strings::PUBLISH_PLAN, plan_->part.c_str(), plan_->to.catalogId.c_str(), plan_->to.catalogVersion.c_str(),
                           plan_->from.catalogVersion.c_str(), plan_->width, plan_->height, static_cast<int>(plan_->regions), static_cast<int>(plan_->blocks));
      }
      context.probe.MarkLastItem("characterlab.publish.plan");
      ImGui::TextWrapped(Strings::PUBLISH_FILES, static_cast<int>(plan_->created.size()), static_cast<int>(plan_->copied.size()));
      for (const std::string &version : plan_->skipped) {
        char line[256];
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
          publishResult_ = bench.PublishSheet(*generator, *plan_);
          if (publishResult_.ok) {
            char line[256];
            std::snprintf(line, sizeof(line), Strings::PUBLISHED, plan_->to.catalogId.c_str(), plan_->to.catalogVersion.c_str(),
                          project != nullptr ? project->id.c_str() : "");
            publishMessage_ = line;
          } else {
            publishMessage_ = publishResult_.message;
          }
          lab_->App().View().Refresh(); // el descriptor cambió: la sesión abre la versión nueva del catálogo
        }
        plan_.reset();
        scrollToPublish_ = true;
      }
      context.probe.MarkLastItem("characterlab.publish.confirm");
      ImGui::SameLine();
      if (ImGui::Button(Strings::CANCEL)) {
        plan_.reset();
      }
      context.probe.MarkLastItem("characterlab.publish.cancel");
    }
    for (const std::string &problem : publishProblems_) {
      AeEditor::Widgets::Error(problem);
    }
    if (!publishMessage_.empty()) {
      if (publishResult_.ok) {
        ImGui::TextWrapped("%s", publishMessage_.c_str());
      } else {
        AeEditor::Widgets::Error(Strings::PUBLISH_FAILED);
        ImGui::TextWrapped("%s", publishMessage_.c_str());
        if (publishResult_.retry) {
          AeEditor::Widgets::Hint(Strings::PUBLISH_RETRY);
        }
        if (publishResult_.installed) {
          AeEditor::Widgets::Hint(Strings::PUBLISH_INSTALLED);
        }
      }
      context.probe.MarkLastItem("characterlab.publish.result");
    }
    if (scrollToPublish_) {
      ImGui::SetScrollHereY(1.f); // el resumen o el resultado que acaba de aparecer, a la vista: la columna puede no caber entera
      scrollToPublish_ = false;
    }
  }

  void ImportPanel::View(AeEditor::PanelContext &context, ImportSheet &sheet) {
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const float status = ImGui::GetTextLineHeightWithSpacing();
    const ImVec2 size(available.x, available.y - status);
    if (size.x < 8.f || size.y < 8.f) {
      return;
    }
    const ImVec2 areaMin = ImGui::GetCursorScreenPos();
    const ImVec2 areaMax(areaMin.x + size.x, areaMin.y + size.y);
    const Bitmap &image = sheet.Image();
    const int width = image.Width();
    const int height = image.Height();

    // La textura de la hoja solo cambia al abrir otra: las celdas se dibujan encima.
    const sf::Vector2u pixels(static_cast<unsigned>(width), static_cast<unsigned>(height));
    if (shownSerial_ != editSerial_ || texture_.getSize() != pixels) {
      if (!texture_.resize(pixels)) {
        AeEditor::Widgets::Error("CharacterLab could not create the sheet texture");
        return;
      }
      texture_.update(image.Bytes());
      shownSerial_ = editSerial_;
    }
    if (zoom_ <= 0.f) {
      const float fit = std::min(size.x / static_cast<float>(width), size.y / static_cast<float>(height));
      zoom_ = ZOOMS[0];
      for (const float zoom : ZOOMS) {
        if (zoom <= fit) {
          zoom_ = zoom; // el mayor que cabe
        }
      }
      panX_ = 0.f;
      panY_ = 0.f;
    }
    const float zoom = zoom_;
    const ImVec2 origin(std::floor(areaMin.x + (size.x - static_cast<float>(width) * zoom) * 0.5f + panX_),
                        std::floor(areaMin.y + (size.y - static_cast<float>(height) * zoom) * 0.5f + panY_));
    const auto screen = [&](float x, float y) { return ImVec2(origin.x + x * zoom, origin.y + y * zoom); };
    ImDrawList &draw = *ImGui::GetWindowDrawList();
    draw.PushClipRect(areaMin, areaMax, true);
    draw.AddRectFilled(areaMin, areaMax, IM_COL32(48, 48, 52, 255));
    ImGui::SetCursorScreenPos(origin);
    ImGui::Image(texture_, sf::Vector2f(static_cast<float>(width) * zoom, static_cast<float>(height) * zoom));
    context.probe.MarkLastItem("characterlab.sheet.image");

    // Lo visible, en píxeles de la hoja: solo eso se recorre.
    const float visibleLeft = (areaMin.x - origin.x) / zoom;
    const float visibleTop = (areaMin.y - origin.y) / zoom;
    const float visibleRight = (areaMax.x - origin.x) / zoom;
    const float visibleBottom = (areaMax.y - origin.y) / zoom;
    const auto visible = [&](const CellRect &rect) {
      return static_cast<float>(rect.x + rect.width) >= visibleLeft && static_cast<float>(rect.x) <= visibleRight &&
             static_cast<float>(rect.y + rect.height) >= visibleTop && static_cast<float>(rect.y) <= visibleBottom;
    };

    // Rejilla propuesta mientras se ajusta: azul la que entra entera, roja la incompleta.
    if (cutTab_ == 1 && grid_.cellWidth > 0 && grid_.cellHeight > 0) {
      int drawn = 0;
      for (int row = 0; row < grid_.rows && drawn < MAX_GRID_LINES; ++row) {
        const CellRect first = GridCell(grid_, 0, row);
        if (static_cast<float>(first.y) > visibleBottom || static_cast<float>(first.y + first.height) < visibleTop) {
          continue;
        }
        for (int column = 0; column < grid_.columns && drawn < MAX_GRID_LINES; ++column) {
          const CellRect cell = GridCell(grid_, column, row);
          if (!visible(cell)) {
            continue;
          }
          const bool whole = cell.x + cell.width <= width && cell.y + cell.height <= height;
          draw.AddRect(screen(static_cast<float>(cell.x), static_cast<float>(cell.y)),
                       screen(static_cast<float>(cell.x + cell.width), static_cast<float>(cell.y + cell.height)),
                       whole ? IM_COL32(90, 170, 255, 150) : IM_COL32(255, 70, 70, 220));
          ++drawn;
        }
      }
    }

    // Celdas: verde etiquetada, amarilla sin etiquetar, roja sin arte, gris descartada; las elegidas, en blanco con su región y su pivote.
    const std::vector<ImportCell> &cells = sheet.Cells();
    const bool numbers = zoom >= 0.5f;
    for (std::size_t i = 0; i < cells.size() && i < looks_.size(); ++i) {
      const ImportCell &cell = cells[i];
      if (!visible(cell.rect)) {
        continue;
      }
      const CellLook &look = looks_[i];
      const ImU32 color = !cell.kept                    ? IM_COL32(140, 140, 140, 150)
                          : !look.visible && !cell.blank ? IM_COL32(235, 80, 80, 230)
                          : look.labeled                 ? IM_COL32(80, 210, 120, 230)
                                                         : IM_COL32(245, 200, 60, 230);
      const ImVec2 a = screen(static_cast<float>(cell.rect.x), static_cast<float>(cell.rect.y));
      const ImVec2 b = screen(static_cast<float>(cell.rect.x + cell.rect.width), static_cast<float>(cell.rect.y + cell.rect.height));
      draw.AddRect(a, b, color);
      if (!cell.kept) {
        draw.AddLine(a, b, IM_COL32(140, 140, 140, 120));
      }
      if (numbers && (b.x - a.x) >= 22.f) {
        draw.AddText(ImVec2(a.x + 2.f, a.y + 1.f), IM_COL32(255, 255, 255, 200), std::to_string(i).c_str());
      }
      if (selected_.size() > i && selected_[i] != 0) {
        draw.AddRect(a, b, IM_COL32(255, 255, 255, 255), 0.f, 0, 2.5f);
        if (look.region) {
          const CellRect &rect = look.region->rect;
          draw.AddRect(screen(static_cast<float>(rect.x), static_cast<float>(rect.y)),
                       screen(static_cast<float>(rect.x + rect.width), static_cast<float>(rect.y + rect.height)), IM_COL32(0, 220, 255, 220));
        }
        const Point pivot = sheet.PivotOf(i);
        const ImVec2 p = screen(static_cast<float>(cell.rect.x + pivot.x) + 0.5f, static_cast<float>(cell.rect.y + pivot.y) + 0.5f);
        const float arm = std::max(4.f, zoom * 2.f);
        draw.AddLine(ImVec2(p.x - arm, p.y), ImVec2(p.x + arm, p.y), IM_COL32(255, 60, 200, 255), 1.5f);
        draw.AddLine(ImVec2(p.x, p.y - arm), ImVec2(p.x, p.y + arm), IM_COL32(255, 60, 200, 255), 1.5f);
      }
    }

    // Entrada: clic y arrastre izquierdo para elegir, derecho para una celda nueva, central para desplazar y rueda para el zoom.
    ImGui::SetCursorScreenPos(areaMin);
    ImGui::InvisibleButton("##sheet-input", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    context.probe.MarkLastItem("characterlab.sheet.area");
    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    const ImGuiIO &io = ImGui::GetIO();
    const Point pixel{static_cast<int>(std::floor((io.MousePos.x - origin.x) / zoom)), static_cast<int>(std::floor((io.MousePos.y - origin.y) / zoom))};
    const Point clamped{std::clamp(pixel.x, 0, width - 1), std::clamp(pixel.y, 0, height - 1)};
    hover_ = hovered && pixel.x >= 0 && pixel.y >= 0 && pixel.x < width && pixel.y < height ? std::optional<Point>(pixel) : std::nullopt;
    const auto cellAt = [&](Point point) -> std::optional<std::size_t> {
      for (std::size_t i = cells.size(); i-- > 0;) {
        if (cells[i].rect.Contains(point.x, point.y)) {
          return i; // la que se dibujó la última queda encima
        }
      }
      return std::nullopt;
    };
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      const std::vector<std::size_t> selection = Selection();
      if (io.KeyAlt && !selection.empty()) {
        // Alt+clic: el pivote de las elegidas, a la misma distancia de su esquina que este píxel de la suya.
        const std::size_t base = cellAt(pixel).value_or(selection.front());
        pivotEdit_ = Point{pixel.x - cells[base].rect.x, pixel.y - cells[base].rect.y};
        (void)sheet.SetPivot(selection, pivotEdit_);
      } else {
        dragFrom_ = clamped;
        dragButton_ = 0;
      }
    } else if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
      dragFrom_ = clamped;
      dragButton_ = 1;
    }
    if (dragFrom_) {
      const int left = std::min(dragFrom_->x, clamped.x);
      const int top = std::min(dragFrom_->y, clamped.y);
      const int right = std::max(dragFrom_->x, clamped.x) + 1;
      const int bottom = std::max(dragFrom_->y, clamped.y) + 1;
      draw.AddRect(screen(static_cast<float>(left), static_cast<float>(top)), screen(static_cast<float>(right), static_cast<float>(bottom)),
                   dragButton_ == 1 ? IM_COL32(255, 160, 0, 255) : IM_COL32(255, 255, 255, 200), 0.f, 0, 1.5f);
      const bool released = dragButton_ == 1 ? ImGui::IsMouseReleased(ImGuiMouseButton_Right) : ImGui::IsMouseReleased(ImGuiMouseButton_Left);
      if (released) {
        const CellRect box{left, top, right - left, bottom - top};
        if (dragButton_ == 1) {
          // Una celda nueva a mano, también con otro modo de corte: queda elegida.
          if (box.width > 1 || box.height > 1) {
            problem_.clear();
            if (sheet.AddCell(box, problem_)) {
              selected_.assign(sheet.Cells().size(), 0);
              selected_.back() = 1;
              anchor_ = sheet.Cells().size() - 1;
            }
          }
        } else if (box.width == 1 && box.height == 1) {
          // Un clic: elegir la celda, añadirla o quitarla con Ctrl o el rango desde la anterior con Mayús.
          const std::optional<std::size_t> hit = cellAt(*dragFrom_);
          if (hit && io.KeyCtrl) {
            selected_[*hit] = selected_[*hit] != 0 ? 0 : 1;
            anchor_ = hit;
          } else if (hit && io.KeyShift && anchor_ && *anchor_ < selected_.size()) {
            for (std::size_t i = std::min(*anchor_, *hit); i <= std::max(*anchor_, *hit); ++i) {
              selected_[i] = 1;
            }
          } else if (hit) {
            std::ranges::fill(selected_, std::uint8_t{0});
            selected_[*hit] = 1;
            anchor_ = hit;
          } else if (!io.KeyCtrl) {
            std::ranges::fill(selected_, std::uint8_t{0});
          }
        } else {
          // Rectángulo de selección: las celdas que toca; con Ctrl se añaden a las elegidas.
          if (!io.KeyCtrl) {
            std::ranges::fill(selected_, std::uint8_t{0});
          }
          for (std::size_t i = 0; i < cells.size() && i < selected_.size(); ++i) {
            const CellRect &rect = cells[i].rect;
            if (rect.x < box.x + box.width && box.x < rect.x + rect.width && rect.y < box.y + box.height && box.y < rect.y + rect.height) {
              selected_[i] = 1;
            }
          }
        }
        dragFrom_.reset();
        dragButton_ = -1;
      }
    }
    if ((hovered || active) && ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.f)) {
      panX_ += io.MouseDelta.x;
      panY_ += io.MouseDelta.y;
    }
    if (hovered && io.MouseWheel != 0.f) {
      const float next = NextZoom(zoom_, io.MouseWheel > 0.f ? 1 : -1);
      if (next != zoom_) {
        // El píxel bajo el puntero se queda bajo el puntero.
        const float px = (io.MousePos.x - origin.x) / zoom;
        const float py = (io.MousePos.y - origin.y) / zoom;
        panX_ = io.MousePos.x - px * next - (areaMin.x + (size.x - static_cast<float>(width) * next) * 0.5f);
        panY_ = io.MousePos.y - py * next - (areaMin.y + (size.y - static_cast<float>(height) * next) * 0.5f);
        zoom_ = next;
      }
    }
    draw.PopClipRect();

    // Barra de estado: píxel y celda bajo el puntero y el zoom.
    ImGui::SetCursorScreenPos(ImVec2(areaMin.x, areaMax.y));
    std::string line;
    if (hover_) {
      char text[96];
      std::snprintf(text, sizeof(text), Strings::SHEET_PIXEL, hover_->x, hover_->y);
      line = text;
      if (const std::optional<std::size_t> cell = cellAt(*hover_)) {
        std::snprintf(text, sizeof(text), Strings::SHEET_CELL, static_cast<int>(*cell));
        line += text;
      }
    }
    char zoomText[48];
    std::snprintf(zoomText, sizeof(zoomText), Strings::SHEET_ZOOM, static_cast<double>(zoom));
    line += (line.empty() ? std::string() : std::string(Strings::SHEET_SEPARATOR)) + zoomText;
    ImGui::TextUnformatted(line.c_str());
    context.probe.MarkLastItem("characterlab.sheet.status_line");
  }
} // namespace AeCharacterLab
