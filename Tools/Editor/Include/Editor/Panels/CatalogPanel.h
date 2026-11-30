#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/ProjectManager.h"

#include <optional>
#include <string>

namespace AeEditor {
  // Panel Catálogo con perfiles y capacidades, solo lectura.
  class CatalogPanel final : public EditorPanel {
  private:
    EngineInfo engine_;
    bool loaded_ = false; // ya se intentó cargar al primer dibujo
    std::optional<AeProject::Catalog> catalog_;
    std::string error_;

  public:
    explicit CatalogPanel(EngineInfo engine);
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };
} // namespace AeEditor
