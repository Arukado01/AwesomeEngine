#include "CharacterLab/Strings.h"
#include "CharacterLab/Workspace.h"
#include "Panels.h"

#include "Editor/EditorApp.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <optional>
#include <string>

namespace AeCharacterLab {
  namespace {
    // Lo que se pidió en la lista: se aplica después de recorrerla, porque cambia las capas.
    struct Request {
      enum class Kind { Visible, Locked, Select } kind;
      LayerId id;
      bool value;
    };

    // «Capa N» con el primer N que ninguna capa usa.
    std::string NewLayerName(const LayerStack &layers) {
      for (int n = static_cast<int>(layers.Count()) + 1;; ++n) {
        char name[64];
        std::snprintf(name, sizeof(name), Strings::LAYER_NEW, n);
        if (std::ranges::none_of(layers.Layers(), [&](const Layer &layer) { return layer.name == name; })) {
          return name;
        }
      }
    }

    // «<nombre> copia»; si no cabe en el límite de nombre, la copia conserva el nombre original.
    std::string CopyName(const std::string &original) {
      char name[256];
      std::snprintf(name, sizeof(name), Strings::LAYER_COPY, original.c_str());
      return ValidLayerName(name) ? std::string(name) : original;
    }
  } // namespace

  const AeEditor::PanelInfo &LayersPanel::Info() const {
    static const AeEditor::PanelInfo info{LAYERS_PANEL, Strings::PANEL_LAYERS, AeEditor::DockSlot::Right,
                                          AeEditor::WorkspaceBit(AeEditor::Workspace::Characters), ImVec2(220.f, 200.f)};
    return info;
  }

  void LayersPanel::Draw(AeEditor::PanelContext &context) {
    Workbench &bench = lab_->Update();
    DrawingDocument *document = bench.Document();
    if (document == nullptr) {
      nameActive_ = false;
      opacityActive_ = false;
      AeEditor::Widgets::Hint(Strings::NO_DRAWING);
      return;
    }
    HistoryShortcuts(*document, lab_->Tools());

    // De delante (arriba) a atrás (abajo), como se ven; los índices de las marcas cuentan desde el fondo.
    std::optional<Request> request;
    const std::vector<Layer> &layers = document->Layers().Layers();
    for (std::size_t index = layers.size(); index-- > 0;) {
      const Layer &layer = layers[index];
      const std::string probe = "characterlab.layer." + std::to_string(index);
      ImGui::PushID(static_cast<int>(layer.id));
      bool visible = layer.visible;
      if (ImGui::Checkbox("##visible", &visible)) {
        request = Request{Request::Kind::Visible, layer.id, visible};
      }
      context.probe.MarkLastItem(probe + ".visible");
      ImGui::SetItemTooltip("%s", Strings::LAYER_VISIBLE);
      ImGui::SameLine();
      bool locked = layer.locked;
      if (ImGui::Checkbox("##locked", &locked)) {
        request = Request{Request::Kind::Locked, layer.id, locked};
      }
      context.probe.MarkLastItem(probe + ".locked");
      ImGui::SetItemTooltip("%s", Strings::LAYER_LOCKED);
      ImGui::SameLine();
      std::string label = layer.name;
      if (!layer.visible) {
        label += std::string(" ") + Strings::LAYER_HIDDEN_MARK;
      }
      if (layer.locked) {
        label += std::string(" ") + Strings::LAYER_LOCKED_MARK;
      }
      if (ImGui::Selectable(label.c_str(), layer.id == document->Active())) {
        request = Request{Request::Kind::Select, layer.id, true};
      }
      context.probe.MarkLastItem(probe);
      ImGui::PopID();
    }
    if (request) {
      lab_->Settle(); // lo que flota se asienta en la capa de la que salió antes de cambiar nada
      switch (request->kind) {
      case Request::Kind::Visible:
        document->SetLayerVisible(request->id, request->value);
        break;
      case Request::Kind::Locked:
        document->SetLayerLocked(request->id, request->value);
        break;
      case Request::Kind::Select:
        document->SelectLayer(request->id);
        break;
      }
    }

    const Layer *active = document->ActiveLayer();
    if (active == nullptr) {
      return;
    }
    const LayerId id = active->id;
    ImGui::Separator();

    // Nombre: se aplica al soltar el campo; uno que no vale se descarta y se avisa.
    if (!nameActive_) {
      name_ = active->name;
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    AeEditor::Widgets::InputString("##name", name_, 0, Strings::LAYER_NAME);
    context.probe.MarkLastItem("characterlab.layer.name");
    nameActive_ = ImGui::IsItemActive();
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      lab_->Settle();
      nameRejected_ = name_ != active->name && !document->RenameLayer(id, name_);
    }
    if (nameRejected_) {
      AeEditor::Widgets::Error(Strings::LAYER_NAME_RULE);
    }

    // Opacidad: arrastrar el control entero es un solo paso del historial.
    int opacity = document->ActiveLayer()->opacity;
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool changed = ImGui::SliderInt("##opacity", &opacity, 0, 100, "%d%%");
    context.probe.MarkLastItem("characterlab.layer.opacity");
    ImGui::SetItemTooltip("%s", Strings::LAYER_OPACITY);
    if (ImGui::IsItemActivated()) {
      lab_->Settle();
      document->Begin(Strings::STEP_LAYER_OPACITY);
      opacityActive_ = true;
    }
    if (changed) {
      document->SetLayerOpacity(id, opacity);
    }
    if (opacityActive_ && !ImGui::IsItemActive()) {
      document->End(); // sin cambios no deja paso
      opacityActive_ = false;
    }

    // Crear, duplicar, eliminar y reordenar la capa activa.
    const std::size_t index = document->Layers().IndexOf(id).value_or(0);
    ImGui::BeginDisabled(!document->CanAddLayer());
    if (ImGui::Button(Strings::LAYER_ADD)) {
      lab_->Settle();
      document->AddLayer(NewLayerName(document->Layers()));
    }
    context.probe.MarkLastItem("characterlab.layers.add");
    ImGui::SameLine();
    if (ImGui::Button(Strings::LAYER_DUPLICATE)) {
      lab_->Settle();
      document->DuplicateLayer(id, CopyName(document->ActiveLayer()->name));
    }
    context.probe.MarkLastItem("characterlab.layers.duplicate");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!document->CanRemoveLayer(id));
    if (ImGui::Button(Strings::LAYER_REMOVE)) {
      lab_->Settle();
      document->RemoveLayer(id);
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.layers.remove");
    ImGui::BeginDisabled(index + 1 >= document->Layers().Count());
    if (ImGui::Button(Strings::LAYER_UP)) {
      lab_->Settle();
      document->MoveLayer(id, index + 1);
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.layers.up");
    ImGui::SameLine();
    ImGui::BeginDisabled(index == 0);
    if (ImGui::Button(Strings::LAYER_DOWN)) {
      lab_->Settle();
      document->MoveLayer(id, index - 1);
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.layers.down");

    // Una imagen PNG como capa nueva, encima de la activa y recortada al lienzo.
    ImGui::SameLine();
    if (ImGui::Button(Strings::LAYER_IMPORT)) {
      lab_->Settle();
      problem_.clear();
      if (const auto file = lab_->App().PickFile(ImGui::GetWindowViewport()->PlatformHandle, Strings::PICK_PNG)) {
        (void)bench.ImportLayer(*file, problem_);
      }
    }
    context.probe.MarkLastItem("characterlab.layers.import");
    if (!problem_.empty()) {
      AeEditor::Widgets::Error(problem_);
    }
  }
} // namespace AeCharacterLab
