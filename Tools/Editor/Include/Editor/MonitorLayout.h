#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

// Paneles fuera de la ventana principal y sus monitores (fase 4E, Docs 12 §18): en qué monitor estaba cada uno y adónde vuelve.
// Trabaja sobre el texto de ajustes de Dear ImGui que guarda una distribución, sin ventana: se prueba sin monitores reales.
namespace AeEditor {
  // Un rectángulo de la pantalla en píxeles; el origen es la esquina superior izquierda del monitor principal.
  struct ScreenRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    bool Empty() const { return width <= 0 || height <= 0; }
    bool operator==(const ScreenRect &) const = default;
  };

  // Un monitor conectado: su nombre en el sistema (\\.\DISPLAY2) y su área de trabajo, sin la barra de tareas.
  struct MonitorArea {
    std::string id;
    ScreenRect work;
  };

  // Dónde estaba un panel fuera de la ventana principal: su monitor y su esquina respecto al área de trabajo de ese monitor.
  struct PanelAnchor {
    std::string panel; // «[Window][nombre]» si es un panel suelto; «DockNode 0x0000000A» si es un grupo de paneles acoplados entre sí
    std::string monitor;
    int x = 0;
    int y = 0;

    bool operator==(const PanelAnchor &) const = default;
  };

  // Lo que hizo PlacePanels con los paneles que viven en su propia ventana del sistema.
  struct PanelPlacement {
    std::string imgui; // el texto de ajustes con las posiciones corregidas; igual al de entrada si nada cambió
    std::vector<std::string> moved; // vuelven a su monitor, que cambió de sitio o de tamaño
    std::vector<std::string> returned; // su monitor no está y quedaban fuera de todos: pasan a la ventana principal
  };

  // Al guardar: el monitor de cada panel que vive en su propia ventana del sistema. Los de la ventana principal no se anotan.
  std::vector<PanelAnchor> AnchorPanels(std::string_view imgui, std::span<const MonitorArea> monitors);

  // Al cargar: cada panel vuelve a su monitor si sigue conectado, al mismo punto, sin perder la franja por la que se agarra.
  // Si su monitor no está pero el panel se ve en otro, se queda donde estaba.
  // Si no se ve en ninguno, pasa a la ventana principal (main, en coordenadas de pantalla) sin salirse de ella (ED-13).
  // Con main vacío (principal minimizada), el perdido va al monitor principal y sigue en su propia ventana.
  PanelPlacement PlacePanels(std::string_view imgui, std::span<const PanelAnchor> anchors, std::span<const MonitorArea> monitors,
                             const ScreenRect &main);
} // namespace AeEditor
