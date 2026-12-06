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

// Elige la vista por sectores iguales, con histéresis.
class CharacterDirectionSelector {
public:
  // Selector de 4 u 8 direcciones con histéresis.
  explicit CharacterDirectionSelector(int directions = 4, float hysteresis = 0, CharacterView initial = CharacterView::S);

  CharacterView Select(float degrees); // rumbo respecto a la cámara
  CharacterView Select(sf::Vector2f heading); // x hacia el este e y hacia el sur
  void ForgetHistory(); // olvida la histéresis al cambiar de cámara
  CharacterView Current() const { return current_; }

private:
  int directions_;
  float hysteresis_;
  CharacterView current_;
  bool history_ = false; // ya hubo una selección con esta cámara
};

// Texturas de un catálogo, cargadas una vez.
class CharacterAtlas2D {
public:
  // Carga las páginas y comprueba su tamaño.
  static std::shared_ptr<const CharacterAtlas2D> Load(std::shared_ptr<const CharacterCatalog2D> catalog, ResourceManager &resources,
                                                      CharacterProblems &problems);

  const CharacterCatalog2D &Catalog() const { return *catalog_; }
  const sf::Texture *Texture(std::size_t page) const; // nullptr fuera de rango

private:
  CharacterAtlas2D() = default;

  std::shared_ptr<const CharacterCatalog2D> catalog_;
  std::vector<const sf::Texture *> textures_; // una por página
};

// Marca emitida por el reloj de una pista.
struct CharacterMarkEvent {
  std::string action;
  std::string mark;
  int frame = 0; // cuadro que la emitió
  bool entry = false; // de entrada, al empezar la acción, o de cruce
  std::uint64_t generation = 0; // sube al cambiar la acción
  std::string track; // pista que la emitió

  bool operator==(const CharacterMarkEvent &) const = default;
};

// Un fragmento listo para dibujar, ya en coordenadas del mundo.
struct CharacterDrawFragment {
  std::size_t page = 0; // índice en CharacterCatalog2D::Pages
  CharacterRect rect; // región de la página
  sf::Vector2f position; // esquina superior izquierda en el mundo
  float scale = 1; // escala visual del actor
  bool flipped = false; // dibujo reflejado en horizontal
  CharacterColor color; // tinte que multiplica, blanco sin tinte
  std::string_view part; // pieza a la que pertenece
  std::string_view fragment; // ID del fragmento, guardado en el catálogo
  std::string_view layer; // capa del rig
  std::size_t depth = 0; // profundidad de su capa
  std::string_view track; // pista que lo dibuja

  bool operator==(const CharacterDrawFragment &) const = default;
};

// Un personaje en una escena, con su apariencia, acción y vista.
class CharacterSprite2D : public sf::Drawable {
public:
  // Crea un animador por pista con la apariencia inicial.
  CharacterSprite2D(std::shared_ptr<const CharacterCatalog2D> catalog, std::string_view definition, AnimationManager &animations,
                    AnimationGroup group, std::shared_ptr<const CharacterAtlas2D> atlas = nullptr);
  ~CharacterSprite2D() override; // retira sus animadores y descarta las marcas pendientes

  // No se copia ni mueve, el reloj apunta a su estado.
  CharacterSprite2D(const CharacterSprite2D &) = delete;
  CharacterSprite2D &operator=(const CharacterSprite2D &) = delete;

  bool Valid() const { return valid_; } // la definición existe y tiene rig 2D
  const CharacterCatalog2D &Catalog() const { return *catalog_; }

  // Aplica la apariencia sin tocar el reloj, o conserva la anterior.
  bool ApplyAppearance(const CharacterAppearance &appearance, CharacterProblems &problems);
  const CharacterAppearance &Appearance() const { return appearance_; }

  // Pone la acción en todas las pistas.
  bool SetAction(std::string_view action, CharacterProblems *problems = nullptr);
  bool Restart(); // reinicia la acción de cada pista
  const std::string &Action() const; // acción de la pista principal, la primera del rig
  int Frame() const; // cuadro visible de la pista principal
  bool Finished() const; // terminó una acción Once

  // Pistas con su acción, su reloj y sus marcas.
  const std::vector<CharacterTrack2D> &Tracks() const;
  bool SetTrackAction(std::string_view track, std::string_view action, CharacterProblems *problems = nullptr);
  bool RestartTrack(std::string_view track);
  bool SetTrackPaused(std::string_view track, bool paused); // detiene su reloj sin tocar el de las demás
  const std::string &TrackAction(std::string_view track) const; // vacío si la pista no existe o no tiene acción
  int TrackFrame(std::string_view track) const;
  bool TrackFinished(std::string_view track) const;

  void SetHeading(float degrees); // rumbo respecto a la cámara, con la histéresis del rig
  void SetHeading(sf::Vector2f heading);
  void SetView(CharacterView view); // fija una vista concreta
  void ForgetHeadingHistory(); // la cámara cambió
  CharacterView RequestedView() const { return requested_; }
  std::optional<CharacterViewSource> ResolvedView() const; // vista autorada de la pista principal
  std::optional<CharacterViewSource> ResolvedView(std::string_view track) const; // cada pista la resuelve con su propia acción

  void SetFeet(sf::Vector2f feet) { feet_ = feet; } // posición de los pies en el mundo
  sf::Vector2f Feet() const { return feet_; }
  void SetScale(float scale) { scale_ = scale; } // escala visual, una sola vez
  std::optional<sf::Vector2f> Socket(std::string_view socket) const; // socket de la pista principal en el mundo
  std::optional<sf::Vector2f> Socket(std::string_view socket, std::string_view track) const; // posición de un socket en esa pista

  // Avance por ciclo y velocidad para que el apoyo no patine.
  sf::Vector2f Advance() const;
  sf::Vector2f Velocity() const; // el avance de un ciclo entre lo que dura

  std::vector<CharacterMarkEvent> TakeMarks(); // las marcas emitidas desde la última llamada, en orden
  const std::vector<CharacterDrawFragment> &Fragments() const; // fragmentos de la pose, de atrás adelante

protected:
  void draw(sf::RenderTarget &target, sf::RenderStates states) const override;

private:
  struct Shared; // estado compartido con el reloj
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
  // Dónde cae una pista en este cuadro.
  struct Placement {
    CharacterViewSource source;
    const CharacterPoseFrames2D *pose = nullptr;
    std::size_t frame = 0;
    CharacterPoint root; // pies en el lienzo
    sf::Vector2f origin; // pies en el mundo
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
  std::vector<CharacterEquipped2D> art_; // arte equipado
  std::vector<Track> tracks_; // una por pista, la primera es la principal
  CharacterDirectionSelector selector_;
  CharacterView requested_ = CharacterView::S;
  sf::Vector2f feet_;
  float scale_ = 1;
  mutable std::vector<CharacterDrawFragment> fragments_; // búfer que se reutiliza entre dibujos
};
