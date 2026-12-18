#pragma once

#include "Types/IslaTypes.h"

// Escena de Isla creada con la plantilla scene-doc@1; a partir de aquí el código es del autor.
// El nivel sale de Content/Scenes/Isla/: aquí van los comportamientos que registra el juego y sus reglas.
namespace Isla {
  class Game : public DocumentScene {
  private:
    sf::Text hint{GetDefaultFont()}; // recordatorio de controles

  public:
    Game(EngineContext &context);

    // --- Ciclo de vida de la escena (heredado de DocumentScene) ---
    void Start() override;
    void Render() const override;

  protected:
    void OnLevelUpdate() override; // reglas del juego, tras los disparadores de cada actualización

  private:
    void BindInputs(); // enlaza las acciones a teclado y mando
  };
} // namespace Isla
