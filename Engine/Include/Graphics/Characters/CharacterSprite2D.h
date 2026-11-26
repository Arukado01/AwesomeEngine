#pragma once
#include "Graphics/Characters/CharacterCatalog2D.h"
#include "Managers/AnimationManager.h"

#include <SFML/Graphics/Drawable.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/System/Vector2.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class ResourceManager;

namespace sf {
  class RenderTarget;
  class Texture;
} // namespace sf

// Selector determinista de la vista (04 §4): sectores iguales desde N en el sentido de las agujas del reloj, con histéresis.
class CharacterDirectionSelector {
public:
  // directions es 4 u 8; la histéresis, en grados, de 0 a menos de medio sector.
  explicit CharacterDirectionSelector(int directions = 4, float hysteresis = 0, CharacterView initial = CharacterView::S);

  CharacterView Select(float degrees); // rumbo relativo a la cámara, desde N en el sentido de las agujas del reloj
  CharacterView Select(sf::Vector2f heading); // x hacia E e y hacia S; un vector nulo conserva el último rumbo
  void ForgetHistory(); // al cambiar de cámara: la próxima selección cuantiza sin la histéresis anterior
  CharacterView Current() const { return current_; }

private:
  int directions_;
  float hysteresis_;
  CharacterView current_;
  bool history_ = false; // ya hubo una selección con esta cámara
};

// Las texturas de un catálogo, prestadas por ResourceManager una vez: dibujar no vuelve a leer el disco.
class CharacterAtlas2D {
public:
  // Pide cada página y comprueba su tamaño; vacío y los problemas si falta alguna (un nuevo intento la vuelve a leer).
  static std::shared_ptr<const CharacterAtlas2D> Load(std::shared_ptr<const CharacterCatalog2D> catalog, ResourceManager &resources,
                                                      CharacterProblems &problems);

  const CharacterCatalog2D &Catalog() const { return *catalog_; }
  const sf::Texture *Texture(std::size_t page) const; // nullptr fuera de rango

private:
  CharacterAtlas2D() = default;

  std::shared_ptr<const CharacterCatalog2D> catalog_;
  std::vector<const sf::Texture *> textures_; // una por página; viven lo que el ResourceManager
};

// Una marca emitida por el reloj de una pista del actor, con la acción y la reproducción que la emitieron (04 §5 y §17).
struct CharacterMarkEvent {
  std::string action;
  std::string mark;
  int frame = 0; // cuadro que la emitió; 0 en una marca de entrada
  bool entry = false; // de entrada, al empezar la acción, o de cruce
  std::uint64_t generation = 0; // reproducción de su pista; cambiar o reiniciar su acción la incrementa
  std::string track; // pista que la emitió; vacío en un rig sin pistas

  bool operator==(const CharacterMarkEvent &) const = default;
};

// Un fragmento listo para dibujar, ya en coordenadas del mundo.
struct CharacterDrawFragment {
  std::size_t page = 0; // índice en CharacterCatalog2D::Pages
  CharacterRect rect; // región de la página
  sf::Vector2f position; // esquina superior izquierda en el mundo
  float scale = 1; // escala visual del actor
  bool flipped = false; // dibujo reflejado en horizontal
  CharacterColor color; // tinte por multiplicación; blanco si no se tinta
  std::string_view part; // pieza a la que pertenece; vive en el catálogo
  std::string_view fragment; // fragmentId; vive en el catálogo
  std::string_view layer; // capa del rig; vive en el catálogo
  std::size_t depth = 0; // posición de su capa en el orden de la vista o de la postura: de atrás adelante
  std::string_view track; // pista que lo dibuja; vive en el catálogo

  bool operator==(const CharacterDrawFragment &) const = default;
};

// Un personaje en una escena: su apariencia, una acción y un reloj por pista del rig, su vista y su posición (04 §3 y §17).
class CharacterSprite2D : public sf::Drawable {
public:
  // Crea un animador por pista en el grupo de la escena, con la apariencia inicial de la definición; atlas puede faltar si no se dibuja.
  CharacterSprite2D(std::shared_ptr<const CharacterCatalog2D> catalog, std::string_view definition, AnimationManager &animations,
                    AnimationGroup group, std::shared_ptr<const CharacterAtlas2D> atlas = nullptr);
  ~CharacterSprite2D() override; // retira sus animadores y descarta las marcas pendientes

  // El reloj llama a un estado propio en el montón: copiar o mover el actor dejaría al reloj apuntando a otro.
  CharacterSprite2D(const CharacterSprite2D &) = delete;
  CharacterSprite2D &operator=(const CharacterSprite2D &) = delete;

  bool Valid() const { return valid_; } // la definición existe y tiene rig 2D
  const CharacterCatalog2D &Catalog() const { return *catalog_; }

  // Valida y aplica; si falla, conserva la anterior. No toca el reloj: equipar a mitad de una acción conserva su cuadro.
  bool ApplyAppearance(const CharacterAppearance &appearance, CharacterProblems &problems);
  const CharacterAppearance &Appearance() const { return appearance_; }

  // Pone la acción en todas las pistas; la que ya la hace no se reinicia. Cambiarla descarta sus marcas pendientes.
  // Si alguna pista no la admite, no cambia nada.
  bool SetAction(std::string_view action, CharacterProblems *problems = nullptr);
  bool Restart(); // vuelve a empezar la acción de cada pista, como una interrupción por sí misma
  const std::string &Action() const; // acción de la pista principal, la primera del rig
  int Frame() const; // cuadro visible de la pista principal
  bool Finished() const; // la acción Once de la pista principal llegó a su último cuadro y se queda en él

  // Pistas (04 §17): cada una con su acción, su reloj y sus marcas. Un rig sin pistas tiene una sola, con ID vacío.
  const std::vector<CharacterTrack2D> &Tracks() const;
  bool SetTrackAction(std::string_view track, std::string_view action, CharacterProblems *problems = nullptr);
  bool RestartTrack(std::string_view track);
  bool SetTrackPaused(std::string_view track, bool paused); // detiene su reloj sin tocar el de las demás
  const std::string &TrackAction(std::string_view track) const; // vacío si la pista no existe o aún no tiene acción
  int TrackFrame(std::string_view track) const;
  bool TrackFinished(std::string_view track) const;

  void SetHeading(float degrees); // rumbo relativo a la cámara; el selector aplica la histéresis del rig
  void SetHeading(sf::Vector2f heading);
  void SetView(CharacterView view); // una vista concreta, como en el taller o en el editor
  void ForgetHeadingHistory(); // la cámara cambió
  CharacterView RequestedView() const { return requested_; }
  std::optional<CharacterViewSource> ResolvedView() const; // de qué vista autorada sale la pista principal; vacío si no se puede
  std::optional<CharacterViewSource> ResolvedView(std::string_view track) const; // cada pista la resuelve con su propia acción

  void SetFeet(sf::Vector2f feet) { feet_ = feet; } // posición de los pies en el mundo
  sf::Vector2f Feet() const { return feet_; }
  void SetScale(float scale) { scale_ = scale; } // escala visual, una sola vez
  std::optional<sf::Vector2f> Socket(std::string_view socket) const; // un socket de la pose de la pista principal en el mundo, con el espejo aplicado
  std::optional<sf::Vector2f> Socket(std::string_view socket, std::string_view track) const; // en la pose de esa pista, ya unida a la suya

  // Movimiento (04 §18): lo que avanza el personaje en un ciclo de la acción de la pista principal, en el mundo, hacia donde mira su vista,
  // con la escala visual; y la velocidad a la que la escena debe moverlo para que su apoyo no patine. Cero si la acción no declara avance.
  sf::Vector2f Advance() const;
  sf::Vector2f Velocity() const; // el avance de un ciclo entre lo que dura

  std::vector<CharacterMarkEvent> TakeMarks(); // las marcas emitidas desde la última llamada, en orden
  const std::vector<CharacterDrawFragment> &Fragments() const; // la pose actual, de atrás adelante; no cambia el estado

protected:
  void draw(sf::RenderTarget &target, sf::RenderStates states) const override;

private:
  struct Shared; // estado que también ve el reloj: la cola de marcas
  struct Equipped {
    const CharacterSlot *slot = nullptr;
    const CharacterPart *part = nullptr;
    const CharacterPart2D *art = nullptr;
    const CharacterSelection *selection = nullptr; // vive en appearance_
  };

  // El reloj y la acción de una pista.
  struct Track {
    AnimationHandle handle = INVALID_ANIMATION;
    const CharacterClip2D *clip = nullptr;
    std::string action;
  };
  // Dónde cae una pista en este cuadro: su vista, su pose y su origen en el mundo.
  struct Placement {
    CharacterViewSource source;
    const CharacterPoseFrames2D *pose = nullptr;
    std::size_t frame = 0;
    CharacterPoint root; // los pies en el lienzo, reflejados si la vista se refleja
    sf::Vector2f origin; // dónde caen esos pies en el mundo: los del actor más la unión con su pista
  };

  void Rebuild(); // recalcula lo equipado tras cambiar la apariencia
  bool Play(std::size_t track, const CharacterClip2D &clip, const std::string &action); // configura el reloj de una pista
  std::optional<std::size_t> FindTrack(std::string_view track, CharacterProblems *problems) const;
  int FrameOf(std::size_t track) const;
  std::optional<CharacterViewSource> SourceOf(std::size_t track) const;
  std::optional<Placement> Place(std::size_t track, std::size_t depth = 0) const; // vacío si esa pista no se puede dibujar
  CharacterPoint PointOf(const Placement &placement, std::size_t socket) const; // un socket en el lienzo, con el espejo aplicado
  sf::Vector2f World(const Placement &placement, CharacterPoint point) const; // un punto del lienzo de esa pista en el mundo
  std::optional<sf::Vector2f> SocketAt(std::size_t track, std::string_view socket) const;

  std::shared_ptr<const CharacterCatalog2D> catalog_;
  std::shared_ptr<const CharacterAtlas2D> atlas_;
  AnimationManager &animations_;
  std::shared_ptr<Shared> shared_;
  const CharacterRig2D *rig_ = nullptr;
  bool valid_ = false;
  CharacterAppearance appearance_;
  std::vector<Equipped> equipped_;
  std::vector<CharacterEquipped2D> art_; // lo mismo, como lo pide ResolveView; las variantes viven en appearance_
  std::vector<Track> tracks_; // una por pista del rig, en su orden; la primera es la principal
  CharacterDirectionSelector selector_;
  CharacterView requested_ = CharacterView::S;
  sf::Vector2f feet_;
  float scale_ = 1;
  mutable std::vector<CharacterDrawFragment> fragments_; // búfer que se reutiliza entre dibujos
};
