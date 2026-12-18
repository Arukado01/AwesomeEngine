#pragma once

#include "Scene/Document/SceneDocument.h"

#include <optional>

// Geometría de niveles en doble precisión, como DocumentWorld.
namespace AeEditor::Levels {
  // Afín con x' = a·x + c·y + tx e y' = b·x + d·y + ty.
  struct Affine {
    double a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;

    SceneDocument::Vector Apply(const SceneDocument::Vector &point) const;
    SceneDocument::Vector ApplyLinear(const SceneDocument::Vector &vector) const; // sin traslación, para direcciones
    Affine Inverse() const; // identidad si no se puede invertir
    Affine operator*(const Affine &other) const; // primero other y después this, como sf::Transform
  };

  Affine LocalAffine(const SceneDocument::Transform &transform); // traslación · giro · escala, como lo compone SFML
  Affine WorldAffine(const SceneDocument &document, int id); // compuesta con sus padres, identidad si no existe

  // Pose en el mundo con origen, giro y escala por ejes.
  struct Pose {
    SceneDocument::Vector position{0, 0};
    double rotation = 0;
    SceneDocument::Vector scale{1, 1};
  };
  Pose WorldPose(const SceneDocument &document, int id); // con escala acumulada por ejes, como DocumentWorld
  Pose ParentPose(const SceneDocument &document, std::optional<int> parent); // la del padre, o la del mundo si no tiene

  // Transformación local que da esa pose bajo ese padre.
  SceneDocument::Transform LocalFor(const SceneDocument &document, std::optional<int> parent, const Pose &world);
  // Posición local de un punto del mundo bajo ese padre.
  SceneDocument::Vector LocalPosition(const Affine &parentInverse, const SceneDocument::Vector &world);

  double Clean(double value); // redondea a millonésimas y sin -0 para no dejar ruido
  double WrapRotation(double degrees); // dentro de [-360, 360], el intervalo del formato
  double Snap(double value, double step); // al múltiplo de step más cercano, 0 lo deja igual
} // namespace AeEditor::Levels
