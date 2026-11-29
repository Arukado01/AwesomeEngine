#pragma once
#include <SFML/System/Vector2.hpp>

#include <optional>

// Proyección afín de un mundo con altura.
class Axonometric2D {
public:
  // Base de la proyección, en píxeles de pantalla.
  struct Basis {
    sf::Vector2f origin; // punto (0, 0) del mundo a altura 0
    sf::Vector2f axisX; // desplazamiento en pantalla por una unidad de x del mundo
    sf::Vector2f axisY; // desplazamiento en pantalla por una unidad de y del mundo
    sf::Vector2f axisZ; // desplazamiento en pantalla por una unidad de altura
  };

  // Por qué se rechaza una base.
  enum class BasisError {
    NotFinite, // algún componente es NaN o infinito
    Degenerate // ejes paralelos o nulos
  };

  // Crea la proyección si la base se puede invertir.
  static std::optional<Axonometric2D> Create(const Basis &basis, BasisError *error = nullptr);

  sf::Vector2f Project(sf::Vector2f world, float height = 0.f) const; // mundo -> pantalla
  sf::Vector2f Unproject(sf::Vector2f screen, float height = 0.f) const; // pantalla -> mundo, sobre el plano de esa altura
  const Basis &GetBasis() const { return basis_; }

private:
  explicit Axonometric2D(const Basis &basis, float determinant);

  Basis basis_;
  float determinant_; // determinante de la base
};
