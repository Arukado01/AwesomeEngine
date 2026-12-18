#pragma once

#include "Types/IslaTypes.h"

#include <optional>

// Escena de Isla creada con la plantilla scene-doc@1; a partir de aquí el código es del autor.
// El nivel sale de Content/Scenes/Isla/: aquí van los comportamientos que registra el juego y sus reglas.
namespace Isla {
  class Game : public DocumentScene {
  private:
    sf::Text hint{GetDefaultFont()}; // recordatorio de controles
    int spawned = 0; // prefabs creados al empezar el nivel, uno por marcador «aparicion»
    int entries = 0; // entradas en disparadores desde que empezó el nivel
    std::optional<sf::Vector2f> exit; // dónde está el objeto «Salida», si el nivel lo tiene

  public:
    Game(EngineContext &context);

    // --- Ciclo de vida de la escena (heredado de DocumentScene) ---
    void Start() override;
    void Render() const override;

    // Lo que encontró el juego en el nivel, para la raíz de prueba del editor de niveles.
    int Spawned() const { return spawned; }
    int Entries() const { return entries; }
    const std::optional<sf::Vector2f> &Exit() const { return exit; }

  protected:
    void OnLevelStart() override; // marcadores por tipo y por nombre, y los prefabs que piden
    void OnLevelUpdate() override; // reglas del juego, tras los disparadores de cada actualización

  private:
    void BindInputs(); // enlaza las acciones a teclado y mando
  };
} // namespace Isla
