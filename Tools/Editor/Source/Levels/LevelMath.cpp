#include "Editor/Levels/LevelMath.h"

#include <cmath>
#include <numbers>
#include <unordered_set>

namespace AeEditor::Levels {
  namespace {
    constexpr double DEGREES = std::numbers::pi / 180.0;
    constexpr double CLEAN_STEP = 1e6; // millonésimas: por debajo es ruido de la aritmética
    constexpr double CLEAN_LIMIT = 1e9; // más allá no cabe redondear sin perder enteros
  } // namespace

  SceneDocument::Vector Affine::Apply(const SceneDocument::Vector &point) const {
    return {a * point[0] + c * point[1] + tx, b * point[0] + d * point[1] + ty};
  }

  SceneDocument::Vector Affine::ApplyLinear(const SceneDocument::Vector &vector) const {
    return {a * vector[0] + c * vector[1], b * vector[0] + d * vector[1]};
  }

  Affine Affine::Inverse() const {
    const double det = a * d - b * c;
    if (det == 0 || !std::isfinite(det)) {
      return {};
    }
    Affine inverse;
    inverse.a = d / det;
    inverse.b = -b / det;
    inverse.c = -c / det;
    inverse.d = a / det;
    inverse.tx = -(inverse.a * tx + inverse.c * ty);
    inverse.ty = -(inverse.b * tx + inverse.d * ty);
    return inverse;
  }

  Affine Affine::operator*(const Affine &other) const {
    Affine result;
    result.a = a * other.a + c * other.b;
    result.b = b * other.a + d * other.b;
    result.c = a * other.c + c * other.d;
    result.d = b * other.c + d * other.d;
    result.tx = a * other.tx + c * other.ty + tx;
    result.ty = b * other.tx + d * other.ty + ty;
    return result;
  }

  Affine LocalAffine(const SceneDocument::Transform &transform) {
    // sf::Transform::rotate gira en el sentido de las agujas del reloj con el eje y hacia abajo: [cos -sin; sin cos].
    const double angle = transform.rotation * DEGREES;
    const double cosine = std::cos(angle);
    const double sine = std::sin(angle);
    Affine local;
    local.a = cosine * transform.scale[0];
    local.b = sine * transform.scale[0];
    local.c = -sine * transform.scale[1];
    local.d = cosine * transform.scale[1];
    local.tx = transform.position[0];
    local.ty = transform.position[1];
    return local;
  }

  Affine WorldAffine(const SceneDocument &document, int id) {
    Affine world;
    std::unordered_set<int> seen; // un documento válido no tiene ciclos; el tope evita un bucle si lo tuviera
    for (const SceneDocument::Object *at = document.Find(id); at && seen.insert(at->id).second;
         at = at->parent ? document.Find(*at->parent) : nullptr) {
      world = LocalAffine(at->transform) * world;
    }
    return world;
  }

  Pose WorldPose(const SceneDocument &document, int id) {
    Pose pose;
    const Affine world = WorldAffine(document, id);
    pose.position = {world.tx, world.ty};
    std::unordered_set<int> seen;
    for (const SceneDocument::Object *at = document.Find(id); at && seen.insert(at->id).second;
         at = at->parent ? document.Find(*at->parent) : nullptr) {
      pose.rotation += at->transform.rotation;
      pose.scale[0] *= at->transform.scale[0];
      pose.scale[1] *= at->transform.scale[1];
    }
    return pose;
  }

  Pose ParentPose(const SceneDocument &document, std::optional<int> parent) { return parent ? WorldPose(document, *parent) : Pose{}; }

  SceneDocument::Vector LocalPosition(const Affine &parentInverse, const SceneDocument::Vector &world) {
    const SceneDocument::Vector position = parentInverse.Apply(world);
    return {Clean(position[0]), Clean(position[1])};
  }

  SceneDocument::Transform LocalFor(const SceneDocument &document, std::optional<int> parent, const Pose &world) {
    const Pose base = ParentPose(document, parent);
    const Affine inverse = parent ? WorldAffine(document, *parent).Inverse() : Affine{};
    SceneDocument::Transform local;
    local.position = LocalPosition(inverse, world.position);
    local.rotation = Clean(WrapRotation(world.rotation - base.rotation));
    local.scale = {Clean(world.scale[0] / base.scale[0]), Clean(world.scale[1] / base.scale[1])};
    return local;
  }

  double Clean(double value) {
    if (!std::isfinite(value) || std::fabs(value) >= CLEAN_LIMIT) {
      return value;
    }
    const double rounded = std::round(value * CLEAN_STEP) / CLEAN_STEP;
    return rounded == 0 ? 0.0 : rounded; // también quita el signo de -0
  }

  double WrapRotation(double degrees) {
    if (!std::isfinite(degrees)) {
      return 0;
    }
    if (degrees > 360 || degrees < -360) {
      degrees = std::fmod(degrees, 360.0);
    }
    return degrees;
  }

  double Snap(double value, double step) { return step > 0 ? std::round(value / step) * step : value; }
} // namespace AeEditor::Levels
