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

  bool operator==(const CharacterDrawFragment &) const = default;
};

// Personaje en escena con apariencia, acción, vista y posición.
class CharacterSprite2D : public sf::Drawable {
public:
  // Crea un animador por pista con la apariencia inicial.
  CharacterSprite2D(std::shared_ptr<const CharacterCatalog2D> catalog, std::string_view definition, AnimationManager &animations,
                    AnimationGroup group, std::shared_ptr<const CharacterAtlas2D> atlas = nullptr);
  ~CharacterSprite2D() override; // retira su animador y descarta las marcas pendientes

  // No se copia ni mueve, el reloj apunta a su estado.
  CharacterSprite2D(const CharacterSprite2D &) = delete;
  CharacterSprite2D &operator=(const CharacterSprite2D &) = delete;

  bool Valid() const { return valid_; } // la definición existe y tiene rig 2D
  const CharacterCatalog2D &Catalog() const { return *catalog_; }

  // Aplica la apariencia sin tocar el reloj, o conserva la anterior.
  bool ApplyAppearance(const CharacterAppearance &appearance, CharacterProblems &problems);
  const CharacterAppearance &Appearance() const { return appearance_; }

  // Configura el clip sin reiniciar la acción en curso.
  bool SetAction(std::string_view action, CharacterProblems *problems = nullptr);
  bool Restart(); // reinicia la acción de cada pista
  const std::string &Action() const { return action_; }
  int Frame() const; // cuadro visible de la acción
  bool Finished() const; // terminó una acción Once

  void SetHeading(float degrees); // rumbo respecto a la cámara, con la histéresis del rig
  void SetHeading(sf::Vector2f heading);
  void SetView(CharacterView view); // fija una vista concreta
  void ForgetHeadingHistory(); // la cámara cambió
  CharacterView RequestedView() const { return requested_; }
  std::optional<CharacterViewSource> ResolvedView() const; // vista autorada de la pista principal

  void SetFeet(sf::Vector2f feet) { feet_ = feet; } // posición de los pies en el mundo
  sf::Vector2f Feet() const { return feet_; }
  void SetScale(float scale) { scale_ = scale; } // escala visual, una sola vez
  std::optional<sf::Vector2f> Socket(std::string_view socket) const; // socket de la pista principal en el mundo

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
  std::vector<CharacterEquipped2D> art_; // arte equipado
  std::string action_;
  CharacterDirectionSelector selector_;
  CharacterView requested_ = CharacterView::S;
  sf::Vector2f feet_;
  float scale_ = 1;
  mutable std::vector<CharacterDrawFragment> fragments_; // búfer que se reutiliza entre dibujos
};
