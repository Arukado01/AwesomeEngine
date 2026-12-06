#include "CharacterLab/Strings.h"
#include "Panels.h"

#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"
#include "ProjectGenerator/Text.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

// La línea de tiempo del panel Rig (5E.2, 04 §13.1 y §18): el clip de la acción elegida con sus cuadros, su frecuencia, su modo y sus marcas;
// el movimiento que declara la acción, los huesos medidos y la hoja de contacto de la revisión visual.
namespace AeCharacterLab {
  namespace {
    constexpr float MAX_BONE_MARGIN = 16.f; // píxeles de holgura al medir un hueso
    constexpr double DEFAULT_SILHOUETTE = 2.0; // píxeles que puede cambiar una silueta estable recién declarada

    std::string ViewText(CharacterView view) { return std::string(CharacterViewName(view)); }

    // Una frecuencia como la escribe el catálogo: sin ceros de más.
    std::string FpsText(float fps) {
      char text[32];
      std::snprintf(text, sizeof(text), "%.4g", static_cast<double>(fps));
      return text;
    }

    std::string Joined(const std::vector<std::string> &values) {
      std::string text;
      for (const std::string &value : values) {
        text += (text.empty() ? "" : ", ") + value;
      }
      return text;
    }
  } // namespace

  void RigPanel::Timeline(AeEditor::PanelContext &context, Workbench &bench, RigDocument &document) {
    const RigDraft &rig = document.Rig();
    char line[512];
    if (action_.empty() || !rig.actions.contains(action_)) {
      AeEditor::Widgets::Hint(Strings::RIG_NO_ACTION);
      return;
    }
    const std::string clipId = rig.actions.at(action_);
    const CharacterClip2D *current = bench.Clip(clipId);
    if (current == nullptr) {
      std::snprintf(line, sizeof(line), Strings::RIG_NO_CLIP, clipId.c_str());
      AeEditor::Widgets::Warning(line);
      context.probe.MarkLastItem("characterlab.rig.timeline.noclip");
      return;
    }
    // Una copia: cada cambio rehace el borrador, y con él el clip al que apuntaba.
    const CharacterClip2D clip = *current;
    const int frames = clip.frames;
    frame_ = std::clamp(frame_, 0, std::max(0, frames - 1));
    const bool own = rig.Pose(action_, view_) != nullptr;
    const auto setClip = [&](const CharacterClip2D &next) {
      problem_.clear();
      return document.SetClip(next, problem_);
    };

    std::snprintf(line, sizeof(line), Strings::RIG_TIMELINE_CLIP, action_.c_str(), clip.id.c_str(), frames, FpsText(clip.fps).c_str(),
                  clip.loop ? Strings::RIG_CLIP_LOOPS : Strings::RIG_CLIP_ONCE);
    ImGui::TextWrapped("%s", line);
    context.probe.MarkLastItem("characterlab.rig.timeline.clip");
    AeEditor::Widgets::Hint(rig.clips.contains(clip.id) ? Strings::RIG_CLIP_EDITED : Strings::RIG_CLIP_PUBLISHED);
    context.probe.MarkLastItem("characterlab.rig.timeline.state");
    if (!clip.templateId.empty()) {
      std::snprintf(line, sizeof(line), Strings::RIG_CLIP_DERIVED, clip.templateId.c_str(), clip.templateVersion.c_str());
      AeEditor::Widgets::Hint(line);
      context.probe.MarkLastItem("characterlab.rig.timeline.derived");
    }

    // Los cuadros del clip: elegir uno lo lleva al escenario; el que tiene una marca de cruce lleva un asterisco.
    ImGui::SeparatorText(Strings::RIG_FRAMES_TITLE);
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    for (int i = 0; i < frames; ++i) {
      const bool marked = std::ranges::any_of(clip.marks, [i](const CharacterMark2D &mark) { return mark.frame == i; });
      std::snprintf(line, sizeof(line), marked ? "%d*##frame" : "%d##frame", i + 1);
      if (i > 0) {
        const float width = ImGui::CalcTextSize(line, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.f;
        if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width < right) {
          ImGui::SameLine();
        }
      }
      const bool chosen = i == frame_;
      if (chosen) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
      }
      if (ImGui::SmallButton(line)) {
        frame_ = i;
        playing_ = false;
      }
      if (chosen) {
        ImGui::PopStyleColor();
      }
      context.probe.MarkLastItem("characterlab.rig.timeline.frame." + std::to_string(i + 1));
    }
    AeEditor::Widgets::Hint(Strings::RIG_FRAMES_SHARED);
    if (ImGui::Button(Strings::RIG_FRAME_DUPLICATE)) {
      problem_.clear();
      if (document.InsertFrame(clip, static_cast<std::size_t>(frame_), problem_)) {
        ++frame_;
        playing_ = false;
      }
    }
    context.probe.MarkLastItem("characterlab.rig.timeline.duplicate");
    ImGui::SameLine();
    ImGui::BeginDisabled(frames < 2);
    if (ImGui::Button(Strings::RIG_FRAME_REMOVE)) {
      problem_.clear();
      if (document.RemoveFrame(clip, static_cast<std::size_t>(frame_), problem_)) {
        frame_ = std::min(frame_, frames - 2);
        playing_ = false;
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.timeline.remove");
    // Copiar la pose del cuadro del escenario y pegarla en otro cuadro, de esta acción o de otra, o en otra vista.
    ImGui::BeginDisabled(!own);
    if (ImGui::Button(Strings::RIG_POSE_COPY)) {
      CopiedPose pose;
      pose.action = action_;
      pose.view = view_;
      pose.frame = frame_;
      copied_ = pose;
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.timeline.copy");
    ImGui::SameLine();
    ImGui::BeginDisabled(!own || !copied_);
    if (ImGui::Button(Strings::RIG_POSE_PASTE) && copied_) {
      (void)document.PasteFrame(copied_->action, copied_->view, static_cast<std::size_t>(copied_->frame), action_, view_, static_cast<std::size_t>(frame_));
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.timeline.paste");
    if (copied_) {
      std::snprintf(line, sizeof(line), Strings::RIG_POSE_COPIED, copied_->action.c_str(), ViewText(copied_->view).c_str(), copied_->frame + 1);
      AeEditor::Widgets::Hint(line);
      context.probe.MarkLastItem("characterlab.rig.timeline.copied");
    }

    // Frecuencia y modo: el runtime los aplica tal cual (04 §13.1).
    float fps = clip.fps;
    ImGui::SetNextItemWidth(90.f * context.scale);
    const bool fpsChanged = ImGui::InputFloat(Strings::RIG_CLIP_FPS, &fps, 0.f, 0.f, "%.4g");
    if (ImGui::IsItemActivated()) {
      document.Begin(Strings::STEP_SET_CLIP); // de tomar el campo a soltarlo, un solo paso
    }
    if (fpsChanged && fps > 0.f) {
      CharacterClip2D next = clip;
      next.fps = fps;
      (void)setClip(next);
    }
    if (ImGui::IsItemDeactivated()) {
      document.End();
    }
    context.probe.MarkLastItem("characterlab.rig.timeline.fps");
    ImGui::SameLine();
    bool loop = clip.loop;
    if (ImGui::Checkbox(Strings::RIG_CLIP_LOOP, &loop)) {
      CharacterClip2D next = clip;
      next.loop = loop;
      (void)setClip(next);
    }
    context.probe.MarkLastItem("characterlab.rig.timeline.loop");

    // Marcas de entrada y de cruce, las que el runtime ya emite (04 §5).
    ImGui::SeparatorText(Strings::RIG_MARKS_TITLE);
    AeEditor::Widgets::Hint(Strings::RIG_MARKS_HINT);
    if (clip.entryMarks.empty() && clip.marks.empty()) {
      AeEditor::Widgets::Hint(Strings::RIG_MARKS_NONE);
      context.probe.MarkLastItem("characterlab.rig.timeline.marks.none");
    }
    for (std::size_t i = 0; i < clip.entryMarks.size(); ++i) {
      ImGui::PushID(static_cast<int>(i));
      std::snprintf(line, sizeof(line), Strings::RIG_MARK_ENTRY, clip.entryMarks[i].c_str());
      ImGui::BulletText("%s", line);
      ImGui::SameLine();
      if (ImGui::SmallButton((std::string(Strings::RIG_REMOVE) + "##entry").c_str())) {
        CharacterClip2D next = clip;
        next.entryMarks.erase(next.entryMarks.begin() + static_cast<std::ptrdiff_t>(i));
        (void)setClip(next);
      }
      context.probe.MarkLastItem("characterlab.rig.timeline.entry." + clip.entryMarks[i] + ".remove");
      ImGui::PopID();
    }
    for (std::size_t i = 0; i < clip.marks.size(); ++i) {
      ImGui::PushID(1000 + static_cast<int>(i));
      std::snprintf(line, sizeof(line), Strings::RIG_MARK_CROSS, clip.marks[i].frame + 1, clip.marks[i].id.c_str());
      ImGui::BulletText("%s", line);
      ImGui::SameLine();
      if (ImGui::SmallButton((std::string(Strings::RIG_REMOVE) + "##mark").c_str())) {
        CharacterClip2D next = clip;
        next.marks.erase(next.marks.begin() + static_cast<std::ptrdiff_t>(i));
        (void)setClip(next);
      }
      context.probe.MarkLastItem("characterlab.rig.timeline.mark." + std::to_string(clip.marks[i].frame + 1) + "." + clip.marks[i].id + ".remove");
      ImGui::PopID();
    }
    ImGui::SetNextItemWidth(120.f * context.scale);
    (void)AeEditor::Widgets::InputString("##rig-mark", newMark_, 0, Strings::RIG_MARK_NAME);
    context.probe.MarkLastItem("characterlab.rig.timeline.mark.name");
    ImGui::SameLine();
    ImGui::BeginDisabled(newMark_.empty());
    if (ImGui::Button(Strings::RIG_MARK_ADD)) {
      CharacterClip2D next = clip;
      CharacterMark2D mark;
      mark.frame = frame_;
      mark.id = newMark_;
      // En orden de cuadro, como las lee quien abre el archivo.
      next.marks.insert(std::ranges::upper_bound(next.marks, mark.frame, {}, &CharacterMark2D::frame), mark);
      if (setClip(next)) {
        newMark_.clear();
      }
    }
    context.probe.MarkLastItem("characterlab.rig.timeline.mark.add");
    ImGui::SameLine();
    if (ImGui::Button(Strings::RIG_MARK_ADD_ENTRY)) {
      CharacterClip2D next = clip;
      next.entryMarks.push_back(newMark_);
      if (setClip(next)) {
        newMark_.clear();
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.timeline.mark.entry");
    if (!emitted_.empty()) {
      std::snprintf(line, sizeof(line), Strings::RIG_MARKS_EMITTED, Joined(emitted_).c_str());
      AeEditor::Widgets::Hint(line);
      context.probe.MarkLastItem("characterlab.rig.timeline.emitted");
    }

    // Pistas por pieza (04 §13.1): el dibujo de cada fragmento en el cuadro del escenario. Se publica en la pieza junto con el rig.
    ImGui::SeparatorText(Strings::RIG_PIECE_TRACKS_TITLE);
    AeEditor::Widgets::Hint(Strings::RIG_PIECE_TRACKS_HINT);
    bool anyPiece = false;
    if (own) {
      for (const RigFragment &piece : FragmentsOn(*catalog_, rig.id)) {
        const std::vector<std::string> drawn = PieceFrames(rig, *catalog_, piece.part, piece.fragment, action_, view_);
        const CharacterPart2D *art = catalog_->FindArt(piece.part);
        // Una pieza de un paquete importado (alias:id) no es de este catálogo: su dibujo no se cambia desde aquí.
        if (art == nullptr || piece.part.find(':') != std::string::npos || static_cast<std::size_t>(frame_) >= drawn.size()) {
          continue;
        }
        anyPiece = true;
        const std::string name = piece.part + "." + piece.fragment;
        const std::string &shown = drawn[static_cast<std::size_t>(frame_)];
        ImGui::PushID(name.c_str());
        ImGui::SetNextItemWidth(150.f * context.scale);
        if (ImGui::BeginCombo(name.c_str(), shown.c_str())) {
          for (const CharacterRegion2D &region : art->regions) {
            if (ImGui::Selectable(region.id.c_str(), region.id == shown)) {
              std::vector<std::string> next = drawn;
              next[static_cast<std::size_t>(frame_)] = region.id;
              problem_.clear();
              (void)document.SetPieceFrames(piece.part, piece.fragment, action_, view_, next, problem_);
            }
            context.probe.MarkLastItem("characterlab.rig.timeline.piece." + name + "." + region.id);
          }
          ImGui::EndCombo();
        }
        context.probe.MarkLastItem("characterlab.rig.timeline.piece." + name);
        ImGui::SameLine();
        if (ImGui::SmallButton(Strings::RIG_PIECE_ALL)) {
          problem_.clear();
          (void)document.SetPieceFrames(piece.part, piece.fragment, action_, view_, std::vector<std::string>(drawn.size(), shown), problem_);
        }
        context.probe.MarkLastItem("characterlab.rig.timeline.piece." + name + ".all");
        ImGui::PopID();
      }
    }
    if (!anyPiece) {
      AeEditor::Widgets::Hint(Strings::RIG_PIECE_TRACKS_NONE);
      context.probe.MarkLastItem("characterlab.rig.timeline.piece.none");
    }

    // El movimiento que declara la acción (04 §18): su avance en la vista del escenario, sus apoyos y su silueta.
    ImGui::SeparatorText(Strings::RIG_MOTION_TITLE);
    AeEditor::Widgets::Hint(Strings::RIG_MOTION_HINT);
    const CharacterMotion2D motion = rig.motion.contains(action_) ? rig.motion.at(action_) : CharacterMotion2D{};
    const std::size_t v = static_cast<std::size_t>(view_);
    const auto setMotion = [&](const CharacterMotion2D &next) {
      problem_.clear();
      return document.SetMotion(action_, next, frames, problem_);
    };
    // Un número en su campo: de tomarlo a soltarlo es un solo paso del historial.
    const auto field = [&](const char *id, float &value, const char *probe) {
      ImGui::SetNextItemWidth(64.f * context.scale);
      const bool changed = ImGui::InputFloat(id, &value, 0.f, 0.f, "%.1f");
      if (ImGui::IsItemActivated()) {
        document.Begin(Strings::STEP_SET_MOTION);
      }
      const bool released = ImGui::IsItemDeactivated();
      context.probe.MarkLastItem(probe);
      return std::pair<bool, bool>(changed, released);
    };
    if (own) {
      bool advances = motion.advance[v].has_value();
      std::snprintf(line, sizeof(line), Strings::RIG_MOTION_ADVANCES, ViewText(view_).c_str());
      if (ImGui::Checkbox(line, &advances)) {
        CharacterMotion2D next = motion;
        if (advances) {
          next.advance[v] = std::array<double, 2>{0.0, 0.0};
        } else {
          next.advance[v].reset();
        }
        (void)setMotion(next);
      }
      context.probe.MarkLastItem("characterlab.rig.timeline.advance");
      if (motion.advance[v]) {
        float x = static_cast<float>((*motion.advance[v])[0]);
        float y = static_cast<float>((*motion.advance[v])[1]);
        const std::pair<bool, bool> first = field("##advance-x", x, "characterlab.rig.timeline.advance.x");
        ImGui::SameLine();
        const std::pair<bool, bool> second = field("##advance-y", y, "characterlab.rig.timeline.advance.y");
        ImGui::SameLine();
        ImGui::TextUnformatted(Strings::RIG_MOTION_ADVANCE);
        if (first.first || second.first) {
          CharacterMotion2D next = motion;
          next.advance[v] = std::array<double, 2>{static_cast<double>(x), static_cast<double>(y)};
          (void)setMotion(next);
        }
        if (first.second || second.second) {
          document.End();
        }
      }
    }
    for (std::size_t i = 0; i < motion.support.size(); ++i) {
      ImGui::PushID(2000 + static_cast<int>(i));
      std::snprintf(line, sizeof(line), Strings::RIG_SUPPORT_LINE, motion.support[i].socket.c_str(), motion.support[i].from + 1, motion.support[i].to + 1);
      ImGui::BulletText("%s", line);
      ImGui::SameLine();
      if (ImGui::SmallButton((std::string(Strings::RIG_REMOVE) + "##support").c_str())) {
        CharacterMotion2D next = motion;
        next.support.erase(next.support.begin() + static_cast<std::ptrdiff_t>(i));
        (void)setMotion(next);
      }
      context.probe.MarkLastItem("characterlab.rig.timeline.support." + std::to_string(i) + ".remove");
      ImGui::PopID();
    }
    if (!socket_.empty()) {
      // Un apoyo nuevo del socket elegido en el esqueleto o en el escenario; si acaba antes de empezar, cruza el final del ciclo.
      supportRange_[0] = std::clamp(supportRange_[0], 1, frames);
      supportRange_[1] = std::clamp(supportRange_[1], 1, frames);
      ImGui::SetNextItemWidth(56.f * context.scale);
      ImGui::InputInt("##support-from", &supportRange_[0], 0, 0);
      context.probe.MarkLastItem("characterlab.rig.timeline.support.from");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(56.f * context.scale);
      ImGui::InputInt("##support-to", &supportRange_[1], 0, 0);
      context.probe.MarkLastItem("characterlab.rig.timeline.support.to");
      ImGui::SameLine();
      ImGui::TextUnformatted(Strings::RIG_SUPPORT_RANGE);
      std::snprintf(line, sizeof(line), Strings::RIG_SUPPORT_ADD, socket_.c_str());
      if (ImGui::Button(line)) {
        CharacterMotion2D next = motion;
        CharacterSupport2D support;
        support.socket = socket_;
        support.from = std::clamp(supportRange_[0], 1, frames) - 1;
        support.to = std::clamp(supportRange_[1], 1, frames) - 1;
        next.support.push_back(support);
        (void)setMotion(next);
      }
      context.probe.MarkLastItem("characterlab.rig.timeline.support.add");
    }
    bool stable = motion.silhouette.has_value();
    if (ImGui::Checkbox(Strings::RIG_SILHOUETTE, &stable)) {
      CharacterMotion2D next = motion;
      if (stable) {
        next.silhouette = std::array<double, 2>{DEFAULT_SILHOUETTE, DEFAULT_SILHOUETTE};
      } else {
        next.silhouette.reset();
      }
      (void)setMotion(next);
    }
    context.probe.MarkLastItem("characterlab.rig.timeline.silhouette");
    if (motion.silhouette) {
      float wide = static_cast<float>((*motion.silhouette)[0]);
      float tall = static_cast<float>((*motion.silhouette)[1]);
      const std::pair<bool, bool> first = field("##silhouette-w", wide, "characterlab.rig.timeline.silhouette.w");
      ImGui::SameLine();
      const std::pair<bool, bool> second = field("##silhouette-h", tall, "characterlab.rig.timeline.silhouette.h");
      ImGui::SameLine();
      ImGui::TextUnformatted(Strings::RIG_SILHOUETTE_RANGE);
      if (first.first || second.first) {
        CharacterMotion2D next = motion;
        next.silhouette = std::array<double, 2>{static_cast<double>(std::max(0.f, wide)), static_cast<double>(std::max(0.f, tall))};
        (void)setMotion(next);
      }
      if (first.second || second.second) {
        document.End();
      }
    }

    // Huesos (04 §18): lo que mide cada uno en lo ya dibujado pasa a ser su rango.
    ImGui::SeparatorText(Strings::RIG_BONES_TITLE);
    AeEditor::Widgets::Hint(Strings::RIG_BONES_HINT);
    ImGui::Text(Strings::RIG_BONES_COUNT, static_cast<int>(rig.bones.size()));
    context.probe.MarkLastItem("characterlab.rig.timeline.bones");
    ImGui::SetNextItemWidth(64.f * context.scale);
    ImGui::InputFloat(Strings::RIG_BONES_MARGIN, &boneMargin_, 0.f, 0.f, "%.1f");
    boneMargin_ = std::clamp(boneMargin_, 0.f, MAX_BONE_MARGIN);
    context.probe.MarkLastItem("characterlab.rig.timeline.bones.margin");
    if (ImGui::Button(Strings::RIG_BONES_MEASURE)) {
      (void)document.MeasureBones(static_cast<double>(boneMargin_));
    }
    context.probe.MarkLastItem("characterlab.rig.timeline.bones.measure");
    ImGui::SameLine();
    ImGui::BeginDisabled(rig.bones.empty());
    if (ImGui::Button(Strings::RIG_BONES_CLEAR)) {
      (void)document.ClearBones();
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.timeline.bones.clear");

    // Guardar la acción como plantilla de clip (5E.3, 04 §13.2): una MINOR del catálogo. Un plan preparado con otra revisión del rig o con
    // otra acción llevaría otros bytes: se descarta.
    if (clipTemplate_.plan && (document.Revision() != clipTemplateRevision_ || clipTemplateAction_ != action_)) {
      clipTemplate_.plan.reset();
    }
    ImGui::SeparatorText(Strings::RIG_CLIP_TEMPLATE_TITLE);
    AeEditor::Widgets::Hint(Strings::RIG_CLIP_TEMPLATE_HINT);
    ImGui::SetNextItemWidth(180.f * context.scale);
    if (AeEditor::Widgets::InputString("##rig-clip-template-id", clipTemplateId_, 0, Strings::RIG_TEMPLATE_ID)) {
      clipTemplate_.plan.reset();
    }
    context.probe.MarkLastItem("characterlab.rig.timeline.template.id");
    ImGui::BeginDisabled(clipTemplateId_.empty() || clipTemplate_.plan.has_value());
    if (ImGui::Button(Strings::RIG_CLIP_TEMPLATE_SAVE)) {
      clipTemplate_.problems.clear();
      clipTemplate_.message.clear();
      clipTemplate_.plan = bench.PlanClipTemplatePublish(action_, clipTemplateId_, clipTemplate_.problems);
      clipTemplateRevision_ = document.Revision();
      clipTemplateAction_ = action_;
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.rig.timeline.template.save");
    if (clipTemplate_.plan) {
      std::snprintf(line, sizeof(line), Strings::RIG_CLIP_TEMPLATE_PLAN, action_.c_str(), clipTemplate_.plan->clipTemplate.c_str(), clipTemplate_.plan->to.catalogId.c_str(),
                    clipTemplate_.plan->to.catalogVersion.c_str(), clipTemplate_.plan->from.catalogVersion.c_str());
      ImGui::TextWrapped("%s", line);
      context.probe.MarkLastItem("characterlab.rig.timeline.template.plan");
    }
    Confirm(context, bench, clipTemplate_, "characterlab.rig.timeline.template");

    // Revisión visual (04 §18): la hoja de contacto de la acción en la vista del escenario, con lo publicado encima si hay con qué comparar.
    ImGui::SeparatorText(Strings::RIG_REVIEW_TITLE);
    AeEditor::Widgets::Hint(Strings::RIG_REVIEW_HINT);
    const std::shared_ptr<const CharacterCatalog2D> source = bench.RigCheckCurrent() && bench.RigChecked().catalog ? bench.RigChecked().catalog : catalog_;
    std::vector<std::string> users;
    for (const CharacterDefinition &definition : source->Model().Definitions()) {
      const CharacterRig2D *used = source->RigOf(definition.id);
      if (used != nullptr && used->id == rig.id) {
        users.push_back(definition.id);
      }
    }
    if (users.empty()) {
      AeEditor::Widgets::Hint(Strings::RIG_PIECES_NONE);
      context.probe.MarkLastItem("characterlab.rig.timeline.review.none");
      return;
    }
    if (std::ranges::find(users, reviewDefinition_) == users.end()) {
      reviewDefinition_ = users.front();
    }
    if (users.size() > 1) {
      ImGui::SetNextItemWidth(140.f * context.scale);
      if (ImGui::BeginCombo(Strings::RIG_REVIEW_OF, reviewDefinition_.c_str())) {
        for (const std::string &definition : users) {
          if (ImGui::Selectable(definition.c_str(), definition == reviewDefinition_)) {
            reviewDefinition_ = definition;
          }
          context.probe.MarkLastItem("characterlab.rig.timeline.review.definition." + definition);
        }
        ImGui::EndCombo();
      }
      context.probe.MarkLastItem("characterlab.rig.timeline.review.definition");
    }
    ImGui::SetNextItemWidth(90.f * context.scale);
    ImGui::InputInt(Strings::RIG_REVIEW_SCALE, &reviewScale_);
    reviewScale_ = std::clamp(reviewScale_, 1, MAX_REVIEW_SCALE);
    context.probe.MarkLastItem("characterlab.rig.timeline.review.scale");
    if (ImGui::Button(Strings::RIG_REVIEW_EXPORT)) {
      problem_.clear();
      reviewFile_.clear();
      if (const std::optional<std::filesystem::path> file = bench.ExportContactSheet(reviewDefinition_, action_, view_, reviewScale_, problem_)) {
        reviewFile_ = AeProject::Text::PathToUtf8(*file);
      }
    }
    context.probe.MarkLastItem("characterlab.rig.timeline.review.export");
    if (!reviewFile_.empty()) {
      std::snprintf(line, sizeof(line), Strings::EXPORTED, reviewFile_.c_str());
      ImGui::TextWrapped("%s", line);
      context.probe.MarkLastItem("characterlab.rig.timeline.review.file");
    }
  }
} // namespace AeCharacterLab
