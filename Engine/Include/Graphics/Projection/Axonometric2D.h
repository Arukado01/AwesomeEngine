#pragma once
#include <SFML/System/Vector2.hpp>

#include <optional>

// Proyección afín de un mundo con altura: pantalla = origen + x·ejeX + y·ejeY + altura·ejeZ.
class Axonometric2D {
public:
  // Base de la proyección, en píxeles de pantalla.
  struct Basis {
    sf::Vector2f origin; // dónde cae el punto (0, 0) del mundo a altura 0
    sf::Vector2f axisX; // desplazamiento en pantalla por una unidad de x del mundo
    sf::Vector2f axisY; // desplazamiento en pantalla por una unidad de y del mundo
    sf::Vector2f axisZ; // desplazamiento en pantalla por una unidad de altura
  };

  // Por qué se rechaza una base.
  enum class BasisError {
    NotFinite, // algún componente es NaN o infinito
    Degenerate // ejeX y ejeY son paralelos o nulos: la pantalla no se puede deshacer
  };

  // Crea la proyección si la base se puede invertir; si no, devuelve vacío y deja la causa en error.
  static std::optional<Axonometric2D> Create(const Basis &basis, BasisError *error = nullptr);

  sf::Vector2f Project(sf::Vector2f world, float height = 0.f) const; // mundo -> pantalla
  sf::Vector2f Unproject(sf::Vector2f screen, float height = 0.f) const; // pantalla -> mundo, sobre el plano de esa altura
  const Basis &GetBasis() const { return basis_; }

private:
  explicit Axonometric2D(const Basis &basis, float determinant);

  Basis basis_;
  float determinant_; // de la matriz [ejeX ejeY]; distinto de cero en una base válida
};
