#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/Preferences.h"

#include <filesystem>
#include <string>

namespace AeEditor {
  // Preferencias del usuario. Edita el modelo; el marco aplica y guarda el cambio al empezar el frame siguiente.
  class PreferencesPanel final : public EditorPanel {
  private:
    PreferencesModel &model_;
    std::string home_; // carpeta del editor, ya como texto; vacía si no hay
    float editing_ = 1.f; // valor del deslizador mientras se arrastra: la escala no se aplica hasta soltarlo
    bool dragging_ = false;
    std::string codeEditor_; // orden del editor de código mientras se escribe
    bool editingCode_ = false;

  public:
    PreferencesPanel(PreferencesModel &model, const std::filesystem::path &home);

    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };
} // namespace AeEditor
