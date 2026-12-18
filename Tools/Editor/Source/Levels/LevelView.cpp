#include "Editor/Levels/LevelView.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace AeEditor::Levels {
  namespace {
    constexpr double DEGREES = std::numbers::pi / 180.0;

    float Cross(sf::Vector2f a, sf::Vector2f b) { return a.x * b.y - a.y * b.x; }
    float Dot(sf::Vector2f a, sf::Vector2f b) { return a.x * b.x + a.y * b.y; }
    float Length(sf::Vector2f v) { return std::sqrt(v.x * v.x + v.y * v.y); }

    float DistanceToSegment(sf::Vector2f p, sf::Vector2f a, sf::Vector2f b) {
      const sf::Vector2f edge = b - a;
      const float squared = Dot(edge, edge);
      const float t = squared > 0 ? std::clamp(Dot(p - a, edge) / squared, 0.f, 1.f) : 0.f;
      return Length(p - (a + edge * t));
    }

    // Dentro del cuadrilátero convexo o a menos de tolerance píxeles de su borde, sea cual sea su sentido.
    bool InsideQuad(const std::array<sf::Vector2f, 4> &quad, sf::Vector2f point, float tolerance) {
      float area = 0;
      for (std::size_t i = 0; i < quad.size(); ++i) {
        area += Cross(quad[i], quad[(i + 1) % quad.size()]);
      }
      if (std::fabs(area) < 1e-6f) {
        // Una imagen de grosor cero: cuenta su contorno.
        for (std::size_t i = 0; i < quad.size(); ++i) {
          if (DistanceToSegment(point, quad[i], quad[(i + 1) % quad.size()]) <= tolerance) {
            return true;
          }
        }
        return false;
      }
      const float sign = area > 0 ? 1.f : -1.f;
      for (std::size_t i = 0; i < quad.size(); ++i) {
        const sf::Vector2f a = quad[i];
        const sf::Vector2f edge = quad[(i + 1) % quad.size()] - a;
        const float length = Length(edge);
        if (length > 1e-6f && sign * Cross(edge, point - a) / length < -tolerance) {
          return false;
        }
      }
      return true;
    }

    // Una caja en coordenadas del objeto, en el mundo: sigue su posición y su escala, sin giro, como la del collider.
    std::array<sf::Vector2f, 4> BoxCorners(const DocumentWorld::Instance &instance, const SceneDocument::Rect &box) {
      const sf::Vector2f origin = instance.Position();
      float left = origin.x + static_cast<float>(box[0]) * instance.worldScale.x;
      float top = origin.y + static_cast<float>(box[1]) * instance.worldScale.y;
      float width = static_cast<float>(box[2]) * instance.worldScale.x;
      float height = static_cast<float>(box[3]) * instance.worldScale.y;
      if (width < 0) {
        left += width;
        width = -width;
      }
      if (height < 0) {
        top += height;
        height = -height;
      }
      return {sf::Vector2f(left, top), sf::Vector2f(left + width, top), sf::Vector2f(left + width, top + height), sf::Vector2f(left, top + height)};
    }

    bool Locked(const DocumentWorld &still, const DocumentWorld::Instance &instance) {
      const SceneDocument::Layer *layer = still.Document().FindLayer(instance.object.layer);
      return layer && layer->locked;
    }

    sf::Vector2f ToFloat(const SceneDocument::Vector &vector) { return {static_cast<float>(vector[0]), static_cast<float>(vector[1])}; }
  } // namespace

  sf::Vector2f ViewCamera::ToScreen(sf::Vector2f world, sf::Vector2f size) const { return (world - center) * zoom + size / 2.f; }

  sf::Vector2f ViewCamera::ToWorld(sf::Vector2f pixel, sf::Vector2f size) const { return center + (pixel - size / 2.f) / zoom; }

  sf::View ViewCamera::View(sf::Vector2f size) const { return sf::View(center, size / zoom); }

  void ViewCamera::ZoomAt(sf::Vector2f pixel, sf::Vector2f size, float factor) {
    const sf::Vector2f anchor = ToWorld(pixel, size);
    zoom = std::clamp(zoom * factor, MIN_ZOOM, MAX_ZOOM);
    center = anchor - (pixel - size / 2.f) / zoom;
  }

  void ViewCamera::Pan(sf::Vector2f pixelDelta, sf::Vector2f) { center -= pixelDelta / zoom; }

  void ViewCamera::Frame(sf::FloatRect world, sf::Vector2f size) {
    if (world.size.x <= 0 || world.size.y <= 0 || size.x <= 0 || size.y <= 0) {
      return;
    }
    zoom = std::clamp(std::min(size.x / world.size.x, size.y / world.size.y), MIN_ZOOM, MAX_ZOOM);
    center = world.getCenter();
  }

  ViewCamera FrameLevel(const SceneDocument &document, sf::Vector2f size, sf::Vector2f designSize) {
    ViewCamera camera;
    sf::FloatRect area({0.f, 0.f}, designSize);
    for (const SceneDocument::Object &object : document.objects) {
      const auto *data = object.Find<SceneDocument::Camera>();
      if (data && data->primary) {
        const sf::Vector2f extent = ToFloat(data->size);
        area = sf::FloatRect(ToFloat(WorldPose(document, object.id).position) - extent / 2.f, extent);
        break;
      }
    }
    camera.center = area.getCenter();
    camera.Frame(area, size);
    return camera;
  }

  std::unique_ptr<DocumentWorld> StillWorld(const SceneDocument &document) {
    // Sin comportamientos no hace falta su registro, y nada del juego se ejecuta en la vista de edición.
    SceneDocument still = document;
    for (SceneDocument::Object &object : still.objects) {
      std::erase_if(object.components, [](const SceneDocument::Component &component) { return std::holds_alternative<SceneDocument::Behavior>(component); });
    }
    auto world = std::make_unique<DocumentWorld>(nullptr, 0);
    SceneDocument::Problems problems;
    (void)world->Load(still, {}, problems);
    return world;
  }

  Shape ShapeOf(const DocumentWorld::Instance &instance, const TextureSize &sizes) {
    Shape shape;
    const auto *sprite = instance.object.Find<SceneDocument::Sprite>();
    if (sprite && sprite->visible) {
      std::optional<sf::Vector2f> extent;
      if (const auto *animation = instance.object.Find<SceneDocument::Animation>()) {
        extent = sf::Vector2f(static_cast<float>(animation->frameSize[0]), static_cast<float>(animation->frameSize[1]));
      } else if (sprite->rect) {
        extent = sf::Vector2f(static_cast<float>((*sprite->rect)[2]), static_cast<float>((*sprite->rect)[3]));
      } else if (sizes) {
        extent = sizes(sprite->texture);
      }
      if (extent && extent->x > 0 && extent->y > 0) {
        const sf::Vector2f origin = ToFloat(sprite->origin);
        const std::array<sf::Vector2f, 4> local = {-origin, sf::Vector2f(extent->x, 0.f) - origin, *extent - origin, sf::Vector2f(0.f, extent->y) - origin};
        for (std::size_t i = 0; i < local.size(); ++i) {
          shape.corners[i] = instance.world.transformPoint(local[i]);
        }
        shape.area = true;
        return shape;
      }
    }
    if (const auto *collider = instance.object.Find<SceneDocument::Collider>()) {
      shape.corners = BoxCorners(instance, collider->box);
      shape.area = true;
      return shape;
    }
    if (const auto *marker = instance.object.Find<SceneDocument::Marker>(); marker && marker->box) {
      shape.corners = BoxCorners(instance, *marker->box);
      shape.area = true;
      return shape;
    }
    shape.corners.fill(instance.Position());
    return shape;
  }

  int Pick(const DocumentWorld &still, const TextureSize &sizes, const ViewCamera &camera, sf::Vector2f size, sf::Vector2f pixel, PickOptions options) {
    const std::vector<const DocumentWorld::Instance *> order = still.DrawOrder();
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
      const DocumentWorld::Instance &instance = **it;
      if (Locked(still, instance)) {
        continue;
      }
      const Shape shape = ShapeOf(instance, sizes);
      if (shape.area) {
        std::array<sf::Vector2f, 4> screen;
        for (std::size_t i = 0; i < screen.size(); ++i) {
          screen[i] = camera.ToScreen(shape.corners[i], size);
        }
        if (InsideQuad(screen, pixel, options.tolerance)) {
          return instance.Id();
        }
      } else {
        const sf::Vector2f at = camera.ToScreen(shape.corners[0], size);
        if (std::fabs(pixel.x - at.x) <= options.handle + options.tolerance && std::fabs(pixel.y - at.y) <= options.handle + options.tolerance) {
          return instance.Id();
        }
      }
    }
    return 0;
  }

  std::vector<int> PickBox(const DocumentWorld &still, const TextureSize &sizes, const ViewCamera &camera, sf::Vector2f size, sf::FloatRect pixels,
                           PickOptions options) {
    // El recuadro se puede arrastrar hacia cualquier lado.
    if (pixels.size.x < 0) {
      pixels.position.x += pixels.size.x;
      pixels.size.x = -pixels.size.x;
    }
    if (pixels.size.y < 0) {
      pixels.position.y += pixels.size.y;
      pixels.size.y = -pixels.size.y;
    }
    std::vector<int> picked;
    for (const DocumentWorld::Instance *instance : still.DrawOrder()) {
      if (Locked(still, *instance)) {
        continue;
      }
      const Shape shape = ShapeOf(*instance, sizes);
      sf::Vector2f low = camera.ToScreen(shape.corners[0], size);
      sf::Vector2f high = low;
      for (const sf::Vector2f &corner : shape.corners) {
        const sf::Vector2f at = camera.ToScreen(corner, size);
        low = {std::min(low.x, at.x), std::min(low.y, at.y)};
        high = {std::max(high.x, at.x), std::max(high.y, at.y)};
      }
      if (!shape.area) {
        low -= sf::Vector2f(options.handle, options.handle);
        high += sf::Vector2f(options.handle, options.handle);
      }
      if (sf::FloatRect(low, high - low).findIntersection(pixels) || pixels.contains(low)) {
        picked.push_back(instance->Id());
      }
    }
    return picked;
  }

  Gizmo GizmoFor(const SceneDocument &document, int primary, const ViewCamera &camera, sf::Vector2f size, float length) {
    const Pose pose = WorldPose(document, primary);
    return {camera.ToScreen(ToFloat(pose.position), size), static_cast<float>(pose.rotation), length};
  }

  Handle HandleAt(Tool tool, const Gizmo &gizmo, sf::Vector2f pixel, float grab) {
    const sf::Vector2f offset = pixel - gizmo.pivot;
    const bool center = std::fabs(offset.x) <= grab + 1.f && std::fabs(offset.y) <= grab + 1.f;
    switch (tool) {
    case Tool::Select:
      return Handle::None;
    case Tool::Move:
      if (center) {
        return Handle::Free;
      }
      if (DistanceToSegment(pixel, gizmo.pivot + sf::Vector2f(grab, 0.f), gizmo.pivot + sf::Vector2f(gizmo.length + grab, 0.f)) <= grab) {
        return Handle::AxisX;
      }
      if (DistanceToSegment(pixel, gizmo.pivot + sf::Vector2f(0.f, grab), gizmo.pivot + sf::Vector2f(0.f, gizmo.length + grab)) <= grab) {
        return Handle::AxisY;
      }
      return Handle::None;
    case Tool::Rotate:
      return std::fabs(Length(offset) - gizmo.length) <= grab ? Handle::Ring : Handle::None;
    case Tool::Scale: {
      if (center) {
        return Handle::Uniform;
      }
      // Los ejes del objeto en pantalla: con el eje y hacia abajo, el y local es el x girado 90 grados en el mismo sentido.
      const float angle = gizmo.angle * static_cast<float>(DEGREES);
      const sf::Vector2f u(std::cos(angle), std::sin(angle));
      const sf::Vector2f v(-std::sin(angle), std::cos(angle));
      const sf::Vector2f tipX = gizmo.pivot + u * gizmo.length;
      const sf::Vector2f tipY = gizmo.pivot + v * gizmo.length;
      if (Length(pixel - tipX) <= grab * 1.5f) {
        return Handle::AxisX;
      }
      if (Length(pixel - tipY) <= grab * 1.5f) {
        return Handle::AxisY;
      }
      return Handle::None;
    }
    }
    return Handle::None;
  }

  Manipulation::Manipulation(const SceneDocument &document, const std::vector<int> &roots, int primary, Tool tool, Handle handle, const ViewCamera &camera,
                             sf::Vector2f size, sf::Vector2f start)
      : tool_(tool), handle_(handle), camera_(camera), size_(size), start_(start), grid_(document.grid) {
    for (const int id : roots) {
      const SceneDocument::Object *object = document.Find(id);
      if (!object) {
        continue;
      }
      if (id == primary) {
        primary_ = roots_.size();
      }
      roots_.push_back({id, object->transform, WorldPose(document, id), object->parent ? WorldAffine(document, *object->parent).Inverse() : Affine{}});
    }
    const int lead = document.Find(primary) ? primary : (roots_.empty() ? 0 : roots_.front().id);
    const Pose pose = WorldPose(document, lead);
    pivot_ = pose.position;
    axes_ = pose.rotation;
  }

  bool Manipulation::Dragged(sf::Vector2f pixel) const { return Length(pixel - start_) >= DRAG_THRESHOLD; }

  std::vector<std::pair<int, SceneDocument::Transform>> Manipulation::At(sf::Vector2f pixel, bool snap) const {
    std::vector<std::pair<int, SceneDocument::Transform>> result;
    if (roots_.empty()) {
      return result;
    }
    const Root &lead = roots_[primary_];
    const sf::Vector2f pivotScreen = camera_.ToScreen(ToFloat(pivot_), size_);
    // Una posición que no cambió en el mundo conserva su valor local tal cual: el redondeo no la toca.
    const auto place = [](const Root &root, const SceneDocument::Vector &world, SceneDocument::Transform &transform) {
      if (world != root.world.position) {
        transform.position = LocalPosition(root.parentInverse, world);
      }
    };

    if (handle_ == Handle::Ring) {
      // En doble precisión: atan2 de float deja millonésimas de error en un giro de 90 grados exactos.
      const auto angle = [&pivotScreen](sf::Vector2f at) {
        return std::atan2(static_cast<double>(at.y) - pivotScreen.y, static_cast<double>(at.x) - pivotScreen.x);
      };
      double delta = (angle(pixel) - angle(start_)) / DEGREES;
      delta = std::remainder(delta, 360.0); // entre -180 y 180: el giro más corto
      if (snap) {
        delta = Snap(lead.local.rotation + delta, ROTATION_STEP) - lead.local.rotation;
      }
      const double cosine = std::cos(delta * DEGREES);
      const double sine = std::sin(delta * DEGREES);
      for (const Root &root : roots_) {
        SceneDocument::Transform transform = root.local;
        transform.rotation = Clean(WrapRotation(root.local.rotation + delta));
        const double dx = root.world.position[0] - pivot_[0];
        const double dy = root.world.position[1] - pivot_[1];
        place(root, {pivot_[0] + cosine * dx - sine * dy, pivot_[1] + sine * dx + cosine * dy}, transform);
        result.emplace_back(root.id, transform);
      }
      return result;
    }

    if (handle_ == Handle::Uniform || (tool_ == Tool::Scale && (handle_ == Handle::AxisX || handle_ == Handle::AxisY))) {
      // Los ejes del manipulador y las distancias al centro, en doble precisión como el giro.
      const double angle = axes_ * DEGREES;
      const std::array<double, 2> u{std::cos(angle), std::sin(angle)};
      const std::array<double, 2> v{-u[1], u[0]};
      const std::array<double, 2> from{static_cast<double>(start_.x) - pivotScreen.x, static_cast<double>(start_.y) - pivotScreen.y};
      const std::array<double, 2> to{static_cast<double>(pixel.x) - pivotScreen.x, static_cast<double>(pixel.y) - pivotScreen.y};
      const auto dot = [](const std::array<double, 2> &a, const std::array<double, 2> &b) { return a[0] * b[0] + a[1] * b[1]; };
      std::array<double, 2> factor{1, 1};
      if (handle_ == Handle::Uniform && std::sqrt(dot(from, from)) > 1e-3) {
        factor[0] = factor[1] = std::sqrt(dot(to, to)) / std::sqrt(dot(from, from));
      } else if (handle_ == Handle::AxisX && std::fabs(dot(from, u)) > 1e-3) {
        factor[0] = dot(to, u) / dot(from, u);
      } else if (handle_ == Handle::AxisY && std::fabs(dot(from, v)) > 1e-3) {
        factor[1] = dot(to, v) / dot(from, v);
      }
      for (std::size_t axis = 0; axis < factor.size(); ++axis) {
        if (snap && factor[axis] != 1) {
          // El valor del principal cae en un paso; nunca en 0, que el formato no admite.
          double value = Snap(lead.local.scale[axis] * factor[axis], SCALE_STEP);
          if (value == 0) {
            value = (lead.local.scale[axis] * factor[axis] < 0 ? -1 : 1) * SCALE_STEP;
          }
          factor[axis] = value / lead.local.scale[axis];
        }
      }
      if (factor[0] == 1 && factor[1] == 1) {
        for (const Root &root : roots_) {
          result.emplace_back(root.id, root.local);
        }
        return result;
      }
      for (const Root &root : roots_) {
        SceneDocument::Transform transform = root.local;
        for (std::size_t axis = 0; axis < factor.size(); ++axis) {
          const double value = Clean(root.local.scale[axis] * factor[axis]);
          transform.scale[axis] = value != 0 ? value : (root.local.scale[axis] < 0 ? -0.001 : 0.001);
        }
        // La distancia al centro crece igual que la escala, a lo largo de los ejes del manipulador.
        const double dx = root.world.position[0] - pivot_[0];
        const double dy = root.world.position[1] - pivot_[1];
        const double alongU = dx * u[0] + dy * u[1];
        const double alongV = dx * v[0] + dy * v[1];
        place(root,
              {pivot_[0] + alongU * factor[0] * u[0] + alongV * factor[1] * v[0], pivot_[1] + alongU * factor[0] * u[1] + alongV * factor[1] * v[1]},
              transform);
        result.emplace_back(root.id, transform);
      }
      return result;
    }

    // Mover: con el objeto o con el centro, libre; con una flecha, a lo largo de su eje del mundo.
    SceneDocument::Vector delta{(pixel.x - start_.x) / camera_.zoom, (pixel.y - start_.y) / camera_.zoom};
    if (handle_ == Handle::AxisX) {
      delta[1] = 0;
    } else if (handle_ == Handle::AxisY) {
      delta[0] = 0;
    }
    if (snap) {
      if (handle_ != Handle::AxisY) {
        delta[0] = Snap(lead.world.position[0] + delta[0], grid_[0]) - lead.world.position[0];
      }
      if (handle_ != Handle::AxisX) {
        delta[1] = Snap(lead.world.position[1] + delta[1], grid_[1]) - lead.world.position[1];
      }
    }
    for (const Root &root : roots_) {
      SceneDocument::Transform transform = root.local;
      place(root, {root.world.position[0] + delta[0], root.world.position[1] + delta[1]}, transform);
      result.emplace_back(root.id, transform);
    }
    return result;
  }

  std::optional<sf::FloatRect> CameraRect(const DocumentWorld::Instance &instance) {
    const auto *camera = instance.object.Find<SceneDocument::Camera>();
    if (!camera) {
      return std::nullopt;
    }
    const sf::Vector2f extent = ToFloat(camera->size);
    return sf::FloatRect(instance.Position() - extent / 2.f, extent);
  }

  int CameraCornerAt(const sf::FloatRect &world, const ViewCamera &camera, sf::Vector2f size, sf::Vector2f pixel, float grab) {
    const std::array<sf::Vector2f, 4> corners{world.position, sf::Vector2f(world.position.x + world.size.x, world.position.y), world.position + world.size,
                                              sf::Vector2f(world.position.x, world.position.y + world.size.y)};
    for (int i = 0; i < 4; ++i) {
      const sf::Vector2f at = camera.ToScreen(corners[static_cast<std::size_t>(i)], size);
      if (std::fabs(pixel.x - at.x) <= grab && std::fabs(pixel.y - at.y) <= grab) {
        return i;
      }
    }
    return -1;
  }

  SceneDocument::Vector CameraSizeAt(const sf::FloatRect &start, sf::Vector2f world, bool snap, SceneDocument::Size grid) {
    const double width = start.size.x;
    const double height = start.size.y;
    if (width <= 0 || height <= 0) {
      return {width, height};
    }
    // La esquina más alejada del centro manda, y la proporción de partida se conserva: lo que se ve no se deforma.
    const sf::Vector2f center = start.getCenter();
    const double factor = std::max(std::fabs(world.x - center.x) / (width / 2), std::fabs(world.y - center.y) / (height / 2));
    double resized = width * factor;
    if (snap && grid[0] > 0) {
      resized = Snap(resized, 2.0 * grid[0]);
    }
    resized = std::clamp(resized, MIN_CAMERA_SIZE, SceneDocument::MAX_COORDINATE);
    return {Clean(resized), Clean(std::min(resized * height / width, SceneDocument::MAX_COORDINATE))};
  }

  std::vector<Outline> OutlinesOf(const DocumentWorld::Instance &instance) {
    std::vector<Outline> outlines;
    if (const auto *collider = instance.object.Find<SceneDocument::Collider>()) {
      outlines.push_back({collider->trigger ? Outline::Kind::Trigger : Outline::Kind::Solid, BoxCorners(instance, collider->box), {}});
    }
    if (const auto *marker = instance.object.Find<SceneDocument::Marker>()) {
      Outline outline;
      outline.label = marker->kind;
      if (marker->box) {
        outline.kind = Outline::Kind::MarkerBox;
        outline.corners = BoxCorners(instance, *marker->box);
      } else {
        outline.kind = Outline::Kind::MarkerPoint;
        outline.corners.fill(instance.Position());
      }
      outlines.push_back(std::move(outline));
    }
    if (const std::optional<sf::FloatRect> rect = CameraRect(instance)) {
      const bool primary = instance.object.Find<SceneDocument::Camera>()->primary;
      outlines.push_back({primary ? Outline::Kind::PrimaryCamera : Outline::Kind::Camera,
                          {rect->position, sf::Vector2f(rect->position.x + rect->size.x, rect->position.y), rect->position + rect->size,
                           sf::Vector2f(rect->position.x, rect->position.y + rect->size.y)},
                          {}});
    }
    return outlines;
  }
} // namespace AeEditor::Levels
