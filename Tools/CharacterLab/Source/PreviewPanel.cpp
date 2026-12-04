#include "CharacterLab/Strings.h"
#include "CharacterLab/Workspace.h"
#include "Panels.h"

#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"
#include "ProjectGenerator/Text.h"

#include <SFML/Graphics/Sprite.hpp>

#include <imgui.h>
#include <imgui-SFML.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace AeCharacterLab {
  namespace {
    constexpr int MAX_ZOOM = 4; // el mayor de los zooms fijos
    constexpr int MAX_FIT_ZOOM = 16; // «Ajustar» no pasa de aquí: un rig de 16 px se ve a 256
    constexpr std::size_t MAX_ACTORS = 512; // acciones por vistas que se previsualizan a la vez
  } // namespace

  PreviewPanel::~PreviewPanel() { actors_.clear(); } // los actores retiran sus animadores del reloj, que se destruye después

  const AeEditor::PanelInfo &PreviewPanel::Info() const {
    static const AeEditor::PanelInfo info{PREVIEW_PANEL, Strings::PANEL_PREVIEW, AeEditor::DockSlot::Right,
                                          AeEditor::WorkspaceBit(AeEditor::Workspace::Characters), ImVec2(260.f, 220.f)};
    return info;
  }

  void PreviewPanel::Build(Workbench &bench) {
    actors_.clear();
    animations_.Clear();
    problem_.clear();
    // El candidato de la última validación si valió; si no, se rehacen los actores del que ya se veía.
    if (const CandidateCheck &check = bench.Check(); check.catalog && check.catalog != checked_) {
      checked_ = check.catalog;
      alone_ = check.catalog;
      alonePage_ = check.page;
      assembled_ = check.assembled;
      assembledPage_ = check.assembledPage;
      pages_.clear();
      together_.clear();
      if (check.assembled) {
        // Las páginas de las otras piezas, de la copia del candidato, una vez por validación; la de la hoja se dibuja desde la memoria.
        const std::string own = bench.Sheet() != nullptr ? bench.Sheet()->Part().id : std::string();
        for (const CandidateSlot &slot : check.slots) {
          if (slot.part == own) {
            continue;
          }
          together_ += (together_.empty() ? "" : ", ") + slot.slot + " = " + slot.part;
          const CharacterPart2D *art = assembled_->FindArt(slot.part);
          if (art == nullptr) {
            continue;
          }
          for (const CharacterRegion2D &region : art->regions) {
            if (region.page == assembledPage_ || pages_.contains(region.page) || region.page >= assembled_->Pages().size()) {
              continue;
            }
            const std::filesystem::path file = check.assembledContent / "Textures" / AeProject::Text::PathFromUtf8(assembled_->Pages()[region.page].texture);
            if (sf::Texture texture; texture.loadFromFile(file)) {
              pages_.emplace(region.page, std::move(texture));
            }
          }
        }
        together_ = std::string(Strings::PREVIEW_TOGETHER) + " " + together_;
      } else if (!check.assemblyProblem.empty()) {
        together_ = std::string(Strings::PREVIEW_ALONE) + " " + check.assemblyProblem;
      }
    }
    // Ensamblada con las otras piezas de su definición si vale y se pide (FAB-02); si no, la pieza sola.
    const bool assembled = assemble_ && assembled_ != nullptr;
    catalog_ = assembled ? assembled_ : alone_;
    page_ = assembled ? assembledPage_ : alonePage_;
    const CharacterRig2D *rig = catalog_ ? catalog_->RigOf(PREVIEW_DEFINITION) : nullptr;
    if (rig == nullptr) {
      problem_ = "the candidate has no preview definition with a 2D rig";
      return;
    }
    // Filas: las acciones del rig. Columnas: sus vistas dibujadas o, si se pide, todas las salidas del selector.
    actions_.clear();
    for (const auto &[action, clip] : rig->actions) {
      actions_.push_back(action);
    }
    views_.clear();
    if (!allViews_) {
      for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
        const auto view = static_cast<CharacterView>(v);
        if (std::ranges::any_of(actions_, [&](const std::string &action) { return rig->Pose(action, view) != nullptr; })) {
          views_.push_back(view);
        }
      }
    }
    if (views_.empty()) {
      views_ = rig->Outputs();
    }
    variants_.clear();
    channels_.clear();
    slot_ = bench.Sheet() != nullptr ? bench.Sheet()->Part().slot : std::string();
    if (bench.Sheet() != nullptr) {
      if (const CharacterPart *part = catalog_->Model().FindPart(bench.Sheet()->Part().id)) {
        variants_ = part->variants;
        channels_ = part->channels;
      }
    }
    if (std::ranges::find(variants_, variant_) == variants_.end()) {
      variant_ = variants_.empty() ? std::string() : variants_.front();
    }
    // Los colores elegidos siguen mientras la pieza tenga ese canal.
    std::erase_if(colors_, [&](const auto &entry) { return std::ranges::find(channels_, entry.first) == channels_.end(); });
    // Un actor y un grupo del reloj por acción y vista: cada uno avanza con su clip y el paso es un cuadro del suyo.
    AnimationGroup group = 1;
    for (const std::string &action : actions_) {
      for (const CharacterView view : views_) {
        if (actors_.size() == MAX_ACTORS) {
          break;
        }
        Actor actor;
        actor.sprite = std::make_unique<CharacterSprite2D>(catalog_, PREVIEW_DEFINITION, animations_, group);
        actor.group = group++;
        actor.action = action;
        actor.view = view;
        actor.sprite->SetView(view);
        CharacterProblems problems;
        if (!actor.sprite->SetAction(action, &problems) && !problems.empty()) {
          problem_ = DescribeCharacterProblem(problems.front());
        }
        const CharacterClip2D *clip = catalog_->ClipOf(*rig, action);
        actor.fps = clip != nullptr && clip->fps > 0.f ? clip->fps : 1.f;
        actors_.push_back(std::move(actor));
      }
    }
    Apply();
  }

  void PreviewPanel::Apply() {
    for (Actor &actor : actors_) {
      CharacterAppearance appearance = actor.sprite->Appearance();
      // Solo la pieza de la hoja: las otras de la vista ensamblada siguen con su variante por defecto y sin tinte.
      if (const auto own = appearance.slots.find(slot_); own != appearance.slots.end()) {
        own->second.variant = variant_;
        own->second.colors = colors_; // el compositor multiplica el arte de cada fragmento tintable por el color de su canal
      }
      CharacterProblems problems;
      if (!actor.sprite->ApplyAppearance(appearance, problems) && !problems.empty()) {
        problem_ = DescribeCharacterProblem(problems.front());
      }
    }
  }

  void PreviewPanel::Draw(AeEditor::PanelContext &context) {
    Workbench &bench = lab_->Update();
    const ImportSheet *sheet = bench.Sheet();
    if (sheet == nullptr || sheetSerial_ != bench.SheetSerial()) {
      // Otra hoja, o ninguna: los actores de la anterior se van.
      actors_.clear();
      animations_.Clear();
      catalog_.reset();
      checked_.reset();
      alone_.reset();
      assembled_.reset();
      pages_.clear();
      together_.clear();
      sheetSerial_ = bench.SheetSerial();
      if (sheet != nullptr) {
        const sf::Vector2u size(static_cast<unsigned>(sheet->Image().Width()), static_cast<unsigned>(sheet->Image().Height()));
        if (sheet_.resize(size)) {
          sheet_.update(sheet->Image().Bytes());
        }
      }
    }
    // Una validación nueva que vale trae otro catálogo: actores nuevos, una vez. Si falla, se siguen viendo los de la anterior.
    if (sheet != nullptr && bench.Checked() && bench.Check().catalog && bench.Check().catalog != checked_) {
      Build(bench);
    }
    if (sheet == nullptr || !catalog_) {
      AeEditor::Widgets::Hint(Strings::PREVIEW_NONE);
      return;
    }
    const CharacterRig2D *rig = catalog_->RigOf(PREVIEW_DEFINITION);
    if (rig == nullptr) {
      AeEditor::Widgets::Error(problem_);
      return;
    }

    // Controles: reproducir, avanzar un cuadro, reiniciar, zoom entero, vistas, sockets y variante.
    if (ImGui::Button(playing_ ? Strings::PREVIEW_PAUSE : Strings::PREVIEW_PLAY)) {
      playing_ = !playing_;
    }
    context.probe.MarkLastItem("characterlab.preview.play");
    ImGui::SameLine();
    ImGui::BeginDisabled(playing_);
    if (ImGui::Button(Strings::PREVIEW_STEP)) {
      for (Actor &actor : actors_) {
        animations_.AdvanceGroup(actor.group, 1.f / actor.fps);
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.preview.step");
    ImGui::SameLine();
    if (ImGui::Button(Strings::PREVIEW_RESTART)) {
      for (Actor &actor : actors_) {
        (void)actor.sprite->Restart();
      }
    }
    context.probe.MarkLastItem("characterlab.preview.restart");
    // «Ajustar» (0) llena el panel con un zoom entero; los fijos sirven para comparar con el juego.
    ImGui::RadioButton(Strings::ZOOM_FIT, &zoom_, 0);
    context.probe.MarkLastItem("characterlab.preview.zoom_fit");
    for (int zoom = 1; zoom <= MAX_ZOOM; ++zoom) {
      char label[32];
      std::snprintf(label, sizeof(label), Strings::ZOOM, zoom);
      ImGui::SameLine();
      ImGui::RadioButton(label, &zoom_, zoom);
    }
    context.probe.MarkLastItem("characterlab.preview.zoom");
    if (ImGui::Checkbox(Strings::PREVIEW_ALL_VIEWS, &allViews_)) {
      Build(bench);
      rig = catalog_ ? catalog_->RigOf(PREVIEW_DEFINITION) : nullptr;
      if (rig == nullptr) {
        return;
      }
    }
    context.probe.MarkLastItem("characterlab.preview.all_views");
    ImGui::SameLine();
    ImGui::Checkbox(Strings::PREVIEW_SOCKETS, &sockets_);
    context.probe.MarkLastItem("characterlab.preview.sockets");
    // Con las otras piezas de su definición, o sola: una pieza de delante (unos brazos) puede tapar la que se prepara.
    if (assembled_ != nullptr) {
      if (ImGui::Checkbox(Strings::PREVIEW_ASSEMBLE, &assemble_)) {
        Build(bench);
        rig = catalog_ ? catalog_->RigOf(PREVIEW_DEFINITION) : nullptr;
        if (rig == nullptr) {
          return;
        }
      }
      context.probe.MarkLastItem("characterlab.preview.assemble");
    }
    if (variants_.size() > 1) {
      ImGui::SetNextItemWidth(160.f * context.scale);
      if (ImGui::BeginCombo(Strings::PREVIEW_VARIANT, variant_.c_str())) {
        for (const std::string &variant : variants_) {
          if (ImGui::Selectable(variant.c_str(), variant == variant_)) {
            variant_ = variant;
            Apply();
          }
        }
        ImGui::EndCombo();
      }
      context.probe.MarkLastItem("characterlab.preview.variant");
    }
    // Un color por canal tintable de la pieza (04 §9.1): la vista previa lo aplica como lo haría la apariencia del juego.
    for (const std::string &channel : channels_) {
      const CharacterColor now = colors_.contains(channel) ? colors_.at(channel) : CharacterColor{};
      float rgb[3] = {static_cast<float>(now.r) / 255.f, static_cast<float>(now.g) / 255.f, static_cast<float>(now.b) / 255.f};
      if (ImGui::ColorEdit3((std::string(Strings::PREVIEW_CHANNEL) + " " + channel + "##channel-" + channel).c_str(), rgb, ImGuiColorEditFlags_NoInputs)) {
        const auto byte = [](float value) { return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.f, 1.f) * 255.f)); };
        colors_[channel] = CharacterColor{byte(rgb[0]), byte(rgb[1]), byte(rgb[2]), 255};
        Apply();
      }
      context.probe.MarkLastItem("characterlab.preview.channel." + channel);
      // El color principal, que se elige en las muestras de la paleta del panel Colores: así una paleta viste los canales.
      ImGui::SameLine();
      if (ImGui::SmallButton((std::string(Strings::PREVIEW_FROM_PRIMARY) + "##primary-" + channel).c_str())) {
        const Rgba primary = lab_->Tools().Primary();
        colors_[channel] = CharacterColor{primary.r, primary.g, primary.b, 255};
        Apply();
      }
      context.probe.MarkLastItem("characterlab.preview.channel." + channel + ".primary");
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", Strings::PREVIEW_FROM_PRIMARY_HINT);
      }
    }
    if (!together_.empty()) {
      AeEditor::Widgets::Hint(together_);
      context.probe.MarkLastItem("characterlab.preview.together");
    }
    if (bench.Checked() && !bench.Check().catalog) {
      AeEditor::Widgets::Warning(Strings::PREVIEW_FAILED);
    } else if (!bench.CheckCurrent()) {
      AeEditor::Widgets::Hint(Strings::PREVIEW_STALE);
    }
    if (!problem_.empty()) {
      AeEditor::Widgets::Error(problem_);
    }

    // El reloj de cada actor; las marcas se descartan: aquí solo se mira.
    if (playing_) {
      const float delta = std::min(ImGui::GetIO().DeltaTime, 0.25f);
      for (Actor &actor : actors_) {
        animations_.AdvanceGroup(actor.group, delta);
      }
    }
    for (Actor &actor : actors_) {
      (void)actor.sprite->TakeMarks();
    }

    // Composición en una textura a escala 1: una celda del lienzo del rig por actor, con los pies en su raíz.
    const int cellWidth = std::max(1, rig->canvas.x);
    const int cellHeight = std::max(1, rig->canvas.y);
    const int columns = std::max(1, static_cast<int>(views_.size()));
    const int rows = std::max(1, static_cast<int>(actions_.size()));
    const sf::Vector2u size(static_cast<unsigned>(cellWidth * columns), static_cast<unsigned>(cellHeight * rows));
    if (target_.getSize() != size && !target_.resize(size)) {
      AeEditor::Widgets::Error("CharacterLab could not create the preview texture");
      return;
    }
    target_.clear(sf::Color(56, 56, 60));
    for (std::size_t i = 0; i < actors_.size(); ++i) {
      Actor &actor = actors_[i];
      const int column = static_cast<int>(i % views_.size());
      const int row = static_cast<int>(i / views_.size());
      actor.sprite->SetFeet(sf::Vector2f(static_cast<float>(column * cellWidth + rig->root.x), static_cast<float>(row * cellHeight + rig->root.y)));
      for (const CharacterDrawFragment &fragment : actor.sprite->Fragments()) {
        // La pieza de la hoja, desde la memoria; las otras de la vista ensamblada, desde sus páginas.
        const auto other = pages_.find(fragment.page);
        if (fragment.page != page_ && other == pages_.end()) {
          continue;
        }
        const sf::Texture &texture = fragment.page == page_ ? sheet_ : other->second;
        sf::Sprite sprite(texture, sf::IntRect({fragment.rect.left, fragment.rect.top}, {fragment.rect.width, fragment.rect.height}));
        const float scale = fragment.scale;
        sprite.setScale(sf::Vector2f(fragment.flipped ? -scale : scale, scale));
        sprite.setPosition(fragment.flipped ? sf::Vector2f(fragment.position.x + static_cast<float>(fragment.rect.width) * scale, fragment.position.y)
                                            : fragment.position);
        sprite.setColor(sf::Color(fragment.color.r, fragment.color.g, fragment.color.b, fragment.color.a));
        target_.draw(sprite);
      }
    }
    target_.display();

    // La rejilla con los nombres de las vistas encima y los de las acciones a la izquierda.
    ImGui::BeginChild("##preview-grid", ImVec2(0.f, 0.f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    float labels = 0.f;
    for (const std::string &action : actions_) {
      labels = std::max(labels, ImGui::CalcTextSize(action.c_str()).x);
    }
    labels += 8.f * context.scale;
    const float line = ImGui::GetTextLineHeightWithSpacing();
    // Con «Ajustar», el mayor zoom entero con el que la rejilla cabe entera en el panel: un rig pequeño no se queda en una esquina.
    int fitted = zoom_;
    if (fitted == 0) {
      const ImVec2 room = ImGui::GetContentRegionAvail();
      const float across = (room.x - labels) / static_cast<float>(size.x);
      const float down = (room.y - line) / static_cast<float>(size.y);
      fitted = std::clamp(static_cast<int>(std::floor(std::min(across, down))), 1, MAX_FIT_ZOOM);
    }
    const float zoom = static_cast<float>(fitted);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 imageMin(start.x + labels, start.y + line);
    ImDrawList &draw = *ImGui::GetWindowDrawList();
    for (std::size_t c = 0; c < views_.size(); ++c) {
      draw.AddText(ImVec2(imageMin.x + static_cast<float>(c) * static_cast<float>(cellWidth) * zoom + 2.f, start.y), ImGui::GetColorU32(ImGuiCol_Text),
                   std::string(CharacterViewName(views_[c])).c_str());
    }
    for (std::size_t r = 0; r < actions_.size(); ++r) {
      draw.AddText(ImVec2(start.x, imageMin.y + static_cast<float>(r) * static_cast<float>(cellHeight) * zoom + 2.f), ImGui::GetColorU32(ImGuiCol_Text),
                   actions_[r].c_str());
    }
    ImGui::SetCursorScreenPos(imageMin);
    ImGui::Image(target_, sf::Vector2f(static_cast<float>(size.x) * zoom, static_cast<float>(size.y) * zoom));
    context.probe.MarkLastItem("characterlab.preview.grid");
    if (sockets_) {
      // Sockets de la pose actual y los pies del actor: donde el motor los pone, ya con el espejo.
      for (const Actor &actor : actors_) {
        const auto toScreen = [&](sf::Vector2f world) { return ImVec2(imageMin.x + world.x * zoom, imageMin.y + world.y * zoom); };
        for (const CharacterSocket2D &socket : rig->sockets) {
          if (const std::optional<sf::Vector2f> point = actor.sprite->Socket(socket.id)) {
            const ImVec2 p = toScreen(*point);
            draw.AddCircle(p, std::max(2.f, zoom * 1.5f), IM_COL32(0, 220, 255, 230));
          }
        }
        const ImVec2 feet = toScreen(actor.sprite->Feet());
        const float arm = std::max(3.f, zoom * 2.f);
        draw.AddLine(ImVec2(feet.x - arm, feet.y), ImVec2(feet.x + arm, feet.y), IM_COL32(255, 60, 200, 255), 1.5f);
        draw.AddLine(ImVec2(feet.x, feet.y - arm), ImVec2(feet.x, feet.y + arm), IM_COL32(255, 60, 200, 255), 1.5f);
      }
    }
    ImGui::EndChild();
  }
} // namespace AeCharacterLab
