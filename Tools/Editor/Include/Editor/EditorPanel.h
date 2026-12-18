#pragma once

#include <imgui.h>

namespace AeEditor {
  class UiProbe;

  // Cada espacio de trabajo abre los paneles de una tarea.
  enum class Workspace { General, Debug, Characters, Levels };

  // Zona de la distribución predeterminada donde nace un panel.
  enum class DockSlot { Center, Left, Right, Bottom, Floating };

  constexpr unsigned WorkspaceBit(Workspace workspace) { return 1u << static_cast<unsigned>(workspace); }
  inline constexpr unsigned NO_WORKSPACE = 0u; // el panel solo se abre cuando el usuario lo pide
  inline constexpr unsigned EVERY_WORKSPACE =
      WorkspaceBit(Workspace::General) | WorkspaceBit(Workspace::Debug) | WorkspaceBit(Workspace::Characters) | WorkspaceBit(Workspace::Levels);
  // Espacios que abren los paneles del juego de la raíz.
  inline constexpr unsigned GAME_WORKSPACES = WorkspaceBit(Workspace::General) | WorkspaceBit(Workspace::Debug);

  // Ruta de textura que se arrastra de Contenido al nivel.
  inline constexpr const char *TEXTURE_PAYLOAD = "ae.texture";

  struct PanelInfo {
    const char *id; // estable, identifica al panel en las distribuciones
    const char *title; // visible, cambia sin perder la distribución
    DockSlot slot; // zona de la distribución predeterminada
    unsigned workspaces; // máscara de espacios que lo abren por defecto
    ImVec2 minimumSize; // tamaño mínimo flotante antes de escalar
    bool needsRoot = false; // solo con una raíz abierta, como el Explorador
    bool fill = false; // llena el panel sin márgenes, como la vista de juego
  };

  // Lo que el marco presta a un panel al dibujar.
  struct PanelContext {
    UiProbe &probe; // marca controles para las pruebas de integración
    float scale; // escala del texto para los tamaños fijos
  };

  // Ventana acoplable que solo dibuja, la lógica va aparte.
  class EditorPanel {
  public:
    virtual ~EditorPanel() = default;

    virtual const PanelInfo &Info() const = 0;
    virtual void Draw(PanelContext &context) = 0; // entre Begin y End, con la fuente de contenido
  };
} // namespace AeEditor
