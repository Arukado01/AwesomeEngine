#include "CharacterLab/Strings.h"
#include "CharacterLab/Workspace.h"
#include "Panels.h"

#include "Editor/EditorApp.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>

namespace AeCharacterLab {
  namespace {
    std::string Join(const std::vector<std::string> &values, const char *empty) {
      std::string text;
      for (const std::string &value : values) {
        text += (text.empty() ? "" : ", ") + value;
      }
      return text.empty() ? std::string(empty) : text;
    }

    // De dónde sale una vista para la pieza sola: dibujo propio, espejo de otra o sustituta autorizada.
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

    // Una viñeta cuyo texto se ajusta al ancho de la columna.
    void WrappedBullet(const std::string &text) {
      ImGui::Bullet();
      ImGui::SameLine();
      ImGui::PushTextWrapPos(0.f);
      ImGui::TextUnformatted(text.c_str());
      ImGui::PopTextWrapPos();
    }

    bool Has(const std::vector<std::string> &list, const std::string &value) { return std::ranges::find(list, value) != list.end(); }
  } // namespace

  const AeEditor::PanelInfo &PartPanel::Info() const {
    static const AeEditor::PanelInfo info{PART_PANEL, Strings::PANEL_PART, AeEditor::DockSlot::Center, AeEditor::WorkspaceBit(AeEditor::Workspace::Characters),
                                          ImVec2(420.f, 320.f)};
    return info;
  }

  void PartPanel::Choose(Workbench &bench, const std::string &part) {
    part_ = part;
    change_ = {};
    plan_.reset();
    problems_.clear();
    sheetProblem_.clear();
    card_ = catalog_ ? CardOf(bench.Root(), bench.Selected() != nullptr ? bench.Selected()->id : std::string(), *catalog_, part) : std::nullopt;
    rig_ = card_ && !card_->rigs.empty() ? card_->rigs.front() : std::string();
    variant_ = card_ && !card_->variants.empty() ? card_->variants.front() : std::string();
    Refresh();
  }

  void PartPanel::Refresh() {
    coverage_.clear();
    const CharacterRig2D *rig = catalog_ && !rig_.empty() ? catalog_->FindRig(rig_) : nullptr;
    if (card_ && rig != nullptr) {
      coverage_ = PartCoverage(*catalog_, *rig, card_->id, variant_);
    }
  }

  void PartPanel::Draw(AeEditor::PanelContext &context) {
    Workbench &bench = lab_->Update();
    if (bench.Root().empty() || bench.Selected() == nullptr || !bench.Catalog().catalog) {
      catalog_.reset();
      card_.reset();
      if (bench.Root().empty()) {
        AeEditor::Widgets::Hint(Strings::NO_ROOT);
      } else if (bench.Selected() == nullptr) {
        AeEditor::Widgets::Hint(bench.Projects().empty() ? Strings::NO_PROJECTS : Strings::PROJECT_NONE);
      } else {
        AeEditor::Widgets::Warning(Strings::APPEARANCE_NO_CATALOG);
      }
      return;
    }
    // Otra versión del catálogo, como la que nace al publicar: la ficha se vuelve a leer si la pieza sigue en él.
    if (bench.Catalog().catalog != catalog_) {
      const bool sameCatalog = catalog_ && catalog_->Model().CatalogId() == bench.Catalog().catalog->Model().CatalogId();
      catalog_ = bench.Catalog().catalog;
      if (!sameCatalog) {
        message_.clear();
      }
      if (!part_.empty() && catalog_->Model().FindPart(part_) != nullptr) {
        Choose(bench, part_);
      } else {
        part_.clear();
        card_.reset();
      }
    }

    ImGui::SetNextItemWidth(220.f * context.scale);
    if (ImGui::BeginCombo(Strings::PART_CHOOSE, part_.empty() ? Strings::PART_NONE : part_.c_str())) {
      for (const CharacterPart &part : catalog_->Model().Parts()) {
        const std::string label = CharacterIds::Alias(part.id).empty() ? part.id : part.id + " " + Strings::PART_IMPORTED_TAG;
        if (ImGui::Selectable(label.c_str(), part.id == part_)) {
          Choose(bench, part.id);
        }
        context.probe.MarkLastItem("characterlab.part.choose." + part.id);
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.part.choose");
    if (!card_) {
      AeEditor::Widgets::Hint(Strings::PART_PICK);
      return;
    }
    ImGui::BeginChild("##part-card", ImVec2(0.f, 0.f), ImGuiChildFlags_None);
    char line[512];
    const PartCard &card = *card_;

    // Identidad (04 §10.2): estable tras publicar; cambiar su significado pide otro ID.
    ImGui::SeparatorText(Strings::PART_IDENTITY);
    std::snprintf(line, sizeof(line), Strings::PART_IDENTITY_LINE, card.id.c_str(), card.slot.c_str(), Join(card.families, Strings::NO_VALUE).c_str());
    ImGui::TextWrapped("%s", line);
    context.probe.MarkLastItem("characterlab.part.identity");
    std::snprintf(line, sizeof(line), Strings::PART_RIGS, Join(card.rigs, Strings::NO_VALUE).c_str(), card.mirror ? Strings::ANSWER_YES : Strings::ANSWER_NO,
                  Join(card.hides, Strings::NO_VALUE).c_str());
    ImGui::TextWrapped("%s", line);
    if (!card.excludes.empty()) {
      std::snprintf(line, sizeof(line), Strings::PART_EXCLUDES, Join(card.excludes, Strings::NO_VALUE).c_str());
      ImGui::TextWrapped("%s", line);
    }
    if (!card.local) {
      AeEditor::Widgets::Hint(Strings::PART_IMPORTED);
    }

    // Variantes, canales y visibilidad: se añaden, no se quitan (quitar es MAJOR).
    ImGui::SeparatorText(Strings::PART_VARIANTS);
    std::vector<std::string> variants = card.variants;
    variants.insert(variants.end(), change_.variants.begin(), change_.variants.end());
    ImGui::TextWrapped("%s", Join(variants, Strings::NO_VALUE).c_str());
    context.probe.MarkLastItem("characterlab.part.variants");
    const auto adder = [&](const char *hint, std::string &text, std::vector<std::string> &pending, const std::vector<std::string> &published, const std::string &probe) {
      ImGui::SetNextItemWidth(160.f * context.scale);
      (void)AeEditor::Widgets::InputString(("##" + probe).c_str(), text, 0, hint);
      context.probe.MarkLastItem("characterlab.part." + probe + ".name");
      ImGui::SameLine();
      ImGui::BeginDisabled(text.empty());
      if (ImGui::Button((std::string(Strings::PART_ADD) + "##" + probe).c_str())) {
        if (!CharacterIds::IsLocal(text)) {
          std::snprintf(line, sizeof(line), Strings::PART_BAD_ID, text.c_str());
          problems_ = {line};
        } else if (Has(published, text) || Has(pending, text)) {
          std::snprintf(line, sizeof(line), Strings::PART_TAKEN, text.c_str());
          problems_ = {line};
        } else {
          pending.push_back(text);
          text.clear();
          problems_.clear();
          plan_.reset();
        }
      }
      ImGui::EndDisabled();
      context.probe.MarkLastItem("characterlab.part." + probe + ".add");
    };
    if (card.local) {
      adder(Strings::PART_NEW_VARIANT, newVariant_, change_.variants, card.variants, "variant");
    }
    ImGui::SeparatorText(Strings::CARD_CHANNELS);
    std::vector<std::string> channels = card.channels;
    channels.insert(channels.end(), change_.channels.begin(), change_.channels.end());
    ImGui::TextWrapped("%s", Join(channels, Strings::NO_VALUE).c_str());
    if (card.local) {
      adder(Strings::PART_NEW_CHANNEL, newChannel_, change_.channels, card.channels, "channel");
      bool hideable = change_.visibilityEditable.value_or(card.visibilityEditable);
      if (ImGui::Checkbox(Strings::PART_HIDEABLE, &hideable)) {
        change_.visibilityEditable = hideable == card.visibilityEditable ? std::nullopt : std::optional<bool>(hideable);
        plan_.reset();
      }
      context.probe.MarkLastItem("characterlab.part.hideable");
    }

    // Fragmentos: capa, socket, canal y variantes, y por pose sus cuadros y el pivote del primero.
    ImGui::SeparatorText(Strings::PART_FRAGMENTS);
    for (const FragmentCard &fragment : card.fragments) {
      ImGui::PushID(fragment.id.c_str());
      std::snprintf(line, sizeof(line), Strings::PART_FRAGMENT_LINE, fragment.id.c_str(), fragment.layer.c_str(), fragment.socket.c_str(),
                    Join(fragment.variants, Strings::PART_ALL_VARIANTS).c_str());
      const bool open = ImGui::TreeNode(line);
      context.probe.MarkLastItem("characterlab.part.fragment." + fragment.id);
      const auto pending = change_.fragmentChannels.find(fragment.id);
      const std::string channel = pending != change_.fragmentChannels.end() ? pending->second : fragment.channel;
      if (card.local) {
        ImGui::SetNextItemWidth(140.f * context.scale);
        if (ImGui::BeginCombo(Strings::FRAGMENT_CHANNEL, channel.empty() ? Strings::FRAGMENT_NO_CHANNEL : channel.c_str())) {
          const auto pick = [&](const std::string &value, const char *label, const std::string &probe) {
            if (ImGui::Selectable(label, value == channel)) {
              if (value == fragment.channel) {
                change_.fragmentChannels.erase(fragment.id);
              } else {
                change_.fragmentChannels[fragment.id] = value;
              }
              plan_.reset();
            }
            context.probe.MarkLastItem("characterlab.part.fragment." + fragment.id + ".channel." + probe);
          };
          pick("", Strings::FRAGMENT_NO_CHANNEL, "none");
          for (const std::string &option : channels) {
            pick(option, option.c_str(), option);
          }
          ImGui::EndCombo();
        }
        context.probe.MarkLastItem("characterlab.part.fragment." + fragment.id + ".channel");
      } else {
        ImGui::TextWrapped("%s %s", Strings::FRAGMENT_CHANNEL, channel.empty() ? Strings::FRAGMENT_NO_CHANNEL : channel.c_str());
      }
      if (open) {
        for (const FragmentPose &pose : fragment.poses) {
          std::snprintf(line, sizeof(line), pose.varies ? Strings::PART_POSE_VARIES : Strings::PART_POSE, pose.action.c_str(),
                        std::string(CharacterViewName(pose.view)).c_str(), static_cast<int>(pose.frames), pose.pivot.x, pose.pivot.y);
          WrappedBullet(line);
        }
        ImGui::TreePop();
      }
      ImGui::PopID();
    }

    // Cobertura de la pieza sola, con un rig y una variante: el diagnóstico dice qué combinación falta.
    ImGui::SeparatorText(Strings::PART_COVERAGE);
    if (card.rigs.size() > 1) {
      ImGui::SetNextItemWidth(160.f * context.scale);
      if (ImGui::BeginCombo(Strings::PART_RIG, rig_.c_str())) {
        for (const std::string &rig : card.rigs) {
          if (ImGui::Selectable(rig.c_str(), rig == rig_)) {
            rig_ = rig;
            Refresh();
          }
        }
        ImGui::EndCombo();
      }
    }
    if (card.variants.size() > 1) {
      ImGui::SetNextItemWidth(160.f * context.scale);
      if (ImGui::BeginCombo(Strings::PREVIEW_VARIANT, variant_.c_str())) {
        for (const std::string &variant : card.variants) {
          if (ImGui::Selectable(variant.c_str(), variant == variant_)) {
            variant_ = variant;
            Refresh();
          }
        }
        ImGui::EndCombo();
      }
    }
    if (coverage_.empty()) {
      AeEditor::Widgets::Hint(Strings::PART_NO_RIG);
    }
    for (const CoverageRow &row : coverage_) {
      std::string cells;
      for (const CoverageCell &cell : row.cells) {
        cells += (cells.empty() ? "" : "  ·  ") + std::string(CharacterViewName(cell.view)) + " " + SourceText(cell.source);
      }
      std::snprintf(line, sizeof(line), Strings::APPEARANCE_COVERAGE_ROW, row.action.c_str(), row.clip.c_str(), row.frames);
      WrappedBullet(std::string(line) + ": " + cells);
    }
    context.probe.MarkLastItem("characterlab.part.coverage");

    // Dependencias: las definiciones que la admiten y las apariencias guardadas que la llevan.
    ImGui::SeparatorText(Strings::PART_DEPENDENTS);
    std::vector<std::string> accepted;
    for (const auto &[definition, slot] : card.accepted) {
      accepted.push_back(definition + "." + slot);
    }
    std::snprintf(line, sizeof(line), Strings::PART_ACCEPTED_BY, Join(accepted, Strings::NO_VALUE).c_str());
    ImGui::TextWrapped("%s", line);
    std::snprintf(line, sizeof(line), Strings::PART_WORN_BY, Join(card.appearances, Strings::NO_VALUE).c_str());
    ImGui::TextWrapped("%s", line);
    context.probe.MarkLastItem("characterlab.part.dependents");

    // Editar el arte en la mesa, o publicar los metadatos cambiados como versión nueva, con el impacto delante.
    ImGui::Separator();
    if (card.local) {
      if (ImGui::Button(Strings::PART_EDIT_ART)) {
        sheetProblem_.clear();
        if (bench.SheetFromPart(card.id, sheetProblem_)) {
          lab_->App().ShowPanel(IMPORT_PANEL);
        }
      }
      context.probe.MarkLastItem("characterlab.part.edit_art");
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", Strings::PART_EDIT_ART_HINT);
      }
      ImGui::SameLine();
      const bool pending = !change_.variants.empty() || !change_.channels.empty() || change_.visibilityEditable.has_value() || !change_.fragmentChannels.empty();
      ImGui::BeginDisabled(!pending || plan_.has_value());
      if (ImGui::Button(Strings::PART_PUBLISH)) {
        problems_.clear();
        message_.clear();
        plan_ = bench.PlanPartEdit(card.id, change_, problems_);
        scrollToPlan_ = true;
      }
      context.probe.MarkLastItem("characterlab.part.publish");
      ImGui::SameLine();
      if (ImGui::Button(Strings::PART_DISCARD)) {
        change_ = {};
        problems_.clear();
      }
      context.probe.MarkLastItem("characterlab.part.discard");
      ImGui::EndDisabled();
    }
    if (!sheetProblem_.empty()) {
      AeEditor::Widgets::Error(sheetProblem_);
    }
    if (plan_) {
      std::snprintf(line, sizeof(line), Strings::PART_PLAN, plan_->part.c_str(), plan_->to.catalogId.c_str(), plan_->to.catalogVersion.c_str(),
                    plan_->patch ? "PATCH" : "MINOR", plan_->from.catalogVersion.c_str());
      ImGui::TextWrapped("%s", line);
      context.probe.MarkLastItem("characterlab.part.plan");
      if (!plan_->added.empty()) {
        std::snprintf(line, sizeof(line), Strings::PART_ADDED, Join(plan_->added, Strings::NO_VALUE).c_str());
        WrappedBullet(line);
      }
      std::snprintf(line, sizeof(line), Strings::PART_IMPACT, static_cast<int>(card.accepted.size()), static_cast<int>(card.appearances.size()));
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
          result_ = {};
          message_ = Strings::PUBLISH_NO_GENERATOR;
        } else {
          result_ = bench.PublishPartEdit(*generator, *plan_);
          if (result_.ok) {
            std::snprintf(line, sizeof(line), Strings::PUBLISHED, plan_->to.catalogId.c_str(), plan_->to.catalogVersion.c_str(), plan_->project.c_str());
            message_ = line;
            change_ = {};
          } else {
            message_ = result_.message;
          }
          lab_->App().View().Refresh(); // el descriptor cambió: la ficha se vuelve a leer con la versión nueva
        }
        plan_.reset();
        scrollToPlan_ = true;
      }
      context.probe.MarkLastItem("characterlab.part.confirm");
      ImGui::SameLine();
      if (ImGui::Button(Strings::CANCEL)) {
        plan_.reset();
      }
      context.probe.MarkLastItem("characterlab.part.cancel");
    }
    if (!problems_.empty()) {
      AeEditor::Widgets::Error(Strings::PUBLISH_FAILED);
      context.probe.MarkLastItem("characterlab.part.problems");
      for (const std::string &problem : problems_) {
        WrappedBullet(problem);
      }
    }
    if (!message_.empty()) {
      if (result_.ok) {
        ImGui::TextWrapped("%s", message_.c_str());
      } else {
        AeEditor::Widgets::Error(Strings::PUBLISH_FAILED);
        ImGui::TextWrapped("%s", message_.c_str());
      }
      context.probe.MarkLastItem("characterlab.part.result");
    }
    if (scrollToPlan_) {
      ImGui::SetScrollHereY(1.f); // la ficha puede no caber entera
      scrollToPlan_ = false;
    }
    ImGui::EndChild();
  }
} // namespace AeCharacterLab
