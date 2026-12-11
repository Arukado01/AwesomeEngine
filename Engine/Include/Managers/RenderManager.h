#pragma once
#include <SFML/Graphics.hpp>

#include <vector>
#include <memory>
#include <optional>

#include "Graphics/Effect.h"
#include "Graphics/PresentationSurface.h"

// Ajustes de render de una escena; el motor vuelve a estos valores por defecto en cada cambio de escena.
struct RenderPolicy {
  bool effects = true; // posproceso activo (bloom y monitor)
  bool smooth = true; // filtro lineal del frame compuesto; false deja los píxeles nítidos
  bool integerScale = false; // escala entera del diseño cuando cabe; si no, el encaje fraccionario de siempre
  bool extend = false; // el diseño ocupa toda la superficie: el lado que sobra enseña más escena en lugar de fondo (ver GetDesignSize)
  bool extendInterface = false; // con extend, la interfaz (TGUI y los diálogos del motor) ocupa ese mismo diseño extendido; los diálogos se centran en él

  bool operator==(const RenderPolicy &) const = default;
};

class RenderManager {
private:
  sf::RenderTexture target_;
  sf::Texture backgroundTexture_;
  sf::RectangleShape background_;

  std::vector<std::unique_ptr<Effect>> effects_;
  sf::RenderTexture effectsTarget_;
  RenderPolicy policy_; // ajustes que pidió la escena actual
  std::optional<PresentationSurface> surface_; // dónde se presenta el frame en la ventana; vacía: la ventana entera

public:
  RenderManager();
  void Draw(const sf::Drawable &drawable);

  void SetView(const sf::View &view);
  void ResetView();

  /** Vista que encaja el área de diseño en la ventana conservando el aspecto
      (escala uniforme, centrada, con bandas negras en el sobrante). */
  sf::View GetFitView(sf::Vector2u windowSize) const;
  sf::View GetPresentationView(sf::Vector2u windowSize) const; // el encaje dentro de la superficie, con el viewport relativo a la ventana: ratón, GUI y cursor
  // La de la interfaz (TGUI, la pausa y las preguntas del motor): con bandas o, si la política pide extend y extendInterface, la misma extendida que la escena.
  sf::View GetInterfaceFitView(sf::Vector2u windowSize) const;
  sf::View GetInterfacePresentationView(sf::Vector2u windowSize) const;

  sf::Vector2u GetSurfaceSize() const; // píxeles del frame: la superficie donde se presenta el juego
  sf::Vector2f GetDesignSize() const; // lo que la escena ve ahora, en unidades de diseño: el tamaño de diseño o, con extend, más por un lado
  float GetDesignScale() const; // píxeles que ocupa una unidad de diseño

  void SetPolicy(const RenderPolicy &policy); // la escena elige efectos, filtro y escala; no toca texturas de recursos
  const RenderPolicy &GetPolicy() const { return policy_; }
  void ResetPolicy(); // vuelve a los valores por defecto

private:
  friend class Engine;

  /** Ajusta el render al tamaño de la ventana: el fondo cubre toda la ventana
      y el contenido de diseño se encaja dentro sin deformar. */
  void Resize(sf::Vector2u size);
  void SetSurface(const std::optional<PresentationSurface> &surface); // la fija el motor cada frame con lo que diga el anfitrión
  const std::optional<PresentationSurface> &Surface() const { return surface_; }

  void BeginDrawing();
  const sf::Texture &FinishDrawing();
};
