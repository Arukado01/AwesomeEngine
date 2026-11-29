#include "Graphics/Projection/Axonometric2D.h"

#include <cmath>

namespace {
  bool IsFinite(sf::Vector2f value) { return std::isfinite(value.x) && std::isfinite(value.y); }

  // Bajo este seno del ángulo entre ejeX y ejeY la inversa amplificaría el error de un píxel sin control.
  constexpr float MIN_AXIS_SINE = 1e-4f;
} // namespace

std::optional<Axonometric2D> Axonometric2D::Create(const Basis &basis, BasisError *error) {
  if (!IsFinite(basis.origin) || !IsFinite(basis.axisX) || !IsFinite(basis.axisY) || !IsFinite(basis.axisZ)) {
    if (error) {
      *error = BasisError::NotFinite;
    }
    return std::nullopt;
  }

  // El determinante relativo a las longitudes es el seno del ángulo entre los ejes: cero si son paralelos.
  const float determinant = basis.axisX.x * basis.axisY.y - basis.axisX.y * basis.axisY.x;
  const float lengths = basis.axisX.length() * basis.axisY.length();
  if (lengths <= 0.f || std::abs(determinant) <= MIN_AXIS_SINE * lengths) {
    if (error) {
      *error = BasisError::Degenerate;
    }
    return std::nullopt;
  }

  return Axonometric2D(basis, determinant);
}

Axonometric2D::Axonometric2D(const Basis &basis, float determinant) : basis_(basis), determinant_(determinant) {}

sf::Vector2f Axonometric2D::Project(sf::Vector2f world, float height) const {
  return basis_.origin + basis_.axisX * world.x + basis_.axisY * world.y + basis_.axisZ * height;
}

sf::Vector2f Axonometric2D::Unproject(sf::Vector2f screen, float height) const {
  // Se quita el origen y la altura conocida; queda un sistema 2x2 que se resuelve con la regla de Cramer.
  const sf::Vector2f flat = screen - basis_.origin - basis_.axisZ * height;
  return {(flat.x * basis_.axisY.y - flat.y * basis_.axisY.x) / determinant_,
          (basis_.axisX.x * flat.y - basis_.axisX.y * flat.x) / determinant_};
}
