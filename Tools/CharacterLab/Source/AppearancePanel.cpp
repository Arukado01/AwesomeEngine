#include "CharacterLab/Inspection.h"
#include "CharacterLab/Strings.h"
#include "CharacterLab/Workspace.h"
#include "Panels.h"

#include "Editor/EditorApp.h"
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
    constexpr int MAX_FIT_ZOOM = 16; // «Ajustar» no pasa de aquí
    constexpr std::size_t SHOWN_PROBLEMS = 10; // los primeros problemas; el resto está en la Consola

    std::string Join(const std::vector<std::string> &values) {
      std::string text;
      for (const std::string &value : values) {
        text += (text.empty() ? "" : ", ") + value;
      }
      return text;
    }

    // Un rechazo en una línea: el slot y la regla que lo rechazan, y la explicación del Character System.
    std::string Rejection(const CharacterDefinition *definition, const CharacterProblem &problem) {
      const std::string slot = definition != nullptr ? SlotOf(*definition, problem) : std::string();
      char line[768];
      if (!slot.empty()) {
        std::snprintf(line, sizeof(line), Strings::APPEARANCE_REJECT_SLOT, slot.c_str(), problem.code.c_str(), problem.detail.c_str());
      } else {
        std::snprintf(line, sizeof(line), Strings::APPEARANCE_REJECT, problem.code.c_str(), problem.detail.c_str());
      }
      return line;
    }

    // De dónde sale una vista, como se enseña: dibujo propio, espejo de otra o sustituta autorizada (04 §6.2, paso 7).
    std::string SourceText(const std::optional<CharacterViewSource> &source) {
      if (!source) {
        return Strings::SOURCE_NONE;
      }
      if (source->Authored()) {
        return Strings::SOURCE_OWN;
      }
      char line[64];
      std::snprintf(line, sizeof(line), source->mirror ? Strings::SOURCE_MIRROR : Strings::SOURCE_FROM, std::string(CharacterViewName(source->from)).c_str());
      return line;
    }

    std::uint8_t Byte(float value) { return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.f, 1.f) * 255.f)); }

    // Una viñeta cuyo texto se ajusta al ancho de la columna: los problemas del Character System son largos.
    void WrappedBullet(const std::string &text) {
      ImGui::Bullet();
      ImGui::SameLine();
      ImGui::PushTextWrapPos(0.f);
      ImGui::TextUnformatted(text.c_str());
      ImGui::PopTextWrapPos();
    }

    // Una selección en una línea, para comparar una guardada con el actor: pieza, variante, colores y si está oculta.
    std::string SelectionText(const CharacterSelection *selection) {
      if (selection == nullptr) {
        return Strings::SAVED_EMPTY;
      }
      std::string text = selection->part + " (" + selection->variant + ")";
      for (const auto &[channel, color] : selection->colors) {
        text += ", " + channel + " " + color.ToString();
      }
      if (!selection->visible) {
        text += std::string(", ") + Strings::SAVED_HIDDEN;
      }
      return text;
    }

    // Qué cambia un paso de migración, como se enseña: definición, slot, pieza, variante o versión.
    const char *KindText(const std::string &kind) {
      if (kind == "definition") {
        return Strings::KIND_DEFINITION;
      }
      if (kind == "slot") {
        return Strings::KIND_SLOT;
      }
      if (kind == "part") {
        return Strings::KIND_PART;
      }
      if (kind == "variant") {
        return Strings::KIND_VARIANT;
      }
      return kind == "version" ? Strings::KIND_VERSION : kind.c_str();
    }

    // Los primeros problemas en viñetas y cuántos más hay.
    void ProblemList(const std::vector<std::string> &problems) {
      for (std::size_t i = 0; i < std::min(problems.size(), SHOWN_PROBLEMS); ++i) {
        WrappedBullet(problems[i]);
      }
      if (problems.size() > SHOWN_PROBLEMS) {
        ImGui::Text(Strings::MORE_PROBLEMS, static_cast<int>(problems.size() - SHOWN_PROBLEMS));
      }
    }
  } // namespace

  AppearancePanel::~AppearancePanel() {
    for (Actor &actor : actors_) {
      actor.sprites.clear(); // los sprites retiran sus animadores del reloj, que se destruye después
    }
  }

  const AeEditor::PanelInfo &AppearancePanel::Info() const {
    static const AeEditor::PanelInfo info{APPEARANCE_PANEL, Strings::PANEL_APPEARANCE, AeEditor::DockSlot::Center,
                                          AeEditor::WorkspaceBit(AeEditor::Workspace::Characters), ImVec2(520.f, 320.f)};
    return info;
  }

  void AppearancePanel::Adopt(const std::filesystem::path &root, const std::shared_ptr<const CharacterCatalog2D> &catalog) {
    const bool sameCatalog = catalog_ && catalog && root == root_ && catalog_->Model().CatalogId() == catalog->Model().CatalogId();
    catalog_ = catalog;
    root_ = root;
    pages_.clear();
    plan_.reset();
    publishProblems_.clear();
    problems_.clear();
    coverage_.clear();
    coverageProblems_.clear();
    coverageActor_ = -1;
    note_.clear();
    // La guardada abierta se validó con otro catálogo: se vuelve a abrir; la lista se relee.
    savedStale_ = true;
    opened_.reset();
    openedValid_.reset();
    openedProblems_.clear();
    proposal_.reset();
    migrationProblems_.clear();
    if (!sameCatalog) {
      saveMessage_.clear();
      saveProblem_.clear();
      migrationMessage_.clear();
      confirmReplace_ = false;
    }
    if (!catalog_) {
      for (Actor &actor : actors_) {
        actor.sprites.clear();
        actor.draft.reset();
      }
      animations_.Clear();
      definition_.clear();
      family_.clear();
      publishMessage_.clear();
      return;
    }
    if (sameCatalog && catalog_->RigOf(definition_) != nullptr) {
      // Otra versión del mismo catálogo, como la que nace al publicar: cada actor conserva su apariencia si valida en ella.
      std::string reset;
      for (std::size_t i = 0; i < actors_.size(); ++i) {
        Actor &actor = actors_[i];
        CharacterProblems problems;
        if (actor.draft && !actor.draft->Rebase(catalog_, problems)) {
          char line[256];
          std::snprintf(line, sizeof(line), Strings::APPEARANCE_RESET, catalog_->Identity().c_str(), static_cast<int>(i + 1));
          reset += (reset.empty() ? "" : " ") + std::string(line);
        }
        if (!actor.draft) {
          actor.draft = AppearanceDraft::Start(catalog_, definition_, problems);
        }
      }
      if (reset.empty()) {
        char line[256];
        std::snprintf(line, sizeof(line), Strings::APPEARANCE_REBASED, catalog_->Identity().c_str());
        note_ = line;
      } else {
        note_ = reset;
      }
      Rebuild();
    } else {
      // Otro catálogo: la primera definición con rig 2D, con su familia.
      definition_.clear();
      family_.clear();
      publishMessage_.clear();
      for (const CharacterDefinition &definition : catalog_->Model().Definitions()) {
        if (catalog_->RigOf(definition.id) != nullptr) {
          definition_ = definition.id;
          family_ = definition.family;
          break;
        }
      }
      Start();
    }
    ResetAccepts();
  }

  void AppearancePanel::Start() {
    problems_.clear();
    coverage_.clear();
    coverageProblems_.clear();
    coverageActor_ = -1;
    for (Actor &actor : actors_) {
      actor.sprites.clear();
      actor.draft.reset();
      CharacterProblems problems;
      if (catalog_ && !definition_.empty()) {
        actor.draft = AppearanceDraft::Start(catalog_, definition_, problems);
      }
      if (!actor.draft && !problems.empty() && problems_.empty()) {
        problems_.push_back(Rejection(nullptr, problems.front()));
      }
    }
    Rebuild();
  }

  void AppearancePanel::Rebuild() {
    for (Actor &actor : actors_) {
      actor.sprites.clear();
    }
    animations_.Clear();
    views_.clear();
    const CharacterRig2D *rig = catalog_ && !definition_.empty() ? catalog_->RigOf(definition_) : nullptr;
    if (rig == nullptr || rig->actions.empty()) {
      return;
    }
    // La acción elegida si el rig la tiene; si no, la primera. La vista, una de las salidas del selector, mejor S.
    if (!rig->actions.contains(action_)) {
      action_ = rig->actions.begin()->first;
    }
    const std::vector<CharacterView> outputs = rig->Outputs();
    if (std::ranges::find(outputs, view_) == outputs.end()) {
      view_ = std::ranges::find(outputs, CharacterView::S) != outputs.end() || outputs.empty() ? CharacterView::S : outputs.front();
    }
    views_ = allViews_ ? outputs : std::vector<CharacterView>{view_};
    const CharacterClip2D *clip = catalog_->ClipOf(*rig, action_);
    fps_ = clip != nullptr && clip->fps > 0.f ? clip->fps : 1.f;
    // Un grupo del reloj por actor: todas sus vistas van al mismo cuadro y el paso es un cuadro de su clip.
    for (std::size_t i = 0; i < actors_.size(); ++i) {
      Actor &actor = actors_[i];
      actor.group = static_cast<AnimationGroup>(i + 1);
      if (!actor.draft) {
        continue;
      }
      for (const CharacterView view : views_) {
        auto sprite = std::make_unique<CharacterSprite2D>(catalog_, definition_, animations_, actor.group);
        sprite->SetView(view);
        actor.sprites.push_back(std::move(sprite));
      }
      Equip(actor);
      for (const std::unique_ptr<CharacterSprite2D> &sprite : actor.sprites) {
        CharacterProblems problems;
        (void)sprite->SetAction(action_, &problems);
      }
    }
  }

  void AppearancePanel::Equip(Actor &actor) {
    if (!actor.draft) {
      return;
    }
    // ApplyAppearance no toca el reloj: cambiar el equipo a mitad de una acción conserva su cuadro (04 §6.2, paso 8).
    for (const std::unique_ptr<CharacterSprite2D> &sprite : actor.sprites) {
      CharacterProblems problems;
      if (!sprite->ApplyAppearance(actor.draft->Applied(), problems) && !problems.empty()) {
        problems_.push_back(Rejection(actor.draft->Definition(), problems.front()));
      }
    }
  }

  void AppearancePanel::ResetAccepts() {
    accepts_.clear();
    fallbacks_.clear();
    optional_.clear();
    plan_.reset();
    publishProblems_.clear();
    const CharacterDefinition *definition = catalog_ ? catalog_->Model().FindDefinition(definition_) : nullptr;
    if (definition == nullptr) {
      return;
    }
    for (const CharacterSlot &slot : definition->slots) {
      accepts_[slot.id] = std::set<std::string>(slot.accepts.begin(), slot.accepts.end());
      fallbacks_[slot.id] = slot.fallback;
    }
  }

  const sf::Texture *AppearancePanel::Page(std::size_t index) {
    if (const auto found = pages_.find(index); found != pages_.end()) {
      return found->second.get();
    }
    // Las del catálogo y las de sus importaciones viven en Content/Textures/ con la clave que dice el manifiesto.
    std::unique_ptr<sf::Texture> texture;
    if (catalog_ && index < catalog_->Pages().size()) {
      auto loaded = std::make_unique<sf::Texture>();
      if (loaded->loadFromFile(root_ / "Content" / "Textures" / AeProject::Text::PathFromUtf8(catalog_->Pages()[index].texture))) {
        texture = std::move(loaded);
      }
    }
    return pages_.emplace(index, std::move(texture)).first->second.get();
  }

  void AppearancePanel::Draw(AeEditor::PanelContext &context) {
    Workbench &bench = lab_->Update();
    if (bench.Root().empty() || bench.Selected() == nullptr || !bench.Catalog().catalog) {
      if (catalog_) {
        Adopt({}, nullptr);
      }
      if (bench.Root().empty()) {
        AeEditor::Widgets::Hint(Strings::NO_ROOT);
      } else if (bench.Selected() == nullptr) {
        AeEditor::Widgets::Hint(bench.Projects().empty() ? Strings::NO_PROJECTS : Strings::PROJECT_NONE);
      } else {
        AeEditor::Widgets::Warning(Strings::APPEARANCE_NO_CATALOG);
      }
      return;
    }
    if (bench.Catalog().catalog != catalog_ || bench.Root() != root_) {
      Adopt(bench.Root(), bench.Catalog().catalog);
      variant_.plan.reset(); // lo preparado era contra la versión anterior
    }
    if (definition_.empty()) {
      AeEditor::Widgets::Hint(Strings::APPEARANCE_NO_DEFINITION);
      return;
    }

    ImGui::BeginChild("##appearance-controls", ImVec2(360.f * context.scale, 0.f), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);
    Definitions(context, bench);
    // El actor que se edita; el otro sigue con lo suyo.
    for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
      char label[32];
      std::snprintf(label, sizeof(label), Strings::APPEARANCE_ACTOR, i + 1);
      if (i > 0) {
        ImGui::SameLine();
      }
      if (ImGui::RadioButton(label, actor_ == i) && actor_ != i) {
        actor_ = i;
        problems_.clear();
      }
      context.probe.MarkLastItem("characterlab.appearance.actor." + std::to_string(i));
    }
    AeEditor::Widgets::Hint(Strings::APPEARANCE_ACTORS_HINT);
    if (!note_.empty()) {
      AeEditor::Widgets::Hint(note_);
      context.probe.MarkLastItem("characterlab.appearance.note");
    }
    Actor &actor = actors_[static_cast<std::size_t>(actor_)];
    if (ImGui::BeginTabBar("##appearance-steps")) {
      const auto tab = [&](const char *label, const char *probe, auto &&body) {
        const bool open = ImGui::BeginTabItem(label);
        context.probe.MarkLastItem(probe);
        if (open) {
          body();
          ImGui::EndTabItem();
        }
      };
      tab(Strings::APPEARANCE_TAB_LOOK, "characterlab.appearance.tab.look", [&] { Slots(context, actor); });
      tab(Strings::APPEARANCE_TAB_COVERAGE, "characterlab.appearance.tab.coverage", [&] { Coverages(context, actor); });
      tab(Strings::APPEARANCE_TAB_ACCEPT, "characterlab.appearance.tab.accept", [&] { Accept(context, bench); });
      tab(Strings::APPEARANCE_TAB_SAVED, "characterlab.appearance.tab.saved", [&] { Saved(context, bench, actor); });
      ImGui::EndTabBar();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##appearance-stage", ImVec2(0.f, 0.f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    Stage(context);
    ImGui::EndChild();
  }

  void AppearancePanel::Choose(const std::string &definition) {
    const CharacterDefinition *found = catalog_ ? catalog_->Model().FindDefinition(definition) : nullptr;
    if (found == nullptr || catalog_->RigOf(definition) == nullptr) {
      return;
    }
    definition_ = found->id;
    family_ = found->family;
    Start();
    ResetAccepts();
  }

  void AppearancePanel::Definitions(AeEditor::PanelContext &context, Workbench &bench) {
    // Familia y definición (04 §6.2, paso 4): las definiciones con rig 2D, agrupadas por la familia que declaran.
    std::vector<std::string> families;
    for (const CharacterDefinition &definition : catalog_->Model().Definitions()) {
      if (catalog_->RigOf(definition.id) != nullptr && std::ranges::find(families, definition.family) == families.end()) {
        families.push_back(definition.family);
      }
    }
    if (families.size() > 1) {
      ImGui::SetNextItemWidth(200.f * context.scale);
      if (ImGui::BeginCombo(Strings::APPEARANCE_FAMILY, family_.c_str())) {
        for (const std::string &family : families) {
          if (ImGui::Selectable(family.c_str(), family == family_) && family != family_) {
            // La primera definición de esa familia.
            for (const CharacterDefinition &definition : catalog_->Model().Definitions()) {
              if (definition.family == family && catalog_->RigOf(definition.id) != nullptr) {
                Choose(definition.id);
                break;
              }
            }
          }
          context.probe.MarkLastItem("characterlab.appearance.family." + family);
        }
        ImGui::EndCombo();
      }
      context.probe.MarkLastItem("characterlab.appearance.family");
    }
    ImGui::SetNextItemWidth(200.f * context.scale);
    if (ImGui::BeginCombo(Strings::APPEARANCE_DEFINITION, definition_.c_str())) {
      for (const CharacterDefinition &definition : catalog_->Model().Definitions()) {
        if (definition.family != family_ || catalog_->RigOf(definition.id) == nullptr) {
          continue;
        }
        if (ImGui::Selectable(definition.id.c_str(), definition.id == definition_) && definition.id != definition_) {
          Choose(definition.id);
        }
        context.probe.MarkLastItem("characterlab.appearance.definition." + definition.id);
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.appearance.definition");

    // Otra variante de la familia (5E.4, 04 §11): otra definición, con el rig de su proyección y las piezas dibujadas para ella.
    const bool open = ImGui::CollapsingHeader(Strings::VARIANT_NEW);
    context.probe.MarkLastItem("characterlab.appearance.variant");
    if (!open) {
      return;
    }
    char line[512];
    AeEditor::Widgets::Hint(Strings::VARIANT_HINT);
    ImGui::SetNextItemWidth(180.f * context.scale);
    if (AeEditor::Widgets::InputString("##variant-id", variantId_, 0, Strings::VARIANT_ID)) {
      variant_.plan.reset();
    }
    context.probe.MarkLastItem("characterlab.appearance.variant.id");
    ImGui::SetNextItemWidth(220.f * context.scale);
    if (ImGui::BeginCombo(Strings::VARIANT_RIG, variantRig_.empty() ? Strings::VARIANT_RIG_PICK : variantRig_.c_str())) {
      for (const CharacterRig2D &rig : catalog_->Rigs()) {
        std::snprintf(line, sizeof(line), Strings::VARIANT_RIG_LINE, rig.id.c_str(), rig.projection.c_str());
        if (ImGui::Selectable(line, rig.id == variantRig_)) {
          variantRig_ = rig.id;
          variant_.plan.reset();
        }
        context.probe.MarkLastItem("characterlab.appearance.variant.rig." + rig.id);
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.appearance.variant.rig");
    ImGui::BeginDisabled(variantId_.empty() || variantRig_.empty() || variant_.plan.has_value());
    if (ImGui::Button(Strings::VARIANT_PREPARE)) {
      variant_ = {};
      variantLines_.clear();
      variant_.plan = bench.PlanVariant(definition_, variantId_, variantRig_, variant_.problems);
      if (variant_.plan) {
        std::snprintf(line, sizeof(line), Strings::VARIANT_PLAN, variant_.plan->newDefinition.c_str(), variant_.plan->to.catalogId.c_str(),
                      variant_.plan->to.catalogVersion.c_str(), variant_.plan->from.catalogVersion.c_str(), family_.c_str(), variantRig_.c_str());
        variantLines_.push_back(line);
        for (const SlotChange &slot : variant_.plan->slots) {
          if (slot.accepts.empty()) {
            std::snprintf(line, sizeof(line), Strings::VARIANT_SLOT_EMPTY, slot.slot.c_str());
          } else if (slot.required.value_or(false)) {
            std::snprintf(line, sizeof(line), Strings::VARIANT_SLOT_REQUIRED, slot.slot.c_str(), Join(slot.accepts).c_str(), slot.fallback.c_str());
          } else {
            std::snprintf(line, sizeof(line), Strings::VARIANT_SLOT, slot.slot.c_str(), Join(slot.accepts).c_str());
          }
          variantLines_.push_back(line);
        }
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.appearance.variant.prepare");
    if (variant_.plan && !variantLines_.empty()) {
      ImGui::TextWrapped("%s", variantLines_.front().c_str());
      context.probe.MarkLastItem("characterlab.appearance.variant.plan");
      for (std::size_t i = 1; i < variantLines_.size(); ++i) {
        WrappedBullet(variantLines_[i]);
      }
    }
    ConfirmPublish(context, *lab_, bench, variant_, "characterlab.appearance.variant");
  }

  void AppearancePanel::Slots(AeEditor::PanelContext &context, Actor &actor) {
    if (!actor.draft) {
      for (const std::string &problem : problems_) {
        AeEditor::Widgets::Error(problem);
      }
      return;
    }
    AppearanceDraft &draft = *actor.draft;
    const CharacterDefinition *definition = draft.Definition();
    if (definition == nullptr) {
      return;
    }
    // Por slot (04 §6.2, pasos 5 y 6): pieza, variante, un color por canal y visibilidad. Se validan al aplicar.
    for (const CharacterSlot &slot : definition->slots) {
      ImGui::PushID(slot.id.c_str());
      const std::string probe = "characterlab.appearance.slot." + slot.id;
      char title[160];
      std::snprintf(title, sizeof(title), slot.required ? Strings::APPEARANCE_REQUIRED : Strings::APPEARANCE_OPTIONAL, slot.id.c_str());
      ImGui::SeparatorText(title);
      const auto selection = [&]() -> const CharacterSelection * {
        const auto found = draft.Editing().slots.find(slot.id);
        return found != draft.Editing().slots.end() ? &found->second : nullptr;
      };
      ImGui::SetNextItemWidth(180.f * context.scale);
      if (ImGui::BeginCombo(Strings::APPEARANCE_PART, selection() != nullptr ? selection()->part.c_str() : Strings::APPEARANCE_NO_PART)) {
        if (!slot.required) {
          if (ImGui::Selectable(Strings::APPEARANCE_NO_PART, selection() == nullptr)) {
            draft.SetPart(slot.id, "");
          }
          context.probe.MarkLastItem(probe + ".part.none");
        }
        for (const std::string &part : slot.accepts) {
          if (ImGui::Selectable(part.c_str(), selection() != nullptr && selection()->part == part)) {
            draft.SetPart(slot.id, part);
          }
          context.probe.MarkLastItem(probe + ".part." + part);
        }
        ImGui::EndCombo();
      }
      context.probe.MarkLastItem(probe + ".part");
      const CharacterSelection *chosen = selection();
      const CharacterPart *part = chosen != nullptr ? catalog_->Model().FindPart(chosen->part) : nullptr;
      if (part != nullptr) {
        if (part->variants.size() > 1) {
          ImGui::SetNextItemWidth(180.f * context.scale);
          if (ImGui::BeginCombo(Strings::PREVIEW_VARIANT, chosen->variant.c_str())) {
            for (const std::string &variant : part->variants) {
              if (ImGui::Selectable(variant.c_str(), variant == chosen->variant)) {
                draft.SetVariant(slot.id, variant);
              }
              context.probe.MarkLastItem(probe + ".variant." + variant);
            }
            ImGui::EndCombo();
          }
          context.probe.MarkLastItem(probe + ".variant");
        }
        // Un color por canal tintable; «Color principal» toma la muestra elegida en la paleta del panel Colores.
        for (const std::string &channel : part->channels) {
          const auto color = selection()->colors.find(channel);
          const CharacterColor now = color != selection()->colors.end() ? color->second : CharacterColor{};
          float rgb[3] = {static_cast<float>(now.r) / 255.f, static_cast<float>(now.g) / 255.f, static_cast<float>(now.b) / 255.f};
          if (ImGui::ColorEdit3((std::string(Strings::PREVIEW_CHANNEL) + " " + channel + "##channel-" + channel).c_str(), rgb, ImGuiColorEditFlags_NoInputs)) {
            draft.SetColor(slot.id, channel, CharacterColor{Byte(rgb[0]), Byte(rgb[1]), Byte(rgb[2]), 255});
          }
          context.probe.MarkLastItem(probe + ".channel." + channel);
          ImGui::SameLine();
          if (ImGui::SmallButton((std::string(Strings::PREVIEW_FROM_PRIMARY) + "##primary-" + channel).c_str())) {
            const Rgba primary = lab_->Tools().Primary();
            draft.SetColor(slot.id, channel, CharacterColor{primary.r, primary.g, primary.b, 255});
          }
          context.probe.MarkLastItem(probe + ".channel." + channel + ".primary");
          if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", Strings::PREVIEW_FROM_PRIMARY_HINT);
          }
        }
        // La visibilidad se puede pedir siempre; si la pieza no se puede ocultar, «Aplicar» lo rechaza con su slot y su regla.
        bool visible = selection()->visible;
        if (ImGui::Checkbox(Strings::APPEARANCE_VISIBLE, &visible)) {
          draft.SetVisible(slot.id, visible);
        }
        context.probe.MarkLastItem(probe + ".visible");
        if (!part->visibilityEditable && ImGui::IsItemHovered()) {
          ImGui::SetTooltip("%s", Strings::APPEARANCE_LOCKED);
        }
      }
      ImGui::PopID();
    }

    // «Aplicar» valida el conjunto con el Character System; «Cancelar» vuelve a lo último aplicado (04 §6.2, paso 6).
    ImGui::Separator();
    ImGui::BeginDisabled(!draft.Dirty());
    if (ImGui::Button(Strings::APPEARANCE_APPLY)) {
      problems_.clear();
      CharacterProblems problems;
      if (draft.Apply(problems)) {
        Equip(actor);
        coverage_.clear();
        coverageActor_ = -1;
      } else {
        for (const CharacterProblem &problem : problems) {
          problems_.push_back(Rejection(definition, problem));
        }
      }
    }
    context.probe.MarkLastItem("characterlab.appearance.apply");
    ImGui::SameLine();
    if (ImGui::Button(Strings::CANCEL)) {
      draft.Cancel();
      problems_.clear();
    }
    context.probe.MarkLastItem("characterlab.appearance.cancel");
    ImGui::EndDisabled();
    if (draft.Dirty()) {
      AeEditor::Widgets::Hint(Strings::APPEARANCE_PENDING);
      context.probe.MarkLastItem("characterlab.appearance.pending");
    }
    if (!problems_.empty()) {
      AeEditor::Widgets::Error(Strings::APPEARANCE_REJECTED);
      context.probe.MarkLastItem("characterlab.appearance.problems");
      ProblemList(problems_);
    }
  }

  void AppearancePanel::Coverages(AeEditor::PanelContext &context, Actor &actor) {
    AeEditor::Widgets::Hint(Strings::APPEARANCE_COVERAGE_HINT);
    ImGui::BeginDisabled(!actor.draft);
    if (ImGui::Button(Strings::APPEARANCE_COVERAGE) && actor.draft) {
      coverageProblems_.clear();
      coverage_ = Coverage(*catalog_, actor.draft->Applied(), coverageProblems_);
      coverageActor_ = actor_;
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.appearance.coverage");
    if (coverageActor_ < 0) {
      return;
    }
    // El resumen y una fila por acción con su clip: de dónde sale cada vista del selector (04 §6.2, paso 9).
    int own = 0;
    int mirrored = 0;
    int substitutes = 0;
    std::size_t views = 0;
    for (const CoverageRow &row : coverage_) {
      views = std::max(views, row.cells.size());
      for (const CoverageCell &cell : row.cells) {
        own += cell.source && cell.source->Authored() ? 1 : 0;
        mirrored += cell.source && cell.source->mirror ? 1 : 0;
        substitutes += cell.source && !cell.source->Authored() && !cell.source->mirror ? 1 : 0;
      }
    }
    char line[256];
    if (coverageProblems_.empty()) {
      std::snprintf(line, sizeof(line), Strings::APPEARANCE_COVERAGE_OK, coverageActor_ + 1, static_cast<int>(coverage_.size()), static_cast<int>(views), own, mirrored,
                    substitutes);
      ImGui::TextWrapped("%s", line);
    } else {
      std::snprintf(line, sizeof(line), Strings::APPEARANCE_COVERAGE_FAILED, coverageActor_ + 1);
      AeEditor::Widgets::Error(line);
      ProblemList(coverageProblems_);
    }
    context.probe.MarkLastItem("characterlab.appearance.coverage.result");
    for (const CoverageRow &row : coverage_) {
      std::snprintf(line, sizeof(line), Strings::APPEARANCE_COVERAGE_ROW, row.action.c_str(), row.clip.c_str(), row.frames);
      ImGui::TextUnformatted(line);
      std::string cells;
      for (const CoverageCell &cell : row.cells) {
        cells += (cells.empty() ? "" : "  ·  ") + std::string(CharacterViewName(cell.view)) + " " + SourceText(cell.source);
      }
      ImGui::Indent();
      ImGui::TextWrapped("%s", cells.c_str());
      ImGui::Unindent();
    }
  }

  void AppearancePanel::Accept(AeEditor::PanelContext &context, Workbench &bench) {
    const CharacterDefinition *definition = catalog_->Model().FindDefinition(definition_);
    if (definition == nullptr) {
      return;
    }
    AeEditor::Widgets::Hint(Strings::APPEARANCE_ACCEPT_HINT);
    // Por slot: lo que ya admite, marcado y fijo, y las piezas publicadas que encajan (slot, familia y rig), para marcarlas.
    std::vector<SlotChange> changes;
    for (const CharacterSlot &slot : definition->slots) {
      ImGui::PushID(slot.id.c_str());
      ImGui::SeparatorText(slot.id.c_str());
      std::vector<std::string> options = slot.accepts;
      for (const std::string &part : CompatibleParts(*catalog_, *definition, slot.id)) {
        if (std::ranges::find(options, part) == options.end()) {
          options.push_back(part);
        }
      }
      std::set<std::string> &marked = accepts_[slot.id];
      for (const std::string &option : options) {
        const bool published = std::ranges::find(slot.accepts, option) != slot.accepts.end();
        bool on = published || marked.contains(option);
        ImGui::BeginDisabled(published);
        if (ImGui::Checkbox(option.c_str(), &on)) {
          if (on) {
            marked.insert(option);
          } else {
            marked.erase(option);
          }
          plan_.reset();
          publishProblems_.clear();
        }
        ImGui::EndDisabled();
        context.probe.MarkLastItem("characterlab.appearance.accept." + slot.id + "." + option);
      }
      if (options.size() == slot.accepts.size()) {
        AeEditor::Widgets::Hint(Strings::APPEARANCE_NO_COMPATIBLE);
      }
      // Lo que se publicaría: primero lo admitido, en su orden, y después lo marcado, en el del catálogo.
      SlotChange change;
      change.slot = slot.id;
      change.fallback = slot.fallback;
      for (const std::string &option : options) {
        if (std::ranges::find(slot.accepts, option) != slot.accepts.end() || marked.contains(option)) {
          change.accepts.push_back(option);
        }
      }
      // Adjunto obligatorio u opcional (04 §12.1, 5D.3): un slot obligatorio puede pasar a opcional; al revés es un cambio MAJOR.
      bool required = slot.required && !optional_.contains(slot.id);
      ImGui::BeginDisabled(!slot.required);
      if (ImGui::Checkbox(Strings::ACCEPT_REQUIRED, &required)) {
        if (required) {
          optional_.erase(slot.id);
        } else {
          optional_.insert(slot.id);
        }
        plan_.reset();
        publishProblems_.clear();
      }
      ImGui::EndDisabled();
      context.probe.MarkLastItem("characterlab.appearance.required." + slot.id);
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", Strings::ACCEPT_REQUIRED_HINT);
      }
      if (slot.required && !required) {
        change.required = false;
      }
      // La reserva de un slot obligatorio, entre lo que admitirá.
      if (slot.required && required) {
        std::string &fallback = fallbacks_[slot.id];
        ImGui::SetNextItemWidth(180.f * context.scale);
        if (ImGui::BeginCombo(Strings::APPEARANCE_FALLBACK, fallback.c_str())) {
          for (const std::string &part : change.accepts) {
            if (ImGui::Selectable(part.c_str(), part == fallback) && part != fallback) {
              fallback = part;
              plan_.reset();
              publishProblems_.clear();
            }
            context.probe.MarkLastItem("characterlab.appearance.fallback." + slot.id + "." + part);
          }
          ImGui::EndCombo();
        }
        context.probe.MarkLastItem("characterlab.appearance.fallback." + slot.id);
        change.fallback = fallback;
      }
      if (change.accepts != slot.accepts || change.fallback != slot.fallback || change.required.has_value()) {
        changes.push_back(std::move(change));
      }
      ImGui::PopID();
    }

    // Publicar (04 §6.3): una versión MINOR con el protocolo de escritores; el plan ya trae la versión validada entera.
    ImGui::Separator();
    ImGui::BeginDisabled(changes.empty() || plan_.has_value());
    if (ImGui::Button(Strings::APPEARANCE_PUBLISH)) {
      publishProblems_.clear();
      publishMessage_.clear();
      plan_ = bench.PlanDefinitionPublish(definition_, changes, publishProblems_);
      scrollToPublish_ = true;
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.appearance.publish");
    if (plan_) {
      char line[512];
      std::snprintf(line, sizeof(line), Strings::APPEARANCE_PUBLISH_PLAN, plan_->definition.c_str(), plan_->to.catalogId.c_str(), plan_->to.catalogVersion.c_str(),
                    plan_->from.catalogVersion.c_str());
      ImGui::TextWrapped("%s", line);
      context.probe.MarkLastItem("characterlab.appearance.publish.plan");
      for (const SlotChange &change : plan_->slots) {
        const CharacterSlot *before = definition->FindSlot(change.slot);
        std::vector<std::string> added;
        for (const std::string &part : change.accepts) {
          if (before == nullptr || std::ranges::find(before->accepts, part) == before->accepts.end()) {
            added.push_back(part);
          }
        }
        if (!added.empty()) {
          std::snprintf(line, sizeof(line), Strings::APPEARANCE_PUBLISH_SLOT, change.slot.c_str(), Join(change.accepts).c_str(), Join(added).c_str());
          WrappedBullet(line);
        }
        if (before != nullptr && change.fallback != before->fallback) {
          std::snprintf(line, sizeof(line), Strings::APPEARANCE_PUBLISH_FALLBACK, change.slot.c_str(), change.fallback.c_str());
          WrappedBullet(line);
        }
        if (change.required && !*change.required) {
          std::snprintf(line, sizeof(line), Strings::ACCEPT_BECOMES_OPTIONAL, change.slot.c_str());
          WrappedBullet(line);
        }
      }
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
          publishResult_ = bench.PublishDefinition(*generator, *plan_);
          if (publishResult_.ok) {
            std::snprintf(line, sizeof(line), Strings::PUBLISHED, plan_->to.catalogId.c_str(), plan_->to.catalogVersion.c_str(), plan_->project.c_str());
            publishMessage_ = line;
          } else {
            publishMessage_ = publishResult_.message;
          }
          lab_->App().View().Refresh(); // el descriptor cambió: la sesión abre la versión nueva y los actores pasan a ella
        }
        plan_.reset();
        scrollToPublish_ = true;
      }
      context.probe.MarkLastItem("characterlab.appearance.publish.confirm");
      ImGui::SameLine();
      if (ImGui::Button(Strings::CANCEL)) {
        plan_.reset();
      }
      context.probe.MarkLastItem("characterlab.appearance.publish.cancel");
    }
    if (!publishProblems_.empty()) {
      AeEditor::Widgets::Error(Strings::PUBLISH_FAILED);
      context.probe.MarkLastItem("characterlab.appearance.publish.problems");
      ProblemList(publishProblems_);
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
      context.probe.MarkLastItem("characterlab.appearance.publish.result");
    }
    if (scrollToPublish_) {
      ImGui::SetScrollHereY(1.f); // la columna puede no caber entera
      scrollToPublish_ = false;
    }
  }

  void AppearancePanel::Open(Workbench &bench, const std::string &name) {
    opened_ = bench.OpenAppearance(name);
    openedValid_.reset();
    openedProblems_.clear();
    proposal_.reset();
    migrationProblems_.clear();
    migrationMessage_.clear();
    if (!opened_->appearance || !catalog_) {
      return;
    }
    // Solo se compara y se aplica lo que valida con la versión actual; con otra versión, primero se migra (04 §6.3).
    const CharacterAppearance &saved = *opened_->appearance;
    if (saved.catalogId == catalog_->Model().CatalogId() && saved.catalogVersion == catalog_->Model().CatalogVersion()) {
      CharacterProblems problems;
      openedValid_ = catalog_->Model().Validate(saved, problems);
      for (const CharacterProblem &problem : problems) {
        openedProblems_.push_back(Rejection(catalog_->Model().FindDefinition(saved.definition), problem));
      }
    }
  }

  void AppearancePanel::Saved(AeEditor::PanelContext &context, Workbench &bench, Actor &actor) {
    const ProjectEntry *project = bench.Selected();
    if (!actor.draft || project == nullptr) {
      return;
    }
    if (savedStale_) {
      saved_ = bench.SavedAppearances();
      savedStale_ = false;
    }
    char line[512];
    // Guardar lo aplicado al actor (04 §6.2, paso 10): solo IDs lógicos, en un slot de SaveManager que el juego lee sin CharacterLab.
    AeEditor::Widgets::Hint(Strings::SAVE_HINT);
    ImGui::SetNextItemWidth(180.f * context.scale);
    if (AeEditor::Widgets::InputString(Strings::SAVE_NAME, saveName_)) {
      confirmReplace_ = false;
      saveMessage_.clear();
      saveProblem_.clear();
    }
    context.probe.MarkLastItem("characterlab.appearance.save.name");
    const auto save = [&](bool replace) {
      saveMessage_.clear();
      saveProblem_ = bench.SaveAppearance(saveName_, actor.draft->Applied(), replace);
      confirmReplace_ = false;
      savedStale_ = true;
      if (saveProblem_.empty()) {
        std::string ignored;
        std::snprintf(line, sizeof(line), Strings::SAVED_AS, AppearanceSlot(project->id, saveName_, ignored).c_str());
        saveMessage_ = line;
      }
    };
    ImGui::SameLine();
    ImGui::BeginDisabled(saveName_.empty() || confirmReplace_);
    if (ImGui::Button(Strings::SAVE)) {
      std::string problem;
      saveMessage_.clear();
      saveProblem_.clear();
      if (AppearanceSlot(project->id, saveName_, problem).empty()) {
        saveProblem_ = problem;
      } else if (std::ranges::find(saved_, saveName_) != saved_.end()) {
        confirmReplace_ = true; // sustituir una guardada se confirma
      } else {
        save(false);
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.appearance.save");
    if (actor.draft->Dirty()) {
      AeEditor::Widgets::Hint(Strings::SAVE_PENDING);
    }
    if (confirmReplace_) {
      AeEditor::Widgets::Warning(Strings::SAVE_EXISTS);
      if (ImGui::Button(Strings::SAVE_REPLACE)) {
        save(true);
      }
      context.probe.MarkLastItem("characterlab.appearance.save.replace");
      ImGui::SameLine();
      if (ImGui::Button(Strings::CANCEL)) {
        confirmReplace_ = false;
      }
      context.probe.MarkLastItem("characterlab.appearance.save.cancel");
    }
    if (!saveProblem_.empty()) {
      AeEditor::Widgets::Error(saveProblem_);
      context.probe.MarkLastItem("characterlab.appearance.save.problem");
    }
    if (!saveMessage_.empty()) {
      ImGui::TextWrapped("%s", saveMessage_.c_str());
      context.probe.MarkLastItem("characterlab.appearance.save.result");
    }

    // Las guardadas del proyecto: abrir una, compararla con el actor y aplicarla, o migrarla si es de otra versión del catálogo.
    ImGui::SeparatorText(Strings::SAVED_LIST);
    if (saved_.empty()) {
      AeEditor::Widgets::Hint(Strings::SAVED_NONE);
    }
    for (const std::string &name : saved_) {
      if (ImGui::Selectable(name.c_str(), opened_ && opened_->name == name)) {
        Open(bench, name);
      }
      context.probe.MarkLastItem("characterlab.appearance.saved." + name);
    }
    if (!opened_) {
      return;
    }
    ImGui::Separator();
    if (!opened_->appearance) {
      AeEditor::Widgets::Error(Strings::SAVED_UNREADABLE);
      context.probe.MarkLastItem("characterlab.appearance.opened.problems");
      ProblemList(opened_->problems);
      return;
    }
    const CharacterAppearance &saved = *opened_->appearance;
    std::snprintf(line, sizeof(line), Strings::SAVED_OPENED, opened_->name.c_str(), saved.catalogId.c_str(), saved.catalogVersion.c_str(), saved.definition.c_str());
    ImGui::TextWrapped("%s", line);
    context.probe.MarkLastItem("characterlab.appearance.opened");
    if (!migrationMessage_.empty()) {
      ImGui::TextWrapped("%s", migrationMessage_.c_str());
      context.probe.MarkLastItem("characterlab.appearance.migration.result");
    }
    const CharacterModel &model = catalog_->Model();
    if (saved.catalogId != model.CatalogId()) {
      // Una apariencia de otro catálogo se rechaza aunque sus IDs existan en este (04 §6.2).
      std::snprintf(line, sizeof(line), Strings::SAVED_FOREIGN, saved.catalogId.c_str(), saved.catalogVersion.c_str(), catalog_->Identity().c_str());
      AeEditor::Widgets::Error(line);
      context.probe.MarkLastItem("characterlab.appearance.opened.foreign");
      return;
    }
    if (saved.catalogVersion == model.CatalogVersion()) {
      if (!openedValid_) {
        AeEditor::Widgets::Error(Strings::SAVED_INVALID);
        context.probe.MarkLastItem("characterlab.appearance.opened.problems");
        ProblemList(openedProblems_);
        return;
      }
      // Compararla con lo aplicado al actor, slot a slot en el orden de su definición.
      const CharacterAppearance &mine = actor.draft->Applied();
      std::vector<std::string> differences;
      if (openedValid_->definition != mine.definition) {
        std::snprintf(line, sizeof(line), Strings::SAVED_OTHER_DEFINITION, openedValid_->definition.c_str(), mine.definition.c_str());
        differences.emplace_back(line);
      } else if (const CharacterDefinition *definition = model.FindDefinition(mine.definition)) {
        for (const CharacterSlot &slot : definition->slots) {
          const auto theirs = openedValid_->slots.find(slot.id);
          const auto ours = mine.slots.find(slot.id);
          const CharacterSelection *a = theirs != openedValid_->slots.end() ? &theirs->second : nullptr;
          const CharacterSelection *b = ours != mine.slots.end() ? &ours->second : nullptr;
          if ((a == nullptr) != (b == nullptr) || (a != nullptr && *a != *b)) {
            std::snprintf(line, sizeof(line), Strings::SAVED_SLOT_DIFF, slot.id.c_str(), SelectionText(a).c_str(), SelectionText(b).c_str());
            differences.emplace_back(line);
          }
        }
      }
      if (differences.empty()) {
        std::snprintf(line, sizeof(line), Strings::SAVED_SAME, actor_ + 1);
        ImGui::TextWrapped("%s", line);
        context.probe.MarkLastItem("characterlab.appearance.opened.same");
      } else {
        std::snprintf(line, sizeof(line), Strings::SAVED_DIFFERS, actor_ + 1);
        ImGui::TextUnformatted(line);
        context.probe.MarkLastItem("characterlab.appearance.opened.diff");
        for (const std::string &difference : differences) {
          WrappedBullet(difference);
        }
      }
      std::snprintf(line, sizeof(line), Strings::SAVED_APPLY, actor_ + 1);
      if (ImGui::Button(line)) {
        // Otra definición: los actores pasan a ella con sus reservas, y el que se edita recibe la guardada.
        const CharacterAppearance chosen = *openedValid_;
        if (chosen.definition != definition_) {
          Choose(chosen.definition);
        }
        Actor &target = actors_[static_cast<std::size_t>(actor_)];
        CharacterProblems problems;
        if (target.draft && target.draft->Load(chosen, problems)) {
          Equip(target);
          problems_.clear();
          coverage_.clear();
          coverageActor_ = -1;
        } else {
          for (const CharacterProblem &problem : problems) {
            openedProblems_.push_back(Rejection(model.FindDefinition(chosen.definition), problem));
          }
        }
      }
      context.probe.MarkLastItem("characterlab.appearance.opened.apply");
      if (!openedProblems_.empty()) {
        ProblemList(openedProblems_);
      }
      return;
    }

    // Otra versión del mismo catálogo: migración explícita sobre una copia, con los valores de antes y los propuestos (04 §6.3).
    std::snprintf(line, sizeof(line), Strings::SAVED_OLD_VERSION, saved.catalogId.c_str(), saved.catalogVersion.c_str(), model.CatalogId().c_str(),
                  model.CatalogVersion().c_str());
    AeEditor::Widgets::Warning(line);
    context.probe.MarkLastItem("characterlab.appearance.opened.old");
    bool shown = false; // la propuesta o sus problemas se dibujan en este frame
    if (!proposal_) {
      if (ImGui::Button(Strings::MIGRATE)) {
        migrationProblems_.clear();
        migrationMessage_.clear();
        CharacterProblems problems;
        proposal_ = bench.ProposeMigration(saved, problems);
        for (const CharacterProblem &problem : problems) {
          migrationProblems_.push_back(DescribeCharacterProblem(problem));
        }
        scrollToMigration_ = true;
      }
      context.probe.MarkLastItem("characterlab.appearance.migrate");
    } else {
      shown = true;
      std::snprintf(line, sizeof(line), Strings::MIGRATION_STEPS, Join(proposal_->report.steps).c_str());
      ImGui::TextWrapped("%s", line);
      context.probe.MarkLastItem("characterlab.appearance.migration");
      const bool onlyVersion = std::ranges::all_of(proposal_->report.changes, [](const CharacterMigrationChange &change) { return change.kind == "version"; });
      if (onlyVersion) {
        AeEditor::Widgets::Hint(Strings::MIGRATION_NONE);
      }
      for (const CharacterMigrationChange &change : proposal_->report.changes) {
        std::string text = std::string(KindText(change.kind)) + (change.slot.empty() ? "" : " " + change.slot) + ": " + change.before + " -> " + change.after;
        if (!change.reason.empty()) {
          text += " (" + change.reason + ")";
        }
        WrappedBullet(text);
      }
      AeEditor::Widgets::Hint(Strings::MIGRATION_HINT);
      if (ImGui::Button(Strings::MIGRATION_ACCEPT)) {
        const MigrationProposal accepted = *proposal_;
        const std::string problem = bench.AcceptMigration(*opened_, accepted.after);
        proposal_.reset();
        if (problem.empty()) {
          // Reabrir la copia migrada ya no pide el paso: es de la versión actual.
          const std::string name = opened_->name;
          savedStale_ = true;
          Open(bench, name);
          std::snprintf(line, sizeof(line), Strings::MIGRATED, accepted.after.catalogId.c_str(), accepted.after.catalogVersion.c_str(),
                        AeProject::Text::PathToUtf8(AppearanceOriginals(root_, project->id).lexically_relative(root_)).c_str());
          migrationMessage_ = line;
        } else {
          migrationProblems_ = {problem};
        }
        return; // opened_ cambió: lo de abajo se dibuja en el siguiente frame
      }
      context.probe.MarkLastItem("characterlab.appearance.migration.accept");
      ImGui::SameLine();
      if (ImGui::Button(Strings::CANCEL)) {
        proposal_.reset();
      }
      context.probe.MarkLastItem("characterlab.appearance.migration.cancel");
    }
    if (!migrationProblems_.empty()) {
      shown = true;
      AeEditor::Widgets::Error(Strings::MIGRATION_FAILED);
      context.probe.MarkLastItem("characterlab.appearance.migration.problems");
      ProblemList(migrationProblems_);
    }
    // La propuesta se dibuja en el frame siguiente al clic: se lleva a la vista cuando ya está, la columna puede no caber entera.
    if (scrollToMigration_ && shown) {
      ImGui::SetScrollHereY(1.f);
      scrollToMigration_ = false;
    }
  }

  void AppearancePanel::Stage(AeEditor::PanelContext &context) {
    const CharacterRig2D *rig = catalog_->RigOf(definition_);
    if (rig == nullptr || views_.empty()) {
      return;
    }
    // Acción y vista (04 §6.2, pasos 7 y 8): cambiar la acción no rehace los actores; cambiar las vistas, sí.
    ImGui::SetNextItemWidth(140.f * context.scale);
    if (ImGui::BeginCombo(Strings::APPEARANCE_ACTION, action_.c_str())) {
      for (const auto &[action, clip] : rig->actions) {
        if (ImGui::Selectable(action.c_str(), action == action_) && action != action_) {
          action_ = action;
          const CharacterClip2D *chosen = catalog_->ClipOf(*rig, action_);
          fps_ = chosen != nullptr && chosen->fps > 0.f ? chosen->fps : 1.f;
          for (Actor &actor : actors_) {
            for (const std::unique_ptr<CharacterSprite2D> &sprite : actor.sprites) {
              CharacterProblems problems;
              (void)sprite->SetAction(action_, &problems);
            }
          }
        }
        context.probe.MarkLastItem("characterlab.appearance.action." + action);
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.appearance.action");
    ImGui::SameLine();
    ImGui::BeginDisabled(allViews_);
    ImGui::SetNextItemWidth(80.f * context.scale);
    if (ImGui::BeginCombo(Strings::APPEARANCE_VIEW, std::string(CharacterViewName(view_)).c_str())) {
      for (const CharacterView view : rig->Outputs()) {
        const std::string name(CharacterViewName(view));
        if (ImGui::Selectable(name.c_str(), view == view_) && view != view_) {
          view_ = view;
          Rebuild();
        }
        context.probe.MarkLastItem("characterlab.appearance.view." + name);
      }
      ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.appearance.view");
    // En filas cortas: la columna de la vista puede ser estrecha y un control cortado no se puede pulsar.
    if (ImGui::Checkbox(Strings::PREVIEW_ALL_VIEWS, &allViews_)) {
      Rebuild();
    }
    context.probe.MarkLastItem("characterlab.appearance.all_views");
    ImGui::SameLine();
    ImGui::Checkbox(Strings::PREVIEW_SOCKETS, &sockets_);
    context.probe.MarkLastItem("characterlab.appearance.sockets");
    if (ImGui::Button(playing_ ? Strings::PREVIEW_PAUSE : Strings::PREVIEW_PLAY)) {
      playing_ = !playing_;
    }
    context.probe.MarkLastItem("characterlab.appearance.play");
    ImGui::SameLine();
    ImGui::BeginDisabled(playing_);
    if (ImGui::Button(Strings::PREVIEW_STEP)) {
      for (const Actor &actor : actors_) {
        animations_.AdvanceGroup(actor.group, 1.f / fps_);
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.appearance.step");
    ImGui::SameLine();
    if (ImGui::Button(Strings::PREVIEW_RESTART)) {
      for (Actor &actor : actors_) {
        for (const std::unique_ptr<CharacterSprite2D> &sprite : actor.sprites) {
          (void)sprite->Restart();
        }
      }
    }
    context.probe.MarkLastItem("characterlab.appearance.restart");
    // El cuadro del actor que se edita: todas sus vistas van con el mismo reloj.
    const Actor &edited = actors_[static_cast<std::size_t>(actor_)];
    if (!edited.sprites.empty()) {
      const CharacterClip2D *clip = catalog_->ClipOf(*rig, action_);
      char line[64];
      std::snprintf(line, sizeof(line), Strings::APPEARANCE_FRAME, edited.sprites.front()->Frame() + 1, clip != nullptr ? clip->frames : 1);
      ImGui::SameLine();
      ImGui::TextUnformatted(line);
      context.probe.MarkLastItem("characterlab.appearance.frame");
    }
    ImGui::RadioButton(Strings::ZOOM_FIT, &zoom_, 0);
    context.probe.MarkLastItem("characterlab.appearance.zoom_fit");
    for (int zoom = 1; zoom <= MAX_ZOOM; ++zoom) {
      char label[32];
      std::snprintf(label, sizeof(label), Strings::ZOOM, zoom);
      ImGui::SameLine();
      ImGui::RadioButton(label, &zoom_, zoom);
    }

    // El reloj de cada actor; las marcas se descartan: aquí solo se mira.
    if (playing_) {
      const float delta = std::min(ImGui::GetIO().DeltaTime, 0.25f);
      for (const Actor &actor : actors_) {
        animations_.AdvanceGroup(actor.group, delta);
      }
    }
    for (Actor &actor : actors_) {
      for (const std::unique_ptr<CharacterSprite2D> &sprite : actor.sprites) {
        (void)sprite->TakeMarks();
      }
    }

    // Composición a escala 1: una fila por actor y una columna por vista, cada celda con el lienzo del rig y los pies en su raíz.
    const int cellWidth = std::max(1, rig->canvas.x);
    const int cellHeight = std::max(1, rig->canvas.y);
    const int columns = static_cast<int>(views_.size());
    const int rows = static_cast<int>(actors_.size());
    const sf::Vector2u size(static_cast<unsigned>(cellWidth * columns), static_cast<unsigned>(cellHeight * rows));
    if (target_.getSize() != size && !target_.resize(size)) {
      AeEditor::Widgets::Error("CharacterLab could not create the character texture");
      return;
    }
    target_.clear(sf::Color(56, 56, 60));
    for (int row = 0; row < rows; ++row) {
      Actor &actor = actors_[static_cast<std::size_t>(row)];
      for (int column = 0; column < static_cast<int>(actor.sprites.size()); ++column) {
        CharacterSprite2D &sprite = *actor.sprites[static_cast<std::size_t>(column)];
        sprite.SetFeet(sf::Vector2f(static_cast<float>(column * cellWidth + rig->root.x), static_cast<float>(row * cellHeight + rig->root.y)));
        for (const CharacterDrawFragment &fragment : sprite.Fragments()) {
          const sf::Texture *texture = Page(fragment.page);
          if (texture == nullptr) {
            continue;
          }
          sf::Sprite drawn(*texture, sf::IntRect({fragment.rect.left, fragment.rect.top}, {fragment.rect.width, fragment.rect.height}));
          const float scale = fragment.scale;
          drawn.setScale(sf::Vector2f(fragment.flipped ? -scale : scale, scale));
          drawn.setPosition(fragment.flipped ? sf::Vector2f(fragment.position.x + static_cast<float>(fragment.rect.width) * scale, fragment.position.y)
                                             : fragment.position);
          drawn.setColor(sf::Color(fragment.color.r, fragment.color.g, fragment.color.b, fragment.color.a));
          target_.draw(drawn);
        }
      }
    }
    target_.display();

    // La rejilla con las vistas encima y los actores a la izquierda; en cada celda, de dónde sale su vista.
    float labels = 0.f;
    std::vector<std::string> names;
    for (int row = 0; row < rows; ++row) {
      char label[32];
      std::snprintf(label, sizeof(label), Strings::APPEARANCE_ACTOR, row + 1);
      names.emplace_back(label);
      labels = std::max(labels, ImGui::CalcTextSize(label).x);
    }
    labels += 8.f * context.scale;
    const float line = ImGui::GetTextLineHeightWithSpacing();
    int fitted = zoom_;
    if (fitted == 0) {
      // Deja a la vista la cabecera de «Inspeccionar», debajo de la rejilla.
      const ImVec2 room = ImGui::GetContentRegionAvail();
      const float across = (room.x - labels) / static_cast<float>(size.x);
      const float down = (room.y - line - ImGui::GetFrameHeightWithSpacing()) / static_cast<float>(size.y);
      fitted = std::clamp(static_cast<int>(std::floor(std::min(across, down))), 1, MAX_FIT_ZOOM);
    }
    const float zoom = static_cast<float>(fitted);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 imageMin(start.x + labels, start.y + line);
    ImDrawList &draw = *ImGui::GetWindowDrawList();
    for (int column = 0; column < columns; ++column) {
      draw.AddText(ImVec2(imageMin.x + static_cast<float>(column * cellWidth) * zoom + 2.f, start.y), ImGui::GetColorU32(ImGuiCol_Text),
                   std::string(CharacterViewName(views_[static_cast<std::size_t>(column)])).c_str());
    }
    for (int row = 0; row < rows; ++row) {
      const ImU32 color = row == actor_ ? ImGui::GetColorU32(ImGuiCol_CheckMark) : ImGui::GetColorU32(ImGuiCol_Text); // el que se edita, con el acento
      draw.AddText(ImVec2(start.x, imageMin.y + static_cast<float>(row * cellHeight) * zoom + 2.f), color, names[static_cast<std::size_t>(row)].c_str());
    }
    ImGui::SetCursorScreenPos(imageMin);
    ImGui::Image(target_, sf::Vector2f(static_cast<float>(size.x) * zoom, static_cast<float>(size.y) * zoom));
    context.probe.MarkLastItem("characterlab.appearance.grid");
    for (int row = 0; row < rows; ++row) {
      const Actor &actor = actors_[static_cast<std::size_t>(row)];
      for (int column = 0; column < static_cast<int>(actor.sprites.size()); ++column) {
        const CharacterSprite2D &sprite = *actor.sprites[static_cast<std::size_t>(column)];
        const ImVec2 cellMin(imageMin.x + static_cast<float>(column * cellWidth) * zoom, imageMin.y + static_cast<float>(row * cellHeight) * zoom);
        const ImVec2 cellMax(cellMin.x + static_cast<float>(cellWidth) * zoom, cellMin.y + static_cast<float>(cellHeight) * zoom);
        const std::string name(CharacterViewName(views_[static_cast<std::size_t>(column)]));
        context.probe.Mark("characterlab.appearance.cell." + std::to_string(row) + "." + name, cellMin, cellMax);
        // Propia, espejo o sustituta, abajo a la izquierda con un fondo para leerla sobre el arte.
        const std::string source = SourceText(sprite.ResolvedView());
        const ImVec2 text = ImGui::CalcTextSize(source.c_str());
        const ImVec2 at(cellMin.x + 2.f, cellMax.y - text.y - 2.f);
        draw.AddRectFilled(ImVec2(at.x - 1.f, at.y), ImVec2(at.x + text.x + 1.f, at.y + text.y), IM_COL32(0, 0, 0, 150));
        draw.AddText(at, IM_COL32(230, 230, 230, 255), source.c_str());
        if (!sockets_) {
          continue;
        }
        // Sockets de la pose actual y los pies del actor, donde el motor los pone, ya con el espejo.
        const auto toScreen = [&](sf::Vector2f world) { return ImVec2(imageMin.x + world.x * zoom, imageMin.y + world.y * zoom); };
        for (const CharacterSocket2D &socket : rig->sockets) {
          if (const std::optional<sf::Vector2f> point = sprite.Socket(socket.id)) {
            draw.AddCircle(toScreen(*point), std::max(2.f, zoom * 1.5f), IM_COL32(0, 220, 255, 230));
          }
        }
        const ImVec2 feet = toScreen(sprite.Feet());
        const float arm = std::max(3.f, zoom * 2.f);
        draw.AddLine(ImVec2(feet.x - arm, feet.y), ImVec2(feet.x + arm, feet.y), IM_COL32(255, 60, 200, 255), 1.5f);
        draw.AddLine(ImVec2(feet.x, feet.y - arm), ImVec2(feet.x, feet.y + arm), IM_COL32(255, 60, 200, 255), 1.5f);
      }
    }

    // Inspeccionar (04 §6.2 paso 7 y §4): el actor que se edita en su primera vista, con los pies donde se pidan, como la cuenta de la linterna.
    if (edited.sprites.empty()) {
      return;
    }
    const bool open = ImGui::CollapsingHeader(Strings::INSPECT);
    context.probe.MarkLastItem("characterlab.appearance.inspect");
    if (!open) {
      return;
    }
    ImGui::SetNextItemWidth(160.f * context.scale);
    ImGui::InputInt2(Strings::INSPECT_FEET, inspectFeet_);
    context.probe.MarkLastItem("characterlab.appearance.inspect.feet");
    const CharacterSprite2D &first = *edited.sprites.front();
    const Inspection seen = Inspect(first, *rig, sf::Vector2f(static_cast<float>(inspectFeet_[0]), static_cast<float>(inspectFeet_[1])));
    char text[512];
    std::snprintf(text, sizeof(text), Strings::INSPECT_VIEW, actor_ + 1, std::string(CharacterViewName(views_.front())).c_str(), SourceText(seen.source).c_str(),
                  first.Frame() + 1);
    ImGui::TextUnformatted(text);
    // En tablas con columnas a medida: una línea larga se cortaría en una columna estrecha; la escena se desplaza en horizontal.
    constexpr ImGuiTableFlags TABLE = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV;
    ImGui::SeparatorText(Strings::INSPECT_SOCKETS);
    if (ImGui::BeginTable("##inspect-sockets", 2, TABLE)) {
      for (const SocketSpot &socket : seen.sockets) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(socket.socket.c_str());
        context.probe.MarkLastItem("characterlab.appearance.inspect.socket." + socket.socket);
        ImGui::TableNextColumn();
        std::snprintf(text, sizeof(text), Strings::INSPECT_POINT, static_cast<double>(socket.position.x), static_cast<double>(socket.position.y));
        ImGui::TextUnformatted(text);
      }
      ImGui::EndTable();
    }
    ImGui::SeparatorText(Strings::INSPECT_FRAGMENTS);
    if (ImGui::BeginTable("##inspect-fragments", 4, TABLE)) {
      ImGui::TableSetupColumn(Strings::INSPECT_FRAGMENT);
      ImGui::TableSetupColumn(Strings::INSPECT_LAYER);
      ImGui::TableSetupColumn(Strings::INSPECT_REGION);
      ImGui::TableSetupColumn(Strings::INSPECT_CORNER);
      ImGui::TableHeadersRow();
      for (const FragmentSpot &fragment : seen.fragments) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Text("%s / %s", fragment.part.c_str(), fragment.fragment.c_str());
        context.probe.MarkLastItem("characterlab.appearance.inspect.fragment." + fragment.part + "." + fragment.fragment);
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(fragment.layer.c_str());
        ImGui::TableNextColumn();
        std::snprintf(text, sizeof(text), Strings::INSPECT_RECT, fragment.rect.left, fragment.rect.top, fragment.rect.width, fragment.rect.height);
        ImGui::TextUnformatted(text);
        ImGui::TableNextColumn();
        std::snprintf(text, sizeof(text), Strings::INSPECT_POINT, static_cast<double>(fragment.corner.x), static_cast<double>(fragment.corner.y));
        ImGui::Text("%s%s", text, fragment.flipped ? Strings::INSPECT_FLIPPED : "");
      }
      ImGui::EndTable();
    }
  }
} // namespace AeCharacterLab
