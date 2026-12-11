#pragma once
#include <SFML/Graphics.hpp>

#include <vector>
#include <memory>
#include <optional>

#include "Graphics/Effect.h"
#include "Graphics/PresentationSurface.h"

// Ajustes de render de una escena.
struct RenderPolicy {
  bool effects = true; // posproceso activo (bloom y monitor)
  bool smooth = true; // filtro lineal, false para píxeles nítidos
  bool integerScale = false; // escala entera cuando cabe
  bool extend = false; // el diseño ocupa toda la superficie
  bool extendInterface = false; // la interfaz también se extiende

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
  std::optional<PresentationSurface> surface_; // superficie donde se presenta el frame

public:
  RenderManager();
  void Draw(const sf::Drawable &drawable);

  void SetView(const sf::View &view);
  void ResetView();

  /** Vista que encaja el área de diseño en la ventana conservando el aspecto
      (escala uniforme, centrada, con bandas negras en el sobrante). */
  sf::View GetFitView(sf::Vector2u windowSize) const;
  sf::View GetPresentationView(sf::Vector2u windowSize) const; // vista de encaje para ratón, GUI y cursor
  // Vista de la interfaz, con bandas o extendida.
  sf::View GetInterfaceFitView(sf::Vector2u windowSize) const;
  sf::View GetInterfacePresentationView(sf::Vector2u windowSize) const;

  sf::Vector2u GetSurfaceSize() const; // tamaño de la superficie en píxeles
  sf::Vector2f GetDesignSize() const; // tamaño de diseño visible
  float GetDesignScale() const; // píxeles que ocupa una unidad de diseño

  void SetPolicy(const RenderPolicy &policy); // fija la política de render de la escena
  const RenderPolicy &GetPolicy() const { return policy_; }
  void ResetPolicy(); // vuelve a los valores por defecto

private:
  friend class Engine;

  /** Ajusta el render al tamaño de la ventana: el fondo cubre toda la ventana
      y el contenido de diseño se encaja dentro sin deformar. */
  void Resize(sf::Vector2u size);
  void SetSurface(const std::optional<PresentationSurface> &surface); // superficie que fija el motor cada frame
  const std::optional<PresentationSurface> &Surface() const { return surface_; }

  void BeginDrawing();
  const sf::Texture &FinishDrawing();
};
