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
#include <cmath>
#include <filesystem>
#include <optional>
#include <set>
#include <string>

namespace AeCharacterLab {
  namespace {
    ImVec4 ToImGui(Rgba color) {
      return ImVec4(static_cast<float>(color.r) / 255.f, static_cast<float>(color.g) / 255.f, static_cast<float>(color.b) / 255.f,
                    static_cast<float>(color.a) / 255.f);
    }

    std::uint8_t Channel(float value) { return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.f, 1.f) * 255.f)); }

    // Selector de un color con alfa; true si el autor lo cambió.
    bool ColorEditor(AeEditor::PanelContext &context, const char *label, const char *probe, Rgba &color) {
      float values[4] = {static_cast<float>(color.r) / 255.f, static_cast<float>(color.g) / 255.f, static_cast<float>(color.b) / 255.f,
                         static_cast<float>(color.a) / 255.f};
      const bool changed = ImGui::ColorEdit4(label, values, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf);
      context.probe.MarkLastItem(probe);
      if (changed) {
        color = Rgba{Channel(values[0]), Channel(values[1]), Channel(values[2]), Channel(values[3])};
      }
      return changed;
    }
  } // namespace

  const AeEditor::PanelInfo &ColorsPanel::Info() const {
    // A la izquierda, junto a Personajes: Capas sigue a la vista a la derecha mientras se eligen colores.
    static const AeEditor::PanelInfo info{COLORS_PANEL, Strings::PANEL_COLORS, AeEditor::DockSlot::Left,
                                          AeEditor::WorkspaceBit(AeEditor::Workspace::Characters), ImVec2(220.f, 160.f)};
    return info;
  }

  void ColorsPanel::Draw(AeEditor::PanelContext &context) {
    Workbench &bench = lab_->Update();
    Painter &painter = lab_->Tools();
    Rgba primary = painter.Primary();
    Rgba secondary = painter.Secondary();
    if (ColorEditor(context, Strings::COLOR_PRIMARY, "characterlab.color.primary", primary)) {
      painter.SetPrimary(primary);
    }
    if (ColorEditor(context, Strings::COLOR_SECONDARY, "characterlab.color.secondary", secondary)) {
      painter.SetSecondary(secondary);
    }
    if (ImGui::Button(Strings::COLOR_SWAP)) {
      painter.SwapColors();
    }
    context.probe.MarkLastItem("characterlab.color.swap");

    // Las paletas son del proyecto: sin proyecto elegido no hay ninguna.
    const ProjectEntry *project = bench.Selected();
    if (project == nullptr || bench.Palettes().empty()) {
      return;
    }
    const std::vector<Palette> &palettes = bench.Palettes();
    auto current = std::ranges::find(palettes, palette_, &Palette::name);
    if (current == palettes.end()) {
      current = palettes.begin();
      palette_ = current->name;
      swatch_ = -1;
    }
    ImGui::SeparatorText(Strings::PALETTE);
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool open = ImGui::BeginCombo("##palette", palette_.c_str());
    context.probe.MarkLastItem("characterlab.palette");
    if (open) {
      for (const Palette &palette : palettes) {
        if (ImGui::Selectable(palette.name.c_str(), palette.name == palette_)) {
          palette_ = palette.name;
          swatch_ = -1;
        }
        context.probe.MarkLastItem("characterlab.palette." + palette.name);
      }
      ImGui::EndCombo();
      current = std::ranges::find(palettes, palette_, &Palette::name);
    }
    const Palette shown = *current; // copia: guardar una paleta vuelve a leer la lista
    std::error_code error;
    if (!std::filesystem::exists(PalettesFolder(bench.Root(), project->id) / AeProject::Text::PathFromUtf8(shown.name + ".json"), error)) {
      AeEditor::Widgets::Hint(Strings::PALETTE_UNSAVED);
    }

    // Muestras: clic, color principal; clic derecho, secundario. La elegida se marca para «Quitar».
    const float side = ImGui::GetFrameHeight();
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const int perRow = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + spacing) / (side + spacing)));
    for (int i = 0; i < static_cast<int>(shown.colors.size()); ++i) {
      ImGui::PushID(i);
      if (i % perRow != 0) {
        ImGui::SameLine();
      }
      const Rgba color = shown.colors[static_cast<std::size_t>(i)];
      if (ImGui::ColorButton("##swatch", ToImGui(color), ImGuiColorEditFlags_AlphaPreviewHalf, ImVec2(side, side))) {
        painter.SetPrimary(color);
        swatch_ = i;
      }
      if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        painter.SetSecondary(color);
        swatch_ = i;
      }
      if (i == swatch_) {
        ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(255, 200, 0, 255), 0.f, 0, 2.f);
      }
      context.probe.MarkLastItem("characterlab.swatch." + std::to_string(i));
      ImGui::PopID();
    }
    AeEditor::Widgets::Hint(Strings::PALETTE_HINT);

    // Acciones: cada cambio se guarda en el proyecto en el acto.
    std::optional<Palette> store;
    if (ImGui::Button(Strings::PALETTE_ADD) && shown.colors.size() < MAX_PALETTE_COLORS) {
      store = shown;
      store->colors.push_back(painter.Primary());
    }
    context.probe.MarkLastItem("characterlab.palette.add");
    ImGui::SameLine();
    ImGui::BeginDisabled(swatch_ < 0 || swatch_ >= static_cast<int>(shown.colors.size()));
    if (ImGui::Button(Strings::PALETTE_REMOVE)) {
      store = shown;
      store->colors.erase(store->colors.begin() + swatch_);
      swatch_ = -1;
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.palette.remove");
    if (ImGui::Button(Strings::PALETTE_NEW)) {
      store = Palette{bench.NewPaletteName(Strings::PALETTE_NEW_NAME), {}};
    }
    context.probe.MarkLastItem("characterlab.palette.new");
    ImGui::SameLine();
    if (ImGui::Button(Strings::PALETTE_CLONE)) {
      store = Palette{bench.NewPaletteName(shown.name), shown.colors};
    }
    context.probe.MarkLastItem("characterlab.palette.clone");
    ImGui::SameLine();
    if (ImGui::Button(Strings::PALETTE_IMPORT)) {
      problem_.clear();
      if (const auto file = lab_->App().PickFile(ImGui::GetWindowViewport()->PlatformHandle, Strings::PICK_PALETTE)) {
        std::set<std::string> before;
        for (const Palette &palette : bench.Palettes()) {
          before.insert(palette.name);
        }
        if (bench.ImportPalette(*file, problem_)) {
          for (const Palette &palette : bench.Palettes()) {
            if (!before.contains(palette.name)) {
              palette_ = palette.name; // se elige la recién importada
              swatch_ = -1;
            }
          }
        }
      }
    }
    context.probe.MarkLastItem("characterlab.palette.import");
    ImGui::SameLine();
    if (ImGui::Button(Strings::PALETTE_EXPORT)) {
      problem_.clear();
      const std::optional<std::filesystem::path> file = bench.ExportPalette(shown, problem_);
      exported_ = file ? AeProject::Text::PathToUtf8(file->parent_path()) : std::string();
    }
    context.probe.MarkLastItem("characterlab.palette.export");
    if (store) {
      problem_.clear();
      if (bench.StorePalette(*store, problem_)) {
        palette_ = store->name;
      }
    }
    if (!problem_.empty()) {
      AeEditor::Widgets::Error(problem_);
    }
    if (!exported_.empty()) {
      ImGui::TextWrapped(Strings::EXPORTED, exported_.c_str());
    }
  }
} // namespace AeCharacterLab
