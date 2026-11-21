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

// Una marca emitida por el reloj del actor, con la acción y la reproducción que la emitieron (04 §5).
struct CharacterMarkEvent {
  std::string action;
  std::string mark;
  int frame = 0; // cuadro que la emitió; 0 en una marca de entrada
  bool entry = false; // de entrada, al empezar la acción, o de cruce
  std::uint64_t generation = 0; // reproducción; cambiar o reiniciar la acción la incrementa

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
  std::size_t depth = 0; // posición de su capa en el orden de la vista: de atrás adelante

  bool operator==(const CharacterDrawFragment &) const = default;
};

// Un personaje en una escena: su apariencia, su acción con un solo animador, su vista y su posición (04 §3).
class CharacterSprite2D : public sf::Drawable {
public:
  // Crea su animador en el grupo de la escena con la apariencia inicial de la definición; atlas puede faltar si no se dibuja.
  CharacterSprite2D(std::shared_ptr<const CharacterCatalog2D> catalog, std::string_view definition, AnimationManager &animations,
                    AnimationGroup group, std::shared_ptr<const CharacterAtlas2D> atlas = nullptr);
  ~CharacterSprite2D() override; // retira su animador y descarta las marcas pendientes

  // El reloj llama a un estado propio en el montón: copiar o mover el actor dejaría al reloj apuntando a otro.
  CharacterSprite2D(const CharacterSprite2D &) = delete;
  CharacterSprite2D &operator=(const CharacterSprite2D &) = delete;

  bool Valid() const { return valid_; } // la definición existe y tiene rig 2D
  const CharacterCatalog2D &Catalog() const { return *catalog_; }

  // Valida y aplica; si falla, conserva la anterior. No toca el reloj: equipar a mitad de una acción conserva su cuadro.
  bool ApplyAppearance(const CharacterAppearance &appearance, CharacterProblems &problems);
  const CharacterAppearance &Appearance() const { return appearance_; }

  // Configura el clip de la acción; la misma acción en curso no se reinicia. Cambiarla descarta las marcas pendientes.
  bool SetAction(std::string_view action, CharacterProblems *problems = nullptr);
  bool Restart(); // vuelve a empezar la acción en curso, como una interrupción por sí misma
  const std::string &Action() const { return action_; }
  int Frame() const; // cuadro visible de la acción
  bool Finished() const; // una acción Once llegó a su último cuadro y se queda en él

  void SetHeading(float degrees); // rumbo relativo a la cámara; el selector aplica la histéresis del rig
  void SetHeading(sf::Vector2f heading);
  void SetView(CharacterView view); // una vista concreta, como en el taller o en el editor
  void ForgetHeadingHistory(); // la cámara cambió
  CharacterView RequestedView() const { return requested_; }
  std::optional<CharacterViewSource> ResolvedView() const; // de qué vista autorada sale el dibujo; vacío si no se puede

  void SetFeet(sf::Vector2f feet) { feet_ = feet; } // posición de los pies en el mundo
  sf::Vector2f Feet() const { return feet_; }
  void SetScale(float scale) { scale_ = scale; } // escala visual, una sola vez
  std::optional<sf::Vector2f> Socket(std::string_view socket) const; // un socket de la pose actual en el mundo, con el espejo aplicado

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

  void Rebuild(); // recalcula lo equipado tras cambiar la apariencia

  std::shared_ptr<const CharacterCatalog2D> catalog_;
  std::shared_ptr<const CharacterAtlas2D> atlas_;
  AnimationManager &animations_;
  AnimationHandle handle_ = INVALID_ANIMATION;
  std::shared_ptr<Shared> shared_;
  const CharacterRig2D *rig_ = nullptr;
  const CharacterClip2D *clip_ = nullptr;
  bool valid_ = false;
  CharacterAppearance appearance_;
  std::vector<Equipped> equipped_;
  std::vector<CharacterEquipped2D> art_; // lo mismo, como lo pide ResolveView; las variantes viven en appearance_
  std::string action_;
  CharacterDirectionSelector selector_;
  CharacterView requested_ = CharacterView::S;
  sf::Vector2f feet_;
  float scale_ = 1;
  mutable std::vector<CharacterDrawFragment> fragments_; // búfer que se reutiliza entre dibujos
};
