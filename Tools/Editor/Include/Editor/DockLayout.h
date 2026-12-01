#pragma once

#include "Editor/EditorPanel.h"

#include <imgui.h>

#include <span>

// Distribución de los paneles dentro del área de acoplamiento.
// Único módulo del editor que usa la API interna de Dear ImGui: si una versión nueva la cambia, solo se toca DockLayout.cpp.
namespace AeEditor::DockLayout {
  // Un panel y la zona donde nace. window es el nombre de su ventana de Dear ImGui.
  struct Assignment {
    const char *window;
    DockSlot slot;
  };

  bool Exists(ImGuiID dockspace); // false en el primer arranque o si la distribución guardada no trae el área de acoplamiento

  // Reconstruye la distribución predeterminada: abajo a todo lo ancho, izquierda, derecha y el centro para el juego.
  // Va dentro de un frame y antes de ImGui::DockSpace(). Los paneles cerrados conservan su zona para cuando se abran.
  void BuildDefault(ImGuiID dockspace, ImVec2 size, std::span<const Assignment> assignments);

  // Dónde está un panel. Vale entre dos frames o dentro de uno, después de dibujar el panel.
  struct Placement {
    bool known = false; // Dear ImGui tiene una ventana con ese nombre
    bool shown = false; // se dibujó en el último frame (abierto, aunque su pestaña no sea la seleccionada)
    bool docked = false; // forma parte de un nodo de acoplamiento con pestañas a la vista
    bool inDockSpace = false; // ese nodo pertenece al área de acoplamiento, no a un grupo flotante
    bool tabSelected = false; // acoplado y con su pestaña delante
    ImGuiID node = 0; // nodo donde está acoplado; 0 si flota suelto
    int tabs = 0; // paneles que comparten ese nodo, contándolo a él
    ImVec2 min, max; // rectángulo que ocupa: el de su nodo si está acoplado
    ImVec2 handleMin, handleMax; // por dónde se agarra para moverlo: su pestaña o su barra de título
    bool inMainViewport = true; // false cuando vive en una ventana del sistema propia (fase 4E)
    ImGuiID viewport = 0; // viewport donde se dibuja; 0 si todavía no tiene
  };

  Placement Describe(const char *window);

  // El nodo central, donde se verá el juego.
  struct Central {
    bool exists = false;
    bool empty = true; // ningún panel acoplado en él
    ImVec2 min, max;
  };

  Central DescribeCentral(ImGuiID dockspace);
  bool Dragging(); // se está arrastrando una ventana: el área de acoplamiento enseña sus casillas y nada debe taparlas

  // Escribe un aviso centrado en el nodo central mientras esté vacío, con la fuente y el color de texto apagado vigentes.
  // Se dibuja en el propio fondo del área de acoplamiento: cualquier panel, acoplado o flotante, queda por encima.
  void DrawCentralHint(ImGuiID dockspace, const char *text);
  // En una zona con pestañas, elige la de esa ventana: enfocarla no lo hace en Dear ImGui 1.91.9. Va después de su Begin.
  void SelectTab(const char *window);
  bool TabSelected(const char *window); // su pestaña es la elegida en su zona (o no comparte zona)
} // namespace AeEditor::DockLayout
