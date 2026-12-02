#pragma once
#include "Graphics/Characters/CharacterAppearance.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Adaptador 2D del Character System (Docs 04 §3 y §4): rigs, clips, páginas y el arte 2D de las piezas de un catálogo.

// Las ocho vistas de arte en el orden del selector: desde N en el sentido de las agujas del reloj.
enum class CharacterView : std::uint8_t { N, NE, E, SE, S, SW, W, NW };
inline constexpr std::size_t CHARACTER_VIEW_COUNT = 8;

// Regiones de una pieza: un cuerpo de noTrace con tres capas de 4544 cuadros (13632) cabe con margen (04 §17).
inline constexpr std::size_t CHARACTER_MAX_REGIONS = 16384;
inline constexpr std::size_t CHARACTER_MAX_TRACKS = 8; // pistas de un rig

std::string_view CharacterViewName(CharacterView view); // "N", "NE", ..., "NW"
std::optional<CharacterView> ParseCharacterView(std::string_view name); // vacío si no es una de las ocho
CharacterView MirrorCharacterView(CharacterView view); // E y W, NE y NW, SE y SW se cambian; N y S se quedan

// Un punto o un tamaño en píxeles del lienzo o de una página.
struct CharacterPoint {
  int x = 0;
  int y = 0;
  bool operator==(const CharacterPoint &) const = default;
};

// Un rectángulo de una página: esquina superior izquierda y tamaño.
struct CharacterRect {
  int left = 0;
  int top = 0;
  int width = 0;
  int height = 0;
  bool operator==(const CharacterRect &) const = default;
};

// Página del atlas; la textura la presta ResourceManager con la misma clave.
struct CharacterPage2D {
  std::string id; // pageId en su catálogo
  std::string catalog; // "catalogId@versión" del catálogo que la publica
  std::string texture; // clave relativa a Content/Textures/, dentro de la carpeta de su versión
  CharacterPoint size; // ancho y alto declarados, comprobados en el PNG
  std::string sha256; // huella de los bytes del archivo, comprobada al cargar
};

// Una región de una página con su pivote local, que puede quedar fuera de ella al recortar transparencia.
struct CharacterRegion2D {
  std::string id; // ID estable de la región dentro de su pieza
  std::size_t page = 0; // índice en CharacterCatalog2D::Pages
  CharacterRect rect;
  CharacterPoint pivot;
};

// Un trozo de una pieza: su pivote se une a un socket del rig y se dibuja en una capa.
struct CharacterFragment2D {
  std::string id; // fragmentId, único en su pieza
  std::string layer; // capa del rig donde se dibuja
  std::string socket; // socket del rig donde va su pivote
  std::string channel; // canal tintable de la pieza; vacío si no se tinta
  std::vector<std::string> variants; // variantes que lo llevan; vacío: todas
  std::map<std::string, std::array<std::vector<std::size_t>, CHARACTER_VIEW_COUNT>, std::less<>> poses; // acción y vista -> región de cada cuadro

  bool AppliesTo(std::string_view variant) const;
  const std::vector<std::size_t> *Frames(std::string_view action, CharacterView view) const; // nullptr si no tiene arte para esa vista
};

// El arte 2D de una pieza.
struct CharacterPart2D {
  bool mirror = false; // admite reflejar una vista; una pieza unilateral, como una linterna en la mano derecha, no
  std::vector<std::string> hides; // capas que tapa mientras se ve, como el pelo bajo un sombrero
  std::vector<CharacterRegion2D> regions;
  std::vector<CharacterFragment2D> fragments;
};

// Socket del rig y su padre; una raíz no tiene.
struct CharacterSocket2D {
  std::string id;
  std::string parent; // vacío en una raíz
};

// Alternativa para una vista sin pose propia: usar otra vista autorada, o reflejarla.
struct CharacterFallback2D {
  CharacterView view = CharacterView::S; // vista pedida
  CharacterView from = CharacterView::S; // vista autorada de la que sale
  bool mirror = false; // refleja el dibujo, los sockets y la pose completa
  std::vector<std::string> actions; // acciones a las que se aplica; vacío: todas
};

using CharacterPoseFrames2D = std::vector<std::vector<CharacterPoint>>; // cuadro -> posición de cada socket, en el orden del rig

// Una pista del rig (04 §17): sus capas llevan su propia acción, su reloj y sus marcas, como las piernas y el torso de noTrace.
struct CharacterTrack2D {
  std::string id; // trackId; vacío en la pista única de un rig que no declara pistas, como los de 5A
  std::vector<std::string> layers; // capas que dibuja; cada capa del rig está en una sola pista
  std::vector<std::string> actions; // acciones que admite; vacío: todas las del rig
  std::string anchorTrack; // pista a la que se une en su cuadro actual; vacío: va a los pies del actor
  std::string anchorSocket; // socket que coincide en las dos pistas, como la pelvis

  bool Admits(std::string_view action) const;
  bool Draws(std::string_view layer) const;
};

// Orden de capas de una postura (04 §17): mientras la acción de su pista es una de las suyas, sustituye al de la vista.
struct CharacterPosture2D {
  std::string track; // pista cuya acción decide
  std::vector<std::string> actions; // acciones de esa pista que lo activan, como tumbarse
  std::array<std::optional<std::vector<std::string>>, CHARACTER_VIEW_COUNT> order; // de atrás adelante por vista; sin la vista, manda el normal

  const std::vector<std::string> *Order(CharacterView requested, CharacterView from) const; // como CharacterRig2D::Order; nullptr si no tiene
};

// El esqueleto 2D de autoría de una familia: lienzo, sockets por pose, capas, vistas y acciones (04 §4).
struct CharacterRig2D {
  std::string id; // rigId
  int revision = 1;
  std::string projection; // "topdown", "isometric" o "side-scroller"
  int scale = 1; // escala de autoría; la visual se aplica una sola vez al dibujar
  CharacterPoint canvas; // ancho y alto del lienzo común de las poses
  CharacterPoint root; // los pies, en el lienzo
  int directions = 4; // salidas del selector: 4 u 8
  float hysteresis = 0; // grados de histéresis del selector, menos de medio paso
  std::vector<CharacterSocket2D> sockets;
  std::vector<std::string> layers; // capas en las que pintan las piezas
  std::array<std::optional<std::vector<std::string>>, CHARACTER_VIEW_COUNT> order; // capas de atrás adelante por vista; una que falta no se ve
  std::map<std::string, std::string, std::less<>> actions; // acción -> clipId
  std::map<std::string, std::array<CharacterPoseFrames2D, CHARACTER_VIEW_COUNT>, std::less<>> poses; // acción y vista -> cuadros; vacío: sin pose
  std::vector<CharacterFallback2D> fallbacks; // en el orden declarado
  std::vector<CharacterTrack2D> tracks; // al menos una; la primera no se une a otra y da la acción, el cuadro y los sockets por defecto
  std::vector<CharacterPosture2D> postures; // en el orden declarado: manda la primera cuya pista hace una de sus acciones

  std::optional<std::size_t> SocketIndex(std::string_view socket) const;
  std::optional<std::size_t> TrackIndex(std::string_view track) const;
  std::optional<std::size_t> TrackOfLayer(std::string_view layer) const; // la pista que dibuja esa capa
  const CharacterPoseFrames2D *Pose(std::string_view action, CharacterView view) const; // nullptr si esa vista no está autorada
  std::vector<CharacterView> Outputs() const; // las vistas que da el selector: cuatro u ocho
  const std::vector<std::string> *Order(CharacterView requested, CharacterView from) const; // la de la vista pedida o, si no tiene, la de la autorada
};

// Una marca de un clip: se emite al cruzar su cuadro.
struct CharacterMark2D {
  int frame = 0;
  std::string id;
};

// Un clip de frecuencia uniforme con sus marcas (04 §5).
struct CharacterClip2D {
  std::string id; // clipId
  int frames = 1;
  float fps = 1;
  bool loop = true; // false: Once, que conserva el último cuadro
  bool mirror = true; // admite vistas reflejadas
  std::vector<std::string> entryMarks; // al empezar la acción, una vez
  std::vector<CharacterMark2D> marks; // al cruzar su cuadro
};

// Referencia exacta a un catálogo, la que da el registro generado (05 §4) o una prueba.
struct CharacterCatalogReference {
  std::string catalogId;
  std::string catalogVersion;
  std::string manifest; // relativo a Content/
};

// De qué vista autorada sale la que se pide, para todo el conjunto equipado.
struct CharacterViewSource {
  CharacterView requested = CharacterView::S;
  CharacterView from = CharacterView::S; // vista autorada cuya geometría se usa
  bool mirror = false; // true: se refleja

  bool Authored() const { return !mirror && from == requested; }
};

// Una pieza equipada, vista por el adaptador: su arte y la variante elegida.
struct CharacterEquipped2D {
  const CharacterPart2D *art = nullptr;
  std::string_view variant;
};

// Catálogo inmutable: una versión exacta, validada entera, con lo que importa.
class CharacterCatalog2D {
public:
  // Lee el manifiesto y lo que cita bajo una carpeta Content y lo valida entero; vacío y los problemas si algo falla.
  static std::shared_ptr<const CharacterCatalog2D> Load(const std::filesystem::path &content, const CharacterCatalogReference &reference,
                                                        CharacterProblems &problems);

  const CharacterCatalogReference &Reference() const { return reference_; }
  std::string Identity() const { return reference_.catalogId + "@" + reference_.catalogVersion; }
  const CharacterModel &Model() const { return *model_; }
  bool Shared() const { return shared_; }
  const std::vector<CharacterPage2D> &Pages() const { return pages_; } // las suyas y las de sus importaciones
  const std::vector<CharacterRig2D> &Rigs() const { return rigs_; }
  const std::vector<CharacterClip2D> &Clips() const { return clips_; }
  const CharacterRig2D *FindRig(std::string_view id) const;
  const CharacterRig2D *RigOf(std::string_view definition) const; // el rig de su representación 2D
  const CharacterClip2D *FindClip(std::string_view id) const;
  const CharacterClip2D *ClipOf(const CharacterRig2D &rig, std::string_view action) const;
  const CharacterPart2D *FindArt(std::string_view part) const; // por la referencia de la pieza, también "alias:id"
  const std::vector<CharacterMigrationStep> &Migrations() const { return migrations_; }

  // La autorada si todo el conjunto la cubre; si no, la primera alternativa apta, para que todo comparta geometría (04 §4).
  // Con una pista, solo cuentan los fragmentos de sus capas: cada pista resuelve su vista con su propia acción (04 §17).
  std::optional<CharacterViewSource> ResolveView(const CharacterRig2D &rig, std::string_view action, CharacterView requested,
                                                 std::span<const CharacterEquipped2D> equipped, const CharacterTrack2D *track = nullptr) const;

  // Una pieza cubre una alternativa: arte para la vista de origen o, si se refleja, arte propio de la pedida o permiso de espejo.
  // Hace falta arte en las capas que dibuja la vista o alguna postura; con una pista, solo en las suyas.
  static bool Covers(const CharacterRig2D &rig, const CharacterClip2D &clip, const CharacterEquipped2D &part, std::string_view action,
                     CharacterView requested, CharacterView from, bool mirror, const CharacterTrack2D *track = nullptr);

private:
  CharacterCatalog2D() = default;

  friend class CharacterCatalogLoader;

  CharacterCatalogReference reference_;
  std::optional<CharacterModel> model_; // siempre presente en un catálogo cargado
  bool shared_ = false;
  std::vector<CharacterPage2D> pages_;
  std::vector<CharacterRig2D> rigs_;
  std::vector<CharacterClip2D> clips_;
  std::map<std::string, CharacterPart2D, std::less<>> art_; // referencia de la pieza -> su arte 2D
  std::vector<CharacterMigrationStep> migrations_;
};
