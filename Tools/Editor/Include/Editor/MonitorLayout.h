#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

// Monitor de cada panel suelto y adónde vuelve.
namespace AeEditor {
  // Rectángulo de pantalla desde la esquina del monitor principal.
  struct ScreenRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    bool Empty() const { return width <= 0 || height <= 0; }
    bool operator==(const ScreenRect &) const = default;
  };

  // Monitor conectado con su nombre y área de trabajo.
  struct MonitorArea {
    std::string id;
    ScreenRect work;
  };

  // Monitor y esquina de un panel fuera de la principal.
  struct PanelAnchor {
    std::string panel; // «[Window][nombre]» suelto o «DockNode 0x0000000A» en grupo
    std::string monitor;
    int x = 0;
    int y = 0;

    bool operator==(const PanelAnchor &) const = default;
  };

  // Lo que hizo PlacePanels con los paneles sueltos.
  struct PanelPlacement {
    std::string imgui; // ajustes con posiciones corregidas, igual si nada cambió
    std::vector<std::string> moved; // vuelven a su monitor, que cambió de sitio o tamaño
    std::vector<std::string> returned; // sin monitor y fuera de todos, vuelven a la principal
  };

  // Al guardar, el monitor de cada panel con ventana propia.
  std::vector<PanelAnchor> AnchorPanels(std::string_view imgui, std::span<const MonitorArea> monitors);

  // Devuelve cada panel a su monitor o a la principal.
  PanelPlacement PlacePanels(std::string_view imgui, std::span<const PanelAnchor> anchors, std::span<const MonitorArea> monitors,
                             const ScreenRect &main);
} // namespace AeEditor
