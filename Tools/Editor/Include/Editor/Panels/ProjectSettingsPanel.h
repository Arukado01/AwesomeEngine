#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/ProjectSettings.h"

#include <filesystem>
#include <string>

namespace AeEditor {
  class EditorApp;

  inline constexpr const char *PROJECT_SETTINGS_PANEL = "project_settings"; // identidad estable del panel en las distribuciones

  // Edita Content/Config.json con los diagnósticos del motor.
  class ProjectSettingsPanel final : public EditorPanel {
  private:
    EditorApp &app_;
    ConfigDraft draft_;
    std::filesystem::path root_; // raíz del borrador, si cambia se relee
    int revision_ = -1; // revisión de la vista al mirar el archivo
    bool changedOutside_ = false; // cambió fuera con cambios sin guardar
    std::string message_; // resultado del último guardado
    bool messageIsError_ = false;

    void Reload();

  public:
    explicit ProjectSettingsPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };
} // namespace AeEditor
