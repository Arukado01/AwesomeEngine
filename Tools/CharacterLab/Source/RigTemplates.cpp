#include "CharacterLab/Strings.h"
#include "Panels.h"

#include "Editor/EditorApp.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>

// Plantillas de rig en el panel Rig (5D.4, 04 §12.2 y §12.3): guardar el rig abierto como plantilla y la biblioteca de esqueletos del
// proyecto, para derivar de una plantilla un rig nuevo o aplicarla a una definición compatible.
namespace AeCharacterLab {
  namespace {
    void WrappedBullet(const std::string &text) {
      ImGui::Bullet();
      ImGui::SameLine();
      ImGui::PushTextWrapPos(0.f);
      ImGui::TextUnformatted(text.c_str());
      ImGui::PopTextWrapPos();
    }
  } // namespace

  void RigPanel::Confirm(AeEditor::PanelContext &context, Workbench &bench, Pending &pending, const std::string &probe) {
    ConfirmPublish(context, *lab_, bench, pending, probe);
  }

  void RigPanel::TemplateSave(AeEditor::PanelContext &context, Workbench &bench, const RigDocument &document) {
    char line[512];
    // Un plan preparado con otra revisión del rig llevaría otros bytes: se descarta.
    if (template_.plan && document.Revision() != templateRevision_) {
      template_.plan.reset();
    }
    ImGui::SeparatorText(Strings::RIG_TEMPLATE_TITLE);
    AeEditor::Widgets::Hint(Strings::RIG_TEMPLATE_HINT);
    ImGui::SetNextItemWidth(180.f * context.scale);
    if (AeEditor::Widgets::InputString("##rig-template-id", templateId_, 0, Strings::RIG_TEMPLATE_ID)) {
      template_.plan.reset();
    }
    context.probe.MarkLastItem("characterlab.rig.template.id");
    ImGui::SameLine();
    ImGui::BeginDisabled(templateId_.empty() || template_.plan.has_value());
    if (ImGui::Button(Strings::RIG_TEMPLATE_SAVE)) {
      template_.problems.clear();
      template_.message.clear();
      template_.plan = bench.PlanTemplatePublish(templateId_, template_.problems);
      templateRevision_ = document.Revision();
      scrollToPlan_ = true;
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.template.save");
    if (template_.plan) {
      std::snprintf(line, sizeof(line), Strings::RIG_TEMPLATE_PLAN, template_.plan->rigTemplate.c_str(), template_.plan->to.catalogId.c_str(),
                    template_.plan->to.catalogVersion.c_str(), template_.plan->from.catalogVersion.c_str());
      ImGui::TextWrapped("%s", line);
      context.probe.MarkLastItem("characterlab.rig.template.plan");
    }
    Confirm(context, bench, template_, "characterlab.rig.template");
  }

  void RigPanel::Library(AeEditor::PanelContext &context, Workbench &bench) {
    const bool open = ImGui::CollapsingHeader(Strings::RIG_LIBRARY);
    context.probe.MarkLastItem("characterlab.rig.library");
    if (!open) {
      return;
    }
    char line[512];
    const std::vector<CharacterRigTemplate2D> &templates = catalog_->RigTemplates();
    if (templates.empty()) {
      AeEditor::Widgets::Hint(Strings::RIG_LIBRARY_EMPTY);
      return;
    }
    if (catalog_->FindRigTemplate(libraryTemplate_) == nullptr) {
      libraryTemplate_ = templates.front().rig.id;
    }
    // Las plantillas que publica el catálogo del proyecto: elegir una enseña quién deriva de ella.
    for (const CharacterRigTemplate2D &entry : templates) {
      const CharacterRig2D &rig = entry.rig;
      std::snprintf(line, sizeof(line), Strings::RIG_LIBRARY_LINE, rig.id.c_str(), rig.revision, rig.scale, rig.canvas.x, rig.canvas.y, static_cast<int>(rig.sockets.size()),
                    rig.directions);
      if (ImGui::Selectable(line, rig.id == libraryTemplate_)) {
        libraryTemplate_ = rig.id;
        apply_.plan.reset();
      }
      context.probe.MarkLastItem("characterlab.rig.library.template." + rig.id);
    }
    std::string derived;
    for (const CharacterRig2D &rig : catalog_->Rigs()) {
      if (rig.templateId != libraryTemplate_) {
        continue;
      }
      std::string users;
      for (const CharacterDefinition &definition : catalog_->Model().Definitions()) {
        const CharacterRig2D *used = catalog_->RigOf(definition.id);
        if (used != nullptr && used->id == rig.id) {
          users += (users.empty() ? "" : ", ") + definition.id;
        }
      }
      derived += (derived.empty() ? "" : "; ") + rig.id + (users.empty() ? std::string() : " (" + users + ")");
    }
    std::snprintf(line, sizeof(line), Strings::RIG_LIBRARY_DERIVED, libraryTemplate_.c_str(), derived.empty() ? Strings::NO_VALUE : derived.c_str());
    ImGui::TextWrapped("%s", line);
    context.probe.MarkLastItem("characterlab.rig.library.derived");

    // Un rig que deriva de la elegida: como borrador, para editarlo antes de publicarlo, o aplicado ya a una definición compatible.
    ImGui::SetNextItemWidth(180.f * context.scale);
    if (AeEditor::Widgets::InputString("##rig-library-rig", libraryRig_, 0, Strings::RIG_LIBRARY_RIG)) {
      apply_.plan.reset();
    }
    context.probe.MarkLastItem("characterlab.rig.library.rig");
    ImGui::SameLine();
    ImGui::BeginDisabled(libraryRig_.empty());
    if (ImGui::Button(Strings::RIG_DERIVE)) {
      libraryProblem_.clear();
      if (bench.DeriveRig(libraryTemplate_, libraryRig_, libraryProblem_)) {
        libraryRig_.clear();
        creating_ = false;
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.library.derive");
    ImGui::SetNextItemWidth(180.f * context.scale);
    if (ImGui::BeginCombo(Strings::RIG_LIBRARY_DEFINITION, libraryDefinition_.empty() ? Strings::RIG_LIBRARY_PICK : libraryDefinition_.c_str())) {
      for (const CharacterDefinition &definition : catalog_->Model().Definitions()) {
        if (ImGui::Selectable(definition.id.c_str(), definition.id == libraryDefinition_)) {
          libraryDefinition_ = definition.id;
          apply_.plan.reset();
        }
        context.probe.MarkLastItem("characterlab.rig.library.definition." + definition.id);
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.rig.library.definition");
    ImGui::SameLine();
    ImGui::BeginDisabled(libraryRig_.empty() || libraryDefinition_.empty() || apply_.plan.has_value());
    if (ImGui::Button(Strings::RIG_APPLY)) {
      libraryProblem_.clear();
      apply_.problems.clear();
      apply_.message.clear();
      apply_.plan = bench.PlanTemplateApply(libraryTemplate_, libraryDefinition_, libraryRig_, apply_.problems);
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.library.apply");
    if (!libraryProblem_.empty()) {
      AeEditor::Widgets::Error(libraryProblem_);
      context.probe.MarkLastItem("characterlab.rig.library.problem");
    }
    if (apply_.plan) {
      std::snprintf(line, sizeof(line), Strings::RIG_APPLY_PLAN, apply_.plan->definition.c_str(), apply_.plan->appliedRig.c_str(), apply_.plan->appliedTemplate.c_str(),
                    apply_.plan->to.catalogId.c_str(), apply_.plan->to.catalogVersion.c_str(), apply_.plan->from.catalogVersion.c_str());
      ImGui::TextWrapped("%s", line);
      context.probe.MarkLastItem("characterlab.rig.library.plan");
      if (!apply_.plan->rig.empty()) {
        std::snprintf(line, sizeof(line), Strings::RIG_APPLY_NEW_RIG, apply_.plan->rig.c_str());
        WrappedBullet(line);
      }
    }
    Confirm(context, bench, apply_, "characterlab.rig.library");
    ImGui::Separator();
  }
} // namespace AeCharacterLab
