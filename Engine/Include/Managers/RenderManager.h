#pragma once
#include <SFML/Graphics.hpp>

#include <vector>
#include <memory>

#include "Graphics/Effect.h"

// Ajustes de render de una escena; el motor vuelve a estos valores por defecto en cada cambio de escena.
struct RenderPolicy {
  bool effects = true; // posproceso activo (bloom y monitor)
  bool smooth = true; // filtro lineal del frame compuesto; false deja los píxeles nítidos
  bool integerScale = false; // escala entera del diseño cuando cabe; si no, el encaje fraccionario de siempre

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

public:
  RenderManager();
  void Draw(const sf::Drawable &drawable);

  void SetView(const sf::View &view);
  void ResetView();

  /** Vista que encaja el área de diseño en la ventana conservando el aspecto
      (escala uniforme, centrada, con bandas negras en el sobrante). */
  sf::View GetFitView(sf::Vector2u windowSize) const;

  void SetPolicy(const RenderPolicy &policy); // la escena elige efectos, filtro y escala; no toca texturas de recursos
  const RenderPolicy &GetPolicy() const { return policy_; }
  void ResetPolicy(); // vuelve a los valores por defecto

private:
  friend class Engine;

  /** Ajusta el render al tamaño de la ventana: el fondo cubre toda la ventana
      y el contenido de diseño se encaja dentro sin deformar. */
  void Resize(sf::Vector2u size);

  void BeginDrawing();
  const sf::Texture &FinishDrawing();
};
