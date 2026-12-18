#pragma once

#include "Scene/Document/SceneDocument.h"

#include <optional>

// Geometría del editor de niveles en doble precisión: la misma composición que DocumentWorld (traslación, giro y escala).
// Las órdenes calculan aquí lo que escriben en el documento, para que una posición ajustada a la rejilla quede exacta.
namespace AeEditor::Levels {
  // Transformación afín: x' = a·x + c·y + tx, y' = b·x + d·y + ty.
  struct Affine {
    double a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;

    SceneDocument::Vector Apply(const SceneDocument::Vector &point) const;
    SceneDocument::Vector ApplyLinear(const SceneDocument::Vector &vector) const; // sin la traslación: para direcciones
    Affine Inverse() const; // la identidad si no se puede invertir (no pasa: la escala nunca es 0)
    Affine operator*(const Affine &other) const; // primero other y después this, como sf::Transform
  };

  Affine LocalAffine(const SceneDocument::Transform &transform); // traslación · giro · escala, como lo compone SFML
  Affine WorldAffine(const SceneDocument &document, int id); // compuesta con la de sus padres; la identidad si no existe

  // Lo que el editor trata como la pose del objeto en el mundo: el origen exacto, el giro sumado y la escala por ejes.
  struct Pose {
    SceneDocument::Vector position{0, 0};
    double rotation = 0;
    SceneDocument::Vector scale{1, 1};
  };
  Pose WorldPose(const SceneDocument &document, int id); // con la escala acumulada por ejes, como la caja de DocumentWorld
  Pose ParentPose(const SceneDocument &document, std::optional<int> parent); // la del padre, o la del mundo si no tiene

  // La transformación local que deja al objeto en esa pose bajo ese padre.
  SceneDocument::Transform LocalFor(const SceneDocument &document, std::optional<int> parent, const Pose &world);
  // La posición local de un punto del mundo bajo ese padre; la inversa de su transformación ya calculada.
  SceneDocument::Vector LocalPosition(const Affine &parentInverse, const SceneDocument::Vector &world);

  double Clean(double value); // redondeado a millonésimas y sin -0: lo que calcula el editor no deja ruido en el documento
  double WrapRotation(double degrees); // dentro de [-360, 360], el intervalo del formato
  double Snap(double value, double step); // al múltiplo de step más cercano; step 0 lo deja igual
} // namespace AeEditor::Levels
