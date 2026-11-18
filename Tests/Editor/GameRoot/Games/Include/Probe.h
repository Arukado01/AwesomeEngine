#pragma once

#include "Types/ProbeTypes.h"

// Escena de Probe creada con la plantilla scene-basic@1; a partir de aquí el código es del autor.
namespace Probe {
  // Lo que la prueba editor.game_view lee desde fuera: el editor solo ve la imagen del juego; la prueba, también lo que le llega.
  struct ProbeCounters {
    int updates = 0; // Update que avanzaron la escena
    int keys = 0; // pulsaciones de teclado entregadas a la escena
    int clicks = 0; // clics entregados a la escena
    sf::Vector2i lastClick; // dónde fue el último, en coordenadas de la textura del juego
  };
  inline ProbeCounters counters; // del proceso: lo comparten la escena y la prueba que enlaza las escenas

  // Lo que la prueba pide a la escena desde fuera.
  struct ProbeControl {
    bool capture = false; // encerrar el ratón, como haría un juego de puntería (4E.4)
  };
  inline ProbeControl control;

  class Game : public Scene {
  private:
    sf::RectangleShape board; // muestra estática dibujada con ctx.renderer
    Marker marker; // estado de partida: se reinicia en cada Start
    sf::Text hint{GetDefaultFont()}; // recordatorio de controles

  public:
    Game(EngineContext &context);

    // --- Ciclo de vida de la escena (heredado de Scene) ---
    void Start() override;
    void Update() override;
    void Render() const override;
    void OnEvent(const sf::Event &event) override; // cuenta teclas y clics para la prueba

  private:
    void InitBoard(); // prepara el tablero y el tamaño del marcador
    void InitHint(); // prepara el texto de ayuda
    void BindInputs(); // enlaza las acciones a teclado y mando
    void UpdateMarker(); // mueve el marcador y alterna su color
  };
} // namespace Probe
