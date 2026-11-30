#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/Preferences.h"

#include <filesystem>
#include <string>

namespace AeEditor {
  // Preferencias que el marco aplica y guarda al siguiente frame.
  class PreferencesPanel final : public EditorPanel {
  private:
    PreferencesModel &model_;
    std::string home_; // carpeta del editor en texto, vacía si no hay
    float editing_ = 1.f; // valor al arrastrar, la escala se aplica al soltar
    bool dragging_ = false;
    std::string codeEditor_; // orden del editor de código mientras se escribe
    bool editingCode_ = false;

  public:
    PreferencesPanel(PreferencesModel &model, const std::filesystem::path &home);

    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };
} // namespace AeEditor
