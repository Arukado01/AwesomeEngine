#pragma once

#include <SFML/Graphics/Image.hpp>
#include <SFML/System/Vector2.hpp>

#include <cstdint>
#include <optional>
#include <vector>

namespace AeEditor {
  inline constexpr float ENGINE_CURSOR_SIZE = 21.f; // lado mayor, el cursorSize de Content/Config.json
  inline constexpr float ENGINE_CURSOR_ROTATION = -29.5f; // grados que ponen vertical el borde izquierdo de la A

  // Lienzo del cursor y píxel que señala.
  struct CursorGeometry {
    sf::Vector2u size; // lienzo en píxeles, con un margen transparente alrededor
    sf::Vector2u hotspot; // punta de la A, su esquina superior izquierda
    sf::Vector2f drawn; // tamaño del logo ya reducido, antes de girarlo
  };

  // Imagen del cursor del motor lista para entregarla al sistema.
  struct CursorImage {
    sf::Vector2u size;
    sf::Vector2u hotspot;
    std::vector<std::uint8_t> pixels; // RGBA sin premultiplicar, de arriba abajo
  };

  // Vacío si no hay píxeles o el tamaño no sirve.
  std::optional<CursorGeometry> MeasureCursor(sf::Vector2u iconSize, float pixelSize);

  // Dibuja el logo girado como CursorManager, solo en CPU.
  std::optional<CursorImage> BuildCursorImage(const sf::Image &icon, float pixelSize);
} // namespace AeEditor
