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

// Textura del cursor, Cursor.png o si no Icon.png.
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
  bool captureApplied_ = false; // captura aplicada a la ventana
  std::function<bool(bool)> confine_; // el anfitrión encierra el ratón si devuelve true

public:
  CursorManager(sf::RenderWindow &window, ResourceManager &resources,
                RenderManager &renderer);

  void SetSpeed(float speed);
  float GetSpeed() const;

  void SetVisible(bool visible);
  bool IsVisible() const;
  const sf::RectangleShape &Shape() const { return shape_; } // dibujo del cursor, con el clic en el origen

  void SetPosition(sf::Vector2f position);
  sf::Vector2f GetPosition() const;
  sf::Vector2f GetPosition(const sf::View &view) const;

  void SetCaptured(bool captured); // pide o suelta la captura
  bool IsCaptured() const; // captura pedida por la escena

private:
  friend class Engine;
  void Update(float deltaTime, sf::Vector2f direction); // la palanca del mando también mueve el cursor
  void Render(sf::RenderTarget &target) const; // dibuja el cursor en la vista de encaje
  void ApplyCapture(bool allowed); // aplica la captura si está permitida
  void ForgetCapture(); // la ventana recreada nace sin captura
  void SetConfine(std::function<bool(bool)> confine); // el anfitrión encierra el ratón antes que la ventana
};
