#pragma once

#include "Editor/Levels/LevelMath.h"
#include "Scene/Document/DocumentWorld.h"

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/View.hpp>
#include <SFML/System/Vector2.hpp>

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Vista de edición sin ventana, con cámara, selección y manipuladores.
namespace AeEditor::Levels {
  // Cámara de edición con su centro y píxeles por unidad.
  struct ViewCamera {
    static constexpr float MIN_ZOOM = 0.02f;
    static constexpr float MAX_ZOOM = 64.f;

    sf::Vector2f center{400.f, 400.f};
    float zoom = 1.f;

    sf::Vector2f ToScreen(sf::Vector2f world, sf::Vector2f size) const; // píxel de la vista, desde su esquina superior izquierda
    sf::Vector2f ToWorld(sf::Vector2f pixel, sf::Vector2f size) const;
    sf::View View(sf::Vector2f size) const; // vista de SFML equivalente para ese tamaño
    void ZoomAt(sf::Vector2f pixel, sf::Vector2f size, float factor); // el punto del mundo bajo el ratón no se mueve
    void Pan(sf::Vector2f pixelDelta, sf::Vector2f size); // el mundo sigue al ratón
    void Frame(sf::FloatRect world, sf::Vector2f size); // ese rectángulo del mundo cabe entero y centrado
  };

  // Encuadre inicial de la cámara primaria o del diseño.
  ViewCamera FrameLevel(const SceneDocument &document, sf::Vector2f size, sf::Vector2f designSize);

  // Nivel quieto sin comportamientos ni animadores, como el motor.
  std::unique_ptr<DocumentWorld> StillWorld(const SceneDocument &document);

  // Tamaño de una textura, vacío si no se conoce.
  using TextureSize = std::function<std::optional<sf::Vector2f>(const std::string &texture)>;

  // Forma de un objeto como imagen, caja o punto.
  struct Shape {
    std::array<sf::Vector2f, 4> corners{}; // en el mundo, en orden alrededor del rectángulo
    bool area = false; // false si es un punto que se elige por su asa
  };
  Shape ShapeOf(const DocumentWorld::Instance &instance, const TextureSize &sizes);

  struct PickOptions {
    float tolerance = 1.f; // margen en píxeles alrededor de imagen o caja
    float handle = 6.f; // medio lado del asa sin imagen ni caja
  };

  // Objeto visible de encima bajo el píxel, o 0.
  int Pick(const DocumentWorld &still, const TextureSize &sizes, const ViewCamera &camera, sf::Vector2f size, sf::Vector2f pixel,
           PickOptions options = {});
  // Objetos bajo un recuadro, el último queda principal.
  std::vector<int> PickBox(const DocumentWorld &still, const TextureSize &sizes, const ViewCamera &camera, sf::Vector2f size, sf::FloatRect pixels,
                           PickOptions options = {});

  enum class Tool { Select, Move, Rotate, Scale };
  enum class Handle { None, Free, AxisX, AxisY, Ring, Uniform };

  // Manipulador en pantalla con centro, giro y largo en píxeles.
  struct Gizmo {
    sf::Vector2f pivot;
    float angle = 0.f; // grados, en el sentido del motor
    float length = 70.f;
  };
  Gizmo GizmoFor(const SceneDocument &document, int primary, const ViewCamera &camera, sf::Vector2f size, float length);
  Handle HandleAt(Tool tool, const Gizmo &gizmo, sf::Vector2f pixel, float grab = 6.f);

  // Rejilla, giros de 15 grados y escalas de 0,1.
  inline constexpr double ROTATION_STEP = 15;
  inline constexpr double SCALE_STEP = 0.1;
  inline constexpr float DRAG_THRESHOLD = 3.f; // píxeles para que un clic pase a arrastre

  // Arrastre que calcula siempre desde el inicio, sin acumular error.
  class Manipulation {
  public:
    Manipulation(const SceneDocument &document, const std::vector<int> &roots, int primary, Tool tool, Handle handle, const ViewCamera &camera,
                 sf::Vector2f size, sf::Vector2f start);

    // Transformaciones de las raíces con el ratón en ese píxel.
    std::vector<std::pair<int, SceneDocument::Transform>> At(sf::Vector2f pixel, bool snap) const;
    bool Dragged(sf::Vector2f pixel) const; // el ratón ya pasó el umbral de arrastre
    Tool GetTool() const { return tool_; }
    Handle GetHandle() const { return handle_; }

  private:
    struct Root {
      int id = 0;
      SceneDocument::Transform local; // la de partida
      Pose world; // la de partida
      Affine parentInverse; // pasa al padre lo calculado en el mundo
    };

    std::vector<Root> roots_;
    std::size_t primary_ = 0; // la raíz cuyo valor se ajusta a los pasos
    Tool tool_;
    Handle handle_;
    ViewCamera camera_;
    sf::Vector2f size_;
    sf::Vector2f start_;
    SceneDocument::Vector pivot_{0, 0}; // posición del principal al empezar, en el mundo
    double axes_ = 0; // giro de los ejes del manipulador, en grados
    SceneDocument::Size grid_{16, 16};
  };

  inline constexpr double MIN_CAMERA_SIZE = 16; // ancho mínimo que dejan las asas de la cámara

  // Rectángulo de una cámara en el mundo, sin giro.
  std::optional<sf::FloatRect> CameraRect(const DocumentWorld::Instance &instance);
  // Esquina bajo el píxel en sentido horario, -1 si ninguna.
  int CameraCornerAt(const sf::FloatRect &world, const ViewCamera &camera, sf::Vector2f size, sf::Vector2f pixel, float grab);
  // Tamaño al llevar una esquina a ese punto, en proporción.
  SceneDocument::Vector CameraSizeAt(const sf::FloatRect &start, sf::Vector2f world, bool snap, SceneDocument::Size grid);

  // Contorno de un objeto con caja, marcador y cámara.
  struct Outline {
    enum class Kind { Solid, Trigger, MarkerPoint, MarkerBox, Camera, PrimaryCamera };
    Kind kind = Kind::Solid;
    std::array<sf::Vector2f, 4> corners{}; // un punto repite corners[0]
    std::string label; // tipo del marcador, vacío en los demás
  };
  std::vector<Outline> OutlinesOf(const DocumentWorld::Instance &instance);
} // namespace AeEditor::Levels
