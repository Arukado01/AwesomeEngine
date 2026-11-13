#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/ProjectManager.h"

#include <optional>
#include <string>

namespace AeEditor {
  // Panel Catálogo (Docs 12 §7 y 4C.2): perfiles y capacidades del generador, como ae-project list --all y describe.
  // Solo lee: lo que se puede pedir al crear un juego, con su estado y la fase de lo planificado.
  class CatalogPanel final : public EditorPanel {
  private:
    EngineInfo engine_;
    bool loaded_ = false; // ya se intentó cargar: el catálogo se lee la primera vez que se dibuja
    std::optional<AeProject::Catalog> catalog_;
    std::string error_;

  public:
    explicit CatalogPanel(EngineInfo engine);
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };
} // namespace AeEditor
