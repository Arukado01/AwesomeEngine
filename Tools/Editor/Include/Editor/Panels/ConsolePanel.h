#pragma once

#include "Editor/ConsoleLog.h"
#include "Editor/EditorPanel.h"

#include <cstdint>
#include <string>

namespace AeEditor {
  // Consola con mensajes del editor y del motor, con filtros.
  class ConsolePanel final : public EditorPanel {
  private:
    ConsoleLog &log_;
    ConsoleFilter filter_;
    int level_ = 0; // opción elegida en el desplegable de nivel
    bool follow_ = true; // la lista baja sola cuando llega un mensaje
    std::uint64_t seen_ = 0; // último mensaje que ya estaba al dibujar

  public:
    explicit ConsolePanel(ConsoleLog &log);

    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };
} // namespace AeEditor
