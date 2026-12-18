#pragma once

#include <imgui.h>

namespace AeEditor {
  class UiProbe;

  // Espacios de trabajo: cada uno abre por defecto los paneles de una tarea. Personajes es el de CharacterLab; Niveles, el del editor de niveles.
  enum class Workspace { General, Debug, Characters, Levels };

  // Zona de la distribución predeterminada donde nace un panel.
  enum class DockSlot { Center, Left, Right, Bottom, Floating };

  constexpr unsigned WorkspaceBit(Workspace workspace) { return 1u << static_cast<unsigned>(workspace); }
  inline constexpr unsigned NO_WORKSPACE = 0u; // el panel solo se abre cuando el usuario lo pide
  inline constexpr unsigned EVERY_WORKSPACE =
      WorkspaceBit(Workspace::General) | WorkspaceBit(Workspace::Debug) | WorkspaceBit(Workspace::Characters) | WorkspaceBit(Workspace::Levels);
  // Los del juego de la raíz: el Explorador, Contenido, Detalles, Compilación y la vista de juego no estorban al dibujar.
  inline constexpr unsigned GAME_WORKSPACES = WorkspaceBit(Workspace::General) | WorkspaceBit(Workspace::Debug);

  // Lo que se arrastra entre paneles: la ruta de una textura relativa a Content/, del panel Contenido a la vista del nivel.
  inline constexpr const char *TEXTURE_PAYLOAD = "ae.texture";

  struct PanelInfo {
    const char *id; // estable: identifica al panel en las distribuciones guardadas
    const char *title; // visible; puede cambiar o traducirse sin perder la distribución
    DockSlot slot; // zona de la distribución predeterminada
    unsigned workspaces; // espacios de trabajo que lo abren por defecto (máscara de WorkspaceBit)
    ImVec2 minimumSize; // tamaño mínimo cuando flota, antes de aplicar la escala del texto
    bool needsRoot = false; // solo se abre con una raíz abierta: Explorador, Contenido y Detalles
    bool fill = false; // el contenido ocupa el panel entero, sin márgenes ni desplazamiento: la vista de juego
  };

  // Lo que el marco presta a un panel mientras se dibuja.
  struct PanelContext {
    UiProbe &probe; // marca controles para las pruebas de integración
    float scale; // escala del texto vigente: los tamaños fijos en píxeles se multiplican por ella
  };

  // Ventana acoplable con una sola responsabilidad. Su lógica vive en un modelo sin interfaz; aquí solo se dibuja.
  class EditorPanel {
  public:
    virtual ~EditorPanel() = default;

    virtual const PanelInfo &Info() const = 0;
    virtual void Draw(PanelContext &context) = 0; // entre Begin y End de su ventana, con la fuente de contenido puesta
  };
} // namespace AeEditor
