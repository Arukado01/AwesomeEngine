#pragma once

#include "Editor/EditorPanel.h"

#include <cstddef>
#include <string>

namespace AeEditor {
  class BuildRunner;
  class EditorApp;

  std::string BuildRefusalText(const BuildRunner &runner); // por qué no empezó, como lo lee el usuario; vacío si empezó

  // Panel Compilación (4C.4): configurar, compilar, probar y jugar la raíz abierta, con su salida y sus errores.
  class BuildPanel final : public EditorPanel {
  private:
    EditorApp &app_;
    bool follow_ = true; // la salida baja sola con cada línea nueva, salvo si se subió a leer algo anterior
    float lastScroll_ = 0.f; // posición de la salida en el frame anterior: si baja de ahí, fue quien la lee
    std::size_t shownLines_ = 0; // para bajar al final solo cuando llega salida nueva

  public:
    explicit BuildPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };
} // namespace AeEditor
