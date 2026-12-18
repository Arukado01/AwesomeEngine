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

// La vista de edición sin ventana: su cámara libre, lo que ocupa cada objeto, elegir con el ratón y los manipuladores.
// Todo se calcula con la geometría del documento y la inversa de la vista, así que se prueba sin abrir nada.
namespace AeEditor::Levels {
  // La cámara de la vista de edición: el punto del mundo que queda en el centro y cuántos píxeles mide una unidad.
  struct ViewCamera {
    static constexpr float MIN_ZOOM = 0.02f;
    static constexpr float MAX_ZOOM = 64.f;

    sf::Vector2f center{400.f, 400.f};
    float zoom = 1.f;

    sf::Vector2f ToScreen(sf::Vector2f world, sf::Vector2f size) const; // píxel de la vista, desde su esquina superior izquierda
    sf::Vector2f ToWorld(sf::Vector2f pixel, sf::Vector2f size) const;
    sf::View View(sf::Vector2f size) const; // la vista de SFML que dibuja lo mismo en un destino de ese tamaño
    void ZoomAt(sf::Vector2f pixel, sf::Vector2f size, float factor); // el punto del mundo bajo el ratón no se mueve
    void Pan(sf::Vector2f pixelDelta, sf::Vector2f size); // el mundo sigue al ratón
    void Frame(sf::FloatRect world, sf::Vector2f size); // ese rectángulo del mundo cabe entero y centrado
  };

  // La cámara inicial de un nivel: lo que encuadra su cámara primaria; sin ella, el área de diseño.
  ViewCamera FrameLevel(const SceneDocument &document, sf::Vector2f size, sf::Vector2f designSize);

  // El nivel quieto: sus instancias sin comportamientos ni animadores, con las transformaciones y el orden del motor.
  std::unique_ptr<DocumentWorld> StillWorld(const SceneDocument &document);

  // Tamaño en píxeles de una textura (relativa a Content/Textures/); vacío si no se conoce o no se puede leer.
  using TextureSize = std::function<std::optional<sf::Vector2f>(const std::string &texture)>;

  // Lo que ocupa un objeto en el mundo: su imagen girada y escalada, su caja o, si no tiene ninguna, un punto.
  struct Shape {
    std::array<sf::Vector2f, 4> corners{}; // en el mundo, en orden alrededor del rectángulo
    bool area = false; // false: es un punto (corners[0]) y se elige por su asa
  };
  Shape ShapeOf(const DocumentWorld::Instance &instance, const TextureSize &sizes);

  struct PickOptions {
    float tolerance = 1.f; // píxeles alrededor de una imagen o una caja que todavía cuentan
    float handle = 6.f; // medio lado, en píxeles, del asa de un objeto sin imagen ni caja
  };

  // El objeto visible más alto bajo el píxel, según capa, orden y posición; 0 si no hay. Las capas ocultas o bloqueadas no cuentan.
  int Pick(const DocumentWorld &still, const TextureSize &sizes, const ViewCamera &camera, sf::Vector2f size, sf::Vector2f pixel,
           PickOptions options = {});
  // Los que toca un recuadro de píxeles, del más bajo al más alto: el último queda como principal.
  std::vector<int> PickBox(const DocumentWorld &still, const TextureSize &sizes, const ViewCamera &camera, sf::Vector2f size, sf::FloatRect pixels,
                           PickOptions options = {});

  enum class Tool { Select, Move, Rotate, Scale };
  enum class Handle { None, Free, AxisX, AxisY, Ring, Uniform };

  // El manipulador en pantalla: su centro, el giro de sus ejes (los del objeto al escalar) y su largo, en píxeles.
  struct Gizmo {
    sf::Vector2f pivot;
    float angle = 0.f; // grados, en el sentido del motor
    float length = 70.f;
  };
  Gizmo GizmoFor(const SceneDocument &document, int primary, const ViewCamera &camera, sf::Vector2f size, float length);
  Handle HandleAt(Tool tool, const Gizmo &gizmo, sf::Vector2f pixel, float grab = 6.f);

  // Pasos de ajuste: posición a la rejilla del nivel, giros de 15 grados y escalas de 0,1.
  inline constexpr double ROTATION_STEP = 15;
  inline constexpr double SCALE_STEP = 0.1;
  inline constexpr float DRAG_THRESHOLD = 3.f; // píxeles que debe moverse el ratón para que un clic sea un arrastre

  // Un arrastre con un manipulador: guarda lo que hacía falta al empezar y calcula siempre desde ahí, sin acumular error.
  class Manipulation {
  public:
    Manipulation(const SceneDocument &document, const std::vector<int> &roots, int primary, Tool tool, Handle handle, const ViewCamera &camera,
                 sf::Vector2f size, sf::Vector2f start);

    // Las transformaciones nuevas de las raíces con el ratón en ese píxel; snap ajusta a la rejilla y a los pasos.
    std::vector<std::pair<int, SceneDocument::Transform>> At(sf::Vector2f pixel, bool snap) const;
    bool Dragged(sf::Vector2f pixel) const; // el ratón ya pasó el umbral de arrastre
    Tool GetTool() const { return tool_; }
    Handle GetHandle() const { return handle_; }

  private:
    struct Root {
      int id = 0;
      SceneDocument::Transform local; // la de partida
      Pose world; // la de partida
      Affine parentInverse; // para pasar al padre lo que se calcula en el mundo
    };

    std::vector<Root> roots_;
    std::size_t primary_ = 0; // la raíz cuyo valor se ajusta a los pasos
    Tool tool_;
    Handle handle_;
    ViewCamera camera_;
    sf::Vector2f size_;
    sf::Vector2f start_;
    SceneDocument::Vector pivot_{0, 0}; // en el mundo: la posición del principal al empezar
    double axes_ = 0; // giro de los ejes del manipulador, en grados
    SceneDocument::Size grid_{16, 16};
  };

  inline constexpr double MIN_CAMERA_SIZE = 16; // el ancho más pequeño que dejan las asas de la cámara

  // El rectángulo de la vista de una cámara en el mundo: centrado en su objeto y sin su giro, como lo usa la escena.
  std::optional<sf::FloatRect> CameraRect(const DocumentWorld::Instance &instance);
  // La esquina del rectángulo bajo el píxel: 0 arriba a la izquierda y las demás en el sentido de las agujas del reloj; -1 si ninguna.
  int CameraCornerAt(const sf::FloatRect &world, const ViewCamera &camera, sf::Vector2f size, sf::Vector2f pixel, float grab);
  // El tamaño al llevar una esquina a ese punto del mundo: crece por los dos lados y en proporción; con snap, el ancho en pasos de dos celdas.
  SceneDocument::Vector CameraSizeAt(const sf::FloatRect &start, sf::Vector2f world, bool snap, SceneDocument::Size grid);

  // Lo que la vista dibuja encima de un objeto, en el mundo: su caja sólida o disparadora, su marcador y el marco de su cámara.
  struct Outline {
    enum class Kind { Solid, Trigger, MarkerPoint, MarkerBox, Camera, PrimaryCamera };
    Kind kind = Kind::Solid;
    std::array<sf::Vector2f, 4> corners{}; // un punto repite corners[0]
    std::string label; // el tipo del marcador; vacío en los demás
  };
  std::vector<Outline> OutlinesOf(const DocumentWorld::Instance &instance);
} // namespace AeEditor::Levels
