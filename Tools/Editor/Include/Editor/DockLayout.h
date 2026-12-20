#pragma once

#include "Editor/EditorPanel.h"

#include <imgui.h>

#include <span>

// Reparto de paneles con la API interna de Dear ImGui.
namespace AeEditor::DockLayout {
  // Un panel y la zona donde nace.
  struct Assignment {
    const char *window;
    DockSlot slot;
    bool open = true; // abierto cuenta al partir su columna, cerrado espera
  };

  bool Exists(ImGuiID dockspace); // false al primer arranque o si la distribución no la trae
  float StackedMinHeight(); // alto mínimo de un recuadro apilado en un lado
  float SideTabsWidth(); // ancho de la tira lateral, alto de una barra de pestañas

  // Rehace el reparto por defecto, con el juego al centro.
  void BuildDefault(ImGuiID dockspace, ImVec2 size, std::span<const Assignment> assignments);

  // Área de acoplamiento con tiras de pestañas en los lados.
  void DrawDockSpace(ImGuiID dockspace);

  // Dónde está un panel tras dibujarlo.
  struct Placement {
    bool known = false; // Dear ImGui tiene una ventana con ese nombre
    bool shown = false; // se dibujó en el último frame, aunque no esté delante
    bool docked = false; // en un nodo con pestañas a la vista
    bool inDockSpace = false; // nodo del área de acoplamiento, no flotante
    bool tabSelected = false; // acoplado y con su pestaña delante
    ImGuiID node = 0; // nodo donde se acopla, 0 si flota
    int tabs = 0; // paneles que comparten ese nodo, contándolo a él
    ImVec2 min, max; // rectángulo que ocupa, el de su nodo si se acopla
    ImVec2 handleMin, handleMax; // pestaña o barra de título para moverlo
    bool sideTab = false; // pestaña en la tira lateral, con el nombre girado
    ImVec2 closeMin, closeMax; // la X de su pestaña, vacía si no se ve
    bool inMainViewport = true; // false cuando vive en una ventana del sistema propia
    ImGuiID viewport = 0; // viewport donde se dibuja, 0 si aún no tiene
  };

  Placement Describe(const char *window);

  // El nodo central, donde se verá el juego.
  struct Central {
    bool exists = false;
    bool empty = true; // ningún panel acoplado en él
    ImVec2 min, max;
  };

  Central DescribeCentral(ImGuiID dockspace);
  bool Dragging(); // se arrastra una ventana, nada debe tapar las casillas

  // Aviso centrado en el nodo central mientras esté vacío.
  void DrawCentralHint(ImGuiID dockspace, const char *text);
  // Elige la pestaña de la ventana, tras su Begin.
  void SelectTab(const char *window);
  bool TabSelected(const char *window); // su pestaña está elegida o no comparte zona
} // namespace AeEditor::DockLayout
