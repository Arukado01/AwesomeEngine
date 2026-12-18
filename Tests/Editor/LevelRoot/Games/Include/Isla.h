#pragma once

#include "Types/IslaTypes.h"

#include <optional>

// Escena de Isla creada con la plantilla scene-doc@1, ahora es del autor.
namespace Isla {
  class Game : public DocumentScene {
  private:
    sf::Text hint{GetDefaultFont()}; // recordatorio de controles
    int spawned = 0; // prefabs creados al empezar el nivel, uno por marcador «aparicion»
    int entries = 0; // entradas en disparadores desde que empezó el nivel
    std::optional<sf::Vector2f> exit; // dónde está el objeto «Salida», si el nivel lo tiene

  public:
    Game(EngineContext &context);

    // --- Ciclo de vida heredado de DocumentScene ---
    void Start() override;
    void Render() const override;

    // Lo que el juego encontró en el nivel.
    int Spawned() const { return spawned; }
    int Entries() const { return entries; }
    const std::optional<sf::Vector2f> &Exit() const { return exit; }

  protected:
    void OnLevelStart() override; // marcadores por tipo y nombre, y sus prefabs
    void OnLevelUpdate() override; // reglas del juego, tras los disparadores de cada actualización

  private:
    void BindInputs(); // enlaza las acciones a teclado y mando
  };
} // namespace Isla
