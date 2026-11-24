#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/Strings.h"
#include "CharacterLab/Workspace.h"
#include "Panels.h"

#include "Editor/EditorApp.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"
#include "ProjectGenerator/Text.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>

namespace AeCharacterLab {
  namespace {
    constexpr std::size_t SHOWN_PROBLEMS = 8; // los primeros problemas del catálogo; el resto está en la Consola

    std::string ProjectLabel(const ProjectEntry &entry) {
      return entry.id + "  (" + entry.catalog.catalogId + "@" + entry.catalog.catalogVersion + ")";
    }
  } // namespace

  const AeEditor::PanelInfo &CharactersPanel::Info() const {
    static const AeEditor::PanelInfo info{CHARACTERS_PANEL, Strings::PANEL_CHARACTERS, AeEditor::DockSlot::Left,
                                          AeEditor::WorkspaceBit(AeEditor::Workspace::Characters), ImVec2(240.f, 200.f)};
    return info;
  }

  void CharactersPanel::Draw(AeEditor::PanelContext &context) {
    Workbench &bench = lab_->Update();
    if (bench.Root().empty()) {
      AeEditor::Widgets::Hint(Strings::NO_ROOT);
      return;
    }
    if (bench.Projects().empty()) {
      ImGui::TextWrapped("%s", Strings::NO_PROJECTS);
      return;
    }

    // Proyecto: solo los de la raíz que declaran catálogo de personajes.
    ImGui::TextUnformatted(Strings::PROJECT);
    const ProjectEntry *selected = bench.Selected();
    const std::string preview = selected != nullptr ? ProjectLabel(*selected) : Strings::PROJECT_NONE;
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool open = ImGui::BeginCombo("##project", preview.c_str(), ImGuiComboFlags_HeightLarge);
    context.probe.MarkLastItem("characterlab.project");
    if (open) {
      for (const ProjectEntry &entry : bench.Projects()) {
        if (ImGui::Selectable(ProjectLabel(entry).c_str(), selected != nullptr && selected->id == entry.id)) {
          problem_.clear();
          creating_ = false;
          lab_->Settle(); // lo que flota entra en el dibujo antes de guardarlo y cerrarlo
          (void)bench.Select(entry.id); // si el dibujo abierto no se pudo guardar, sigue elegido el anterior
        }
        context.probe.MarkLastItem("characterlab.project." + entry.id);
      }
      ImGui::EndCombo();
    }
    selected = bench.Selected();
    if (selected == nullptr) {
      return;
    }

    // Catálogo: el que abrió el Character System, o por qué no se pudo.
    const CatalogStatus &catalog = bench.Catalog();
    const std::string identity = selected->catalog.catalogId + "@" + selected->catalog.catalogVersion;
    if (catalog.catalog) {
      const CharacterModel &model = catalog.catalog->Model();
      ImGui::TextWrapped(Strings::CATALOG_OK, identity.c_str(), static_cast<int>(model.Definitions().size()), static_cast<int>(model.Parts().size()),
                         static_cast<int>(catalog.catalog->Rigs().size()));
    } else {
      char line[256];
      std::snprintf(line, sizeof(line), Strings::CATALOG_FAILED, identity.c_str());
      AeEditor::Widgets::Error(line);
      for (std::size_t i = 0; i < std::min(catalog.problems.size(), SHOWN_PROBLEMS); ++i) {
        ImGui::BulletText("%s", catalog.problems[i].c_str());
      }
    }
    context.probe.MarkLastItem("characterlab.catalog");

    // Dibujos del proyecto: un clic abre el dibujo; el que estaba abierto se guarda antes.
    ImGui::SeparatorText(Strings::DRAWINGS);
    if (bench.Drawings().empty()) {
      AeEditor::Widgets::Hint(Strings::NO_DRAWINGS);
    }
    for (const std::string &name : bench.Drawings()) {
      const bool isOpen = bench.Document() != nullptr && bench.DrawingName() == name;
      if (ImGui::Selectable(name.c_str(), isOpen) && !isOpen) {
        problem_.clear();
        creating_ = false;
        lab_->Settle();
        (void)bench.Open(name, problem_); // si falla, el dibujo anterior sigue abierto y aquí se dice por qué
      }
      context.probe.MarkLastItem("characterlab.drawing." + name);
    }

    if (ImGui::Button(Strings::NEW_DRAWING)) {
      creating_ = !creating_;
      problem_.clear();
      newName_.clear();
    }
    context.probe.MarkLastItem("characterlab.new");
    ImGui::SameLine();
    ImGui::BeginDisabled(bench.Document() == nullptr);
    if (ImGui::Button(Strings::CLOSE_DRAWING)) {
      problem_.clear();
      lab_->Settle();
      (void)bench.Close(problem_);
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.close");
    if (ImGui::Button(Strings::NEW_FROM_PNG)) {
      problem_.clear();
      creating_ = false;
      lab_->Settle();
      if (const auto file = lab_->App().PickFile(ImGui::GetWindowViewport()->PlatformHandle, Strings::PICK_PNG)) {
        (void)bench.CreateFromImage(*file, problem_);
      }
    }
    context.probe.MarkLastItem("characterlab.new_from_png");

    if (creating_) {
      AeEditor::Widgets::InputString(Strings::DRAWING_NAME, newName_);
      context.probe.MarkLastItem("characterlab.new.name");
      AeEditor::Widgets::Hint(Strings::DRAWING_NAME_RULE);
      ImGui::InputInt(Strings::DRAWING_WIDTH, &newWidth_);
      context.probe.MarkLastItem("characterlab.new.width");
      ImGui::InputInt(Strings::DRAWING_HEIGHT, &newHeight_);
      context.probe.MarkLastItem("characterlab.new.height");
      newWidth_ = std::clamp(newWidth_, 1, MAX_SIDE);
      newHeight_ = std::clamp(newHeight_, 1, MAX_SIDE);
      if (ImGui::Button(Strings::CREATE)) {
        problem_.clear();
        lab_->Settle();
        if (bench.Create(newName_, newWidth_, newHeight_, problem_)) {
          creating_ = false;
        }
      }
      context.probe.MarkLastItem("characterlab.new.create");
      ImGui::SameLine();
      if (ImGui::Button(Strings::CANCEL)) {
        creating_ = false;
        problem_.clear();
      }
      context.probe.MarkLastItem("characterlab.new.cancel");
    }
    if (!problem_.empty()) {
      AeEditor::Widgets::Error(problem_);
    }

    // Estado del dibujo abierto: dónde está y si ya está en el disco.
    if (const DrawingDocument *document = bench.Document()) {
      ImGui::Separator();
      ImGui::TextWrapped(Strings::DRAWING_OPEN, bench.DrawingName().c_str(), document->Width(), document->Height());
      AeEditor::Widgets::Hint(bench.Dirty() ? Strings::UNSAVED : Strings::SAVED);
      context.probe.MarkLastItem("characterlab.status");
      if (!bench.SaveProblem().empty()) {
        AeEditor::Widgets::Error(bench.SaveProblem());
      }
      // PNG del dibujo compuesto o de la capa activa, en la carpeta exports/ del proyecto.
      for (const bool layer : {false, true}) {
        if (layer) {
          ImGui::SameLine();
        }
        if (ImGui::Button(layer ? Strings::EXPORT_LAYER : Strings::EXPORT_DRAWING)) {
          problem_.clear();
          lab_->Settle();
          const std::optional<std::filesystem::path> file = bench.ExportImage(layer, problem_);
          exported_ = file ? AeProject::Text::PathToUtf8(*file) : std::string();
        }
        context.probe.MarkLastItem(layer ? "characterlab.export.layer" : "characterlab.export.drawing");
      }
      if (!exported_.empty()) {
        ImGui::TextWrapped(Strings::EXPORTED, exported_.c_str());
      }
      // Pieza desde el lienzo (04 §9.1): el dibujo pasa a la mesa como una hoja, por la misma puerta que una imagen importada.
      if (ImGui::Button(Strings::PART_FROM_CANVAS)) {
        problem_.clear();
        lab_->Settle();
        if (bench.SheetFromDrawing(problem_)) {
          lab_->App().ShowPanel(IMPORT_PANEL);
        }
      }
      context.probe.MarkLastItem("characterlab.part_from_canvas");
      // Por capas (FAB-03): cada capa visible es un fragmento, en el orden del dibujo. En su línea: el panel suele ser estrecho.
      if (ImGui::Button(Strings::PART_FROM_LAYERS)) {
        problem_.clear();
        lab_->Settle();
        if (bench.SheetFromLayers(problem_)) {
          lab_->App().ShowPanel(IMPORT_PANEL);
        }
      }
      context.probe.MarkLastItem("characterlab.part_from_layers");
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", Strings::PART_FROM_LAYERS_HINT);
      }
    }
  }
} // namespace AeCharacterLab
