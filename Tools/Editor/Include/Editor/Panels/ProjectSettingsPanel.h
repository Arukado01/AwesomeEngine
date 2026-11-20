#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/ProjectSettings.h"

#include <filesystem>
#include <string>

namespace AeEditor {
  class EditorApp;

  inline constexpr const char *PROJECT_SETTINGS_PANEL = "project_settings"; // identidad estable del panel en las distribuciones

  // Ajustes del proyecto (4C.8, Docs 12 §7): Content/Config.json de la raíz abierta, con los diagnósticos del motor al editar.
  // Trabaja sobre el archivo: lo cambiado se aplica cuando el juego vuelve a arrancar.
  class ProjectSettingsPanel final : public EditorPanel {
  private:
    EditorApp &app_;
    ConfigDraft draft_;
    std::filesystem::path root_; // la raíz del borrador; si cambia, se vuelve a leer
    int revision_ = -1; // la de la vista la última vez que se miró el archivo
    bool changedOutside_ = false; // el archivo cambió fuera del editor mientras había cambios sin guardar
    std::string message_; // resultado del último guardado
    bool messageIsError_ = false;

    void Reload();

  public:
    explicit ProjectSettingsPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };
} // namespace AeEditor
