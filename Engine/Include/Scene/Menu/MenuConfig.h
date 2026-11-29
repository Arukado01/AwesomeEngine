#pragma once

#include "Scene/Scene.h"

namespace Menu {
  const int BUTTONS_PER_ROW = 2;
  const float BUTTONS_PADDING_RATIO = 0.5f;

  const int BUTTON_TEXT_SIZE = 24;

  // Botones al estilo del overlay de pausa: azul oscuro con borde lavanda
  const sf::Color BUTTON_COLOR(28, 34, 66);
  const sf::Color BUTTON_HOVERED_COLOR(40, 48, 90);
  const sf::Color BUTTON_TEXT_COLOR(235, 240, 250);
  const sf::Color BUTTON_TEXT_HOVERED_COLOR(sf::Color::Cyan);
  const sf::Color BUTTON_BORDER_COLOR(150, 150, 225, 90);
  constexpr float BUTTON_OUTLINE_THICKNESS = -1.f;
  constexpr float BUTTON_CORNER_RADIUS = 6.f;

  // Tarjeta detrás de la grilla de botones, igual que la del overlay
  const sf::Color CARD_COLOR(18, 23, 37, 235);
  const sf::Color CARD_BORDER_COLOR(150, 150, 225);
  constexpr float CARD_OUTLINE_THICKNESS = -2.f;
  constexpr float CARD_PADDING = 24.f;
  constexpr float CARD_CORNER_RADIUS = 8.f;

  // Pantalla de controles: panel central con borde sobre un fondo oscurecido
  const sf::Color CONTROLS_BACKDROP_COLOR(0, 0, 0, 200);
  const sf::Color CONTROLS_PANEL_COLOR(18, 23, 37);
  const sf::Color CONTROLS_PANEL_BORDER_COLOR(150, 150, 225);
  const sf::Color CONTROLS_TITLE_COLOR(sf::Color::Cyan);
  const sf::Color CONTROLS_TEXT_COLOR(175, 175, 175);
  constexpr unsigned CONTROLS_TITLE_TEXT_SIZE = 34;
  constexpr unsigned CONTROLS_BODY_TEXT_SIZE = 24;
  constexpr unsigned CONTROLS_HINT_TEXT_SIZE = 16;
  const sf::Vector2f CONTROLS_PANEL_SIZE_RATIO(0.55f, 0.55f);
  constexpr float CONTROLS_PANEL_OUTLINE_THICKNESS = 2.f;

  // Encabezado y pie del menú principal
  const std::string MENU_LOGO_FILENAME = "Icon.png";
  constexpr float MENU_LOGO_SIZE = 48.f;
  constexpr float MENU_LOGO_GAP = -8.f; // Acerca las formas visibles de la A y la W.
  const std::string MENU_TITLE_TEXT = "WESOME ENGINE";
  const std::string MENU_HINT_TEXT = "Right Click / West: controles de cada juego";
  const sf::Color MENU_TITLE_COLOR = sf::Color::White;
  const sf::Color MENU_HINT_COLOR(120, 130, 145);
  constexpr unsigned MENU_TITLE_TEXT_SIZE = 44;
  constexpr unsigned MENU_HINT_TEXT_SIZE = 16;
  constexpr float MENU_HEADER_HEIGHT_RATIO = 0.14f;
  constexpr float MENU_FOOTER_HEIGHT_RATIO = 0.06f;

  // Proyecto sin juegos visibles: en lugar de la grilla se muestra este aviso
  const std::string MENU_EMPTY_TEXT = "Sin juegos disponibles";
  const sf::Color MENU_EMPTY_COLOR(150, 150, 225);
  constexpr unsigned MENU_EMPTY_TEXT_SIZE = 28;

  const float MUSIC_VOLUME = 5;
  const float MUSIC_PITCH = 1;

  const std::string MUSIC_FILENAME = "Music.mp3";
} // namespace Menu
