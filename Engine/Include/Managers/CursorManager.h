#pragma once
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/View.hpp>

#include <filesystem>
#include <functional>
#include <string>
#include <system_error>

class ResourceManager;
class RenderManager;

// La textura del cursor del motor: la suya, Cursor.png, si la carpeta de texturas la tiene y, si no, el icono, Icon.png. En la
// carpeta de ejecución de un proyecto Cursor.png es el logo del motor: el icono de ventana que traiga el proyecto no cambia el cursor.
inline std::string CursorTextureName(const std::filesystem::path &textures = "Content/Textures") {
  std::error_code ignored;
  return std::filesystem::is_regular_file(textures / "Cursor.png", ignored) ? "Cursor.png" : "Icon.png";
}

class CursorManager {
private:
  sf::RenderWindow &window_;
  RenderManager &renderer_; // Dueño de la vista letterbox compartida con el render
  sf::RectangleShape shape_;
  float speed_;
  bool visible_;
  bool captureRequested_ = false; // la escena pide encerrar el ratón dentro de la ventana
  bool captureApplied_ = false; // estado real de la ventana: el motor lo suelta en pausa o sin foco
  std::function<bool(bool)> confine_; // el anfitrión encierra el ratón él mismo si devuelve true (EngineHost::ConfineMouse)

public:
  CursorManager(sf::RenderWindow &window, ResourceManager &resources,
                RenderManager &renderer);

  void SetSpeed(float speed);
  float GetSpeed() const;

  void SetVisible(bool visible);
  bool IsVisible() const;
  const sf::RectangleShape &Shape() const { return shape_; } // su dibujo, con el punto de clic en el origen: la escena que oculta el del motor pinta con él su propio puntero

  void SetPosition(sf::Vector2f position);
  sf::Vector2f GetPosition() const;
  sf::Vector2f GetPosition(const sf::View &view) const;

  void SetCaptured(bool captured); // pide o suelta la captura; el motor decide cuándo aplicarla
  bool IsCaptured() const; // lo que pidió la escena, aunque ahora esté suelta por la pausa

private:
  friend class Engine;
  void Update(float deltaTime, sf::Vector2f direction); // direction: la palanca del mando, que también mueve el cursor
  void Render(sf::RenderTarget &target) const; // la ventana o la textura de la superficie, con la vista de encaje ya puesta
  void ApplyCapture(bool allowed); // aplica la petición si está permitido; solo llama a SFML cuando cambia
  void ForgetCapture(); // la ventana recreada nace sin captura
  void SetConfine(std::function<bool(bool)> confine); // quién encierra el ratón antes que la ventana: el anfitrión
};
