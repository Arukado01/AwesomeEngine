#pragma once

#include "Scene/Menu/MenuTypes.h"

#include <optional>

namespace Menu {
  class Game : public Scene {
  private:
    std::vector<Button> buttons;
    Controls controls;
    RoundedRectangleShape menuCard; // tarjeta detrás de la grilla de botones
    sf::RectangleShape menuLogo;
    sf::Text menuTitle{GetDefaultFont()};
    sf::Text menuHint{GetDefaultFont()};
    sf::Text emptyMessage{GetDefaultFont()}; // aviso cuando el proyecto no tiene juegos visibles
    std::optional<sf::Music> music; // vacía si falta el archivo: el menú funciona en silencio

  public:
    Game(EngineContext &);

    void Start();
    void OnEvent(const sf::Event &);
    void Update();
    void Render() const;
    void OnPause(bool);
    void OnCleanup();

  private:
    void InitButtons();
    void InitEmptyMessage();
    void InitButton(Button &button, sf::FloatRect bounds, const GameEntry &game);
    void InitHeader();
    void InitControls();
    void InitMusic();

    void StartControls();
    void StartMusic();

    void HandleEvent(const sf::Event::MouseButtonPressed &);
    void HandleEvent(const sf::Event::JoystickButtonPressed &);
    void HandleEvent(const auto &) {}

    void UpdateButtons();
    void UpdateButton(Button &button);

    void EventSceneLoad();
    void EventControlsShow();

    bool IsButtonHovered(const Button &button) const;

    void RenderMenu() const;
    void RenderControls() const;
  };
} // namespace Menu
