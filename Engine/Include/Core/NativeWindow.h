#pragma once
#include <SFML/Window/WindowBase.hpp>

// Lo que SFML no ofrece de la ventana nativa.
namespace NativeWindow {
  bool CanMaximize(); // este sistema sabe maximizar una ventana
  bool IsMaximized(const sf::WindowBase &window); // la ventana ocupa todo el escritorio
  void SetMaximized(sf::WindowBase &window, bool maximized); // la maximiza o la devuelve a su tamaño anterior
} // namespace NativeWindow
