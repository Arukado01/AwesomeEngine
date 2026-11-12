#pragma once

#include <SFML/Graphics/Image.hpp>
#include <SFML/System/Vector2.hpp>

#include <cstdint>
#include <optional>
#include <vector>

namespace AeEditor {
  inline constexpr float ENGINE_CURSOR_SIZE = 21.f; // lado mayor del cursor del motor: el cursorSize de su Content/Config.json
  inline constexpr float ENGINE_CURSOR_ROTATION = -29.5f; // grados, como CursorManager: deja vertical el borde izquierdo de la A

  // Lienzo que ocupa el cursor y píxel que señala, para un icono y un tamaño dados. Geometría pura.
  struct CursorGeometry {
    sf::Vector2u size; // lienzo en píxeles, con un margen transparente alrededor
    sf::Vector2u hotspot; // la punta de la A: su esquina superior izquierda es el punto exacto
    sf::Vector2f drawn; // tamaño del logo ya reducido, antes de girarlo
  };

  // Imagen del cursor del motor lista para entregarla al sistema (R29).
  struct CursorImage {
    sf::Vector2u size;
    sf::Vector2u hotspot;
    std::vector<std::uint8_t> pixels; // RGBA sin premultiplicar, de arriba abajo
  };

  // Vacío si el icono no tiene píxeles o pixelSize no es un tamaño de cursor razonable.
  std::optional<CursorGeometry> MeasureCursor(sf::Vector2u iconSize, float pixelSize);

  // Dibuja el logo reducido a pixelSize en su lado mayor y girado alrededor de la punta, como lo pinta CursorManager.
  // Trabaja en CPU: no necesita ventana ni contexto de OpenGL, y el resultado no depende de la tarjeta gráfica.
  std::optional<CursorImage> BuildCursorImage(const sf::Image &icon, float pixelSize);
} // namespace AeEditor
