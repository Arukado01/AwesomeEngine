#include "Editor/Panels/CatalogPanel.h"

#include "Editor/Strings.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Text.h"

#include <cstdio>

namespace AeEditor {
  namespace {
    std::string Joined(const std::vector<std::string> &values) {
      std::string text;
      for (const std::string &value : values) {
        text += (text.empty() ? "" : ", ") + value;
      }
      return text.empty() ? std::string(Strings::CATALOG_NONE) : text;
    }

    void Line(const char *format, const std::string &value) {
      char buffer[1024];
      std::snprintf(buffer, sizeof(buffer), format, value.c_str());
      ImGui::TextWrapped("%s", buffer);
    }
  } // namespace

  CatalogPanel::CatalogPanel(EngineInfo engine) : engine_(std::move(engine)) {}

  const PanelInfo &CatalogPanel::Info() const {
    // Sin espacio de trabajo: se abre desde Herramientas o desde Ventana, y nace a la derecha.
    static const PanelInfo info{"catalog", Strings::PANEL_CATALOG, DockSlot::Right, NO_WORKSPACE, ImVec2(320.f, 200.f)};
    return info;
  }

  void CatalogPanel::Draw(PanelContext &context) {
    if (!loaded_) {
      loaded_ = true;
      try {
        catalog_ = AeProject::LoadCatalog(engine_.catalogDir);
      } catch (const AeProject::Failure &failure) {
        error_ = failure.Problems().empty() ? failure.what() : AeProject::Format(failure.Problems().front());
      } catch (const std::exception &cause) {
        error_ = AeProject::Text::PathToUtf8(engine_.catalogDir) + ": " + cause.what();
      }
    }
    if (!catalog_) {
      Widgets::Error(error_);
      return;
    }
    char header[512];
    std::snprintf(header, sizeof(header), Strings::CATALOG_HEADER, catalog_->catalogVersion, catalog_->summary.c_str());
    ImGui::TextWrapped("%s", header);

    if (ImGui::CollapsingHeader(Strings::CATALOG_PROFILES, ImGuiTreeNodeFlags_DefaultOpen)) {
      for (const auto &[key, profile] : catalog_->profiles) {
        char phase[128];
        std::snprintf(phase, sizeof(phase), Strings::CATALOG_PLANNED, profile.phase.c_str());
        const std::string label = key + "  ·  " + (profile.available ? Strings::CATALOG_AVAILABLE : phase) + "###profile." + key;
        if (ImGui::TreeNode(label.c_str())) {
          ImGui::TextWrapped("%s", profile.summary.c_str());
          Line(Strings::CATALOG_REQUIRED, Joined(profile.required));
          Line(Strings::CATALOG_DEFAULTS, Joined(profile.defaults));
          Line(Strings::CATALOG_OPTIONAL, Joined(profile.optional));
          Line(Strings::CATALOG_EXAMPLE, profile.example);
          Line(Strings::CATALOG_TEST, profile.acceptanceTest);
          ImGui::TreePop();
        }
        context.probe.MarkLastItem("catalog.profile." + key);
      }
    }
    if (ImGui::CollapsingHeader(Strings::CATALOG_MODULES, ImGuiTreeNodeFlags_DefaultOpen)) {
      for (const auto &[id, module] : catalog_->modules) {
        char phase[128];
        std::snprintf(phase, sizeof(phase), Strings::CATALOG_PLANNED, module.phase.c_str());
        const std::string label = id + "@" + std::to_string(module.version) + "  ·  " + (module.available ? Strings::CATALOG_AVAILABLE : phase) + "###module." + id;
        if (ImGui::TreeNode(label.c_str())) {
          ImGui::TextWrapped("%s", module.summary.c_str());
          Line(Strings::CATALOG_REQUIRES, Joined(module.dependencies));
          Line(Strings::CATALOG_EXAMPLE, module.example);
          Line(Strings::CATALOG_TEST, module.acceptanceTest);
          ImGui::TreePop();
        }
        context.probe.MarkLastItem("catalog.module." + id);
      }
    }
  }
} // namespace AeEditor
