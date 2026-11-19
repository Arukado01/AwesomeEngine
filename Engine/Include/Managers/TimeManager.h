#pragma once
#include <SFML/System/Clock.hpp>
#include <SFML/System/Time.hpp>
#include "Utils/Cooldown.h"

class TimeManager {
private:
  sf::Clock clock_;
  sf::Clock gameClock_;
  sf::Time deltaTime_;
  sf::Time previousTime_;
  sf::Time stepped_; // tiempo de juego que avanzaron los pasos sueltos mientras el reloj estaba parado

public:
  float GetDeltaTime() const;
  /* Conserva la consulta anterior de tiempo real en segundos. */
  float GetElapsedTime() const;
  /* Devuelve el tiempo que avanza solamente mientras la partida no está pausada. */
  sf::Time GetGameTime() const;
  /* Devuelve el tiempo transcurrido desde la creación del gestor, incluso durante la pausa. */
  sf::Time GetRealTime() const;
  void SetPaused(bool paused);
  bool IsPaused() const; // el reloj de juego está parado: pausa, foco o reproducción del anfitrión (para las herramientas)
  /* El temporizador debe dejar de usarse antes de destruir este gestor. */
  Cooldown CreateCooldown(float duration, TimeDomain domain = TimeDomain::Game) const;

private:
  // Solo la clase Engine puede acceder a la funcion privada Update
  friend class Engine;
  void Update();
  void Step(sf::Time delta); // un paso con delta fijo: el delta del frame y el tiempo de juego avanzan exactamente eso
};
