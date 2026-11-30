#pragma once

#include "Editor/EditorPanel.h"

#include <cstddef>
#include <string>

namespace AeEditor {
  class BuildRunner;
  class EditorApp;

  std::string BuildRefusalText(const BuildRunner &runner); // por qué no empezó, vacío si empezó

  // Panel Compilación con salida y errores de la raíz abierta.
  class BuildPanel final : public EditorPanel {
  private:
    EditorApp &app_;
    bool follow_ = true; // la salida baja sola salvo si se subió a leer
    float lastScroll_ = 0.f; // posición anterior, si baja fue quien lee
    std::size_t shownLines_ = 0; // para bajar al final solo cuando llega salida nueva

  public:
    explicit BuildPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };
} // namespace AeEditor
