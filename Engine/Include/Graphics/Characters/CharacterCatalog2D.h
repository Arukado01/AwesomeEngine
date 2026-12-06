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
#include <utility>
#include <vector>

// Adaptador 2D del Character System.

// Las ocho vistas, desde N en sentido horario.
enum class CharacterView : std::uint8_t { N, NE, E, SE, S, SW, W, NW };
inline constexpr std::size_t CHARACTER_VIEW_COUNT = 8;

// Regiones máximas de una pieza.
inline constexpr std::size_t CHARACTER_MAX_REGIONS = 16384;
inline constexpr std::size_t CHARACTER_MAX_TRACKS = 8; // pistas de un rig

std::string_view CharacterViewName(CharacterView view); // "N", "NE", ..., "NW"
std::optional<CharacterView> ParseCharacterView(std::string_view name); // vacío si no es una de las ocho
CharacterView MirrorCharacterView(CharacterView view); // cambia el este por el oeste

// Punto o tamaño en píxeles.
struct CharacterPoint {
  int x = 0;
  int y = 0;
  bool operator==(const CharacterPoint &) const = default;
};

// Rectángulo de una página.
struct CharacterRect {
  int left = 0;
  int top = 0;
  int width = 0;
  int height = 0;
  bool operator==(const CharacterRect &) const = default;
};

// Página del atlas.
struct CharacterPage2D {
  std::string id; // pageId en su catálogo
  std::string catalog; // "catalogId@versión" del catálogo que la publica
  std::string texture; // textura dentro de la carpeta de su versión
  CharacterPoint size; // ancho y alto declarados, comprobados en el PNG
  std::string sha256; // huella de los bytes del archivo, comprobada al cargar
};

// Región de una página con su pivote.
struct CharacterRegion2D {
  std::string id; // ID estable de la región dentro de su pieza
  std::size_t page = 0; // índice en CharacterCatalog2D::Pages
  CharacterRect rect;
  CharacterPoint pivot;
  std::vector<std::pair<std::string, CharacterPoint>> ends; // uniones con los sockets del rig
};

inline constexpr int CHARACTER_UNION_TOLERANCE = 1; // píxeles que una unión puede separarse en cada eje

// Trozo de una pieza unido a un socket.
struct CharacterFragment2D {
  std::string id; // fragmentId, único en su pieza
  std::string layer; // capa del rig donde se dibuja
  std::string socket; // socket del rig donde va su pivote
  std::string channel; // canal tintable
  std::vector<std::string> variants; // variantes que lo llevan, todas si está vacío
  std::map<std::string, std::array<std::vector<std::size_t>, CHARACTER_VIEW_COUNT>, std::less<>> poses; // acción y vista -> región de cada cuadro

  bool AppliesTo(std::string_view variant) const;
  const std::vector<std::size_t> *Frames(std::string_view action, CharacterView view) const; // nullptr si no tiene arte para esa vista
};

// El arte 2D de una pieza.
struct CharacterPart2D {
  bool mirror = false; // se puede reflejar
  std::vector<std::string> hides; // capas que tapa
  std::vector<CharacterRegion2D> regions;
  std::vector<CharacterFragment2D> fragments;
  std::string projection; // proyección del dibujo, vacío para cualquiera
};

// Socket del rig y su padre.
struct CharacterSocket2D {
  std::string id;
  std::string parent; // vacío en una raíz
};

// Alternativa para una vista sin pose.
struct CharacterFallback2D {
  CharacterView view = CharacterView::S; // vista pedida
  CharacterView from = CharacterView::S; // vista autorada de la que sale
  bool mirror = false; // refleja el dibujo, los sockets y la pose completa
  std::vector<std::string> actions; // acciones a las que se aplica, todas si está vacío
};

using CharacterPoseFrames2D = std::vector<std::vector<CharacterPoint>>; // posición de cada socket por cuadro

// Pista del rig con su propia acción y reloj.
struct CharacterTrack2D {
  std::string id; // ID de la pista
  std::vector<std::string> layers; // capas que dibuja
  std::vector<std::string> actions; // acciones que admite, todas si está vacío
  std::string anchorTrack; // pista a la que se une, vacío para los pies
  std::string anchorSocket; // socket que coincide en las dos pistas, como la pelvis

  bool Admits(std::string_view action) const;
  bool Draws(std::string_view layer) const;
};

// Orden de capas de una postura.
struct CharacterPosture2D {
  std::string track; // pista cuya acción decide
  std::vector<std::string> actions; // acciones de esa pista que lo activan, como tumbarse
  std::array<std::optional<std::vector<std::string>>, CHARACTER_VIEW_COUNT> order; // orden de capas por vista

  const std::vector<std::string> *Order(CharacterView requested, CharacterView from) const; // orden de capas de la vista, o nullptr
};

// Articulación con su rango de ángulo.
struct CharacterJoint2D {
  std::string socket; // la articulación, como "knee.left"
  std::string from; // hueso que llega
  std::string to; // hueso que sale
  std::string track; // pista que la comprueba, todas si está vacío
  std::array<std::optional<std::array<double, 2>>, CHARACTER_VIEW_COUNT> limits; // rango en grados por vista

  const std::array<double, 2> *Range(CharacterView view) const; // nullptr si esa vista no tiene rango
};

// Ángulo de una articulación, de -180 a 180 grados.
std::optional<double> CharacterJointBend(CharacterPoint from, CharacterPoint joint, CharacterPoint to);

// Largo de un hueso, con su rango por vista.
struct CharacterBone2D {
  std::string socket; // socket del extremo del hueso
  std::string track; // pista que lo comprueba, todas si está vacío
  std::array<std::optional<std::array<double, 2>>, CHARACTER_VIEW_COUNT> lengths; // rango en píxeles por vista

  const std::array<double, 2> *Range(CharacterView view) const; // nullptr si esa vista no tiene rango
};

inline constexpr int CHARACTER_SUPPORT_TOLERANCE = 1; // holgura de un apoyo en píxeles

// Socket que apoya al personaje unos cuadros.
struct CharacterSupport2D {
  std::string socket;
  int from = 0; // primer cuadro del apoyo
  int to = 0; // último cuadro del apoyo

  bool operator==(const CharacterSupport2D &) const = default;
};

// Movimiento de una acción.
struct CharacterMotion2D {
  std::array<std::optional<std::array<double, 2>>, CHARACTER_VIEW_COUNT> advance; // avance por ciclo en cada vista
  std::vector<CharacterSupport2D> support; // en el orden declarado
  std::optional<std::array<double, 2>> silhouette; // cambio máximo de ancho y alto

  bool operator==(const CharacterMotion2D &) const = default;
};

// Esqueleto 2D de una familia.
struct CharacterRig2D {
  std::string id; // rigId
  int revision = 1;
  std::string projection; // "topdown", "isometric" o "side-scroller"
  int scale = 1; // escala de autoría
  CharacterPoint canvas; // ancho y alto del lienzo común de las poses
  CharacterPoint root; // los pies, en el lienzo
  int directions = 4; // salidas del selector
  float hysteresis = 0; // grados de histéresis del selector, menos de medio paso
  std::vector<CharacterSocket2D> sockets;
  std::vector<std::string> layers; // capas en las que pintan las piezas
  std::array<std::optional<std::vector<std::string>>, CHARACTER_VIEW_COUNT> order; // orden de capas por vista
  std::map<std::string, std::string, std::less<>> actions; // acción -> clipId
  std::map<std::string, std::array<CharacterPoseFrames2D, CHARACTER_VIEW_COUNT>, std::less<>> poses; // cuadros por acción y vista
  std::vector<CharacterFallback2D> fallbacks; // en el orden declarado
  std::vector<CharacterTrack2D> tracks; // pistas, la primera es la principal
  std::vector<CharacterPosture2D> postures; // posturas, manda la primera que encaja
  std::vector<CharacterJoint2D> joints; // articulaciones con su rango por vista, comprobadas en cada cuadro
  std::vector<CharacterBone2D> bones; // largo de cada hueso por vista, comprobado en cada cuadro
  std::map<std::string, CharacterMotion2D, std::less<>> motion; // movimiento de cada acción
  std::string templateId; // plantilla de origen

  std::optional<std::size_t> SocketIndex(std::string_view socket) const;
  std::optional<std::size_t> TrackIndex(std::string_view track) const;
  std::optional<std::size_t> TrackOfLayer(std::string_view layer) const; // la pista que dibuja esa capa
  const CharacterPoseFrames2D *Pose(std::string_view action, CharacterView view) const; // nullptr si esa vista no está autorada
  std::vector<CharacterView> Outputs() const; // vistas del selector
  const std::vector<std::string> *Order(CharacterView requested, CharacterView from) const; // orden de la vista pedida o de la autorada
  const CharacterMotion2D *Motion(std::string_view action) const; // nullptr si la acción no declara su movimiento
  // Lo que avanza el personaje en un ciclo.
  std::array<double, 2> Advance(std::string_view action, CharacterView from, bool mirror) const;
};

// Un archivo del que sale una plantilla, con su huella.
struct CharacterSource2D {
  std::string path; // ruta tal como la anotó quien hizo la plantilla
  std::string sha256; // huella de sus bytes en 64 dígitos hexadecimales en minúsculas
};

// Plantilla de rig reutilizable.
struct CharacterRigTemplate2D {
  CharacterRig2D rig; // su rigId es el templateId
  std::vector<CharacterSource2D> sources; // origen del arte
};

// Marca de un clip.
struct CharacterMark2D {
  int frame = 0;
  std::string id;

  bool operator==(const CharacterMark2D &) const = default;
};

// Un clip de frecuencia uniforme con sus marcas.
struct CharacterClip2D {
  std::string id; // clipId
  int frames = 1;
  float fps = 1;
  bool loop = true; // en bucle o una vez
  bool mirror = true; // admite vistas reflejadas
  std::vector<std::string> entryMarks; // al empezar la acción, una vez
  std::vector<CharacterMark2D> marks; // al cruzar su cuadro
  std::string templateId; // plantilla de clip de origen
  std::string templateVersion; // "catalogId@versión" del catálogo que la publicaba cuando se derivó

  bool operator==(const CharacterClip2D &) const = default;
};

// Plantilla de movimiento para personajes compatibles.
struct CharacterClipTemplate2D {
  CharacterClip2D clip; // su clipId es el templateId
  int rigRevision = 1; // revisión de rig de los personajes que pueden derivarla
  int scale = 1; // escala de autoría de sus poses
  CharacterPoint canvas; // el lienzo en el que están medidas
  CharacterPoint root; // los pies, en ese lienzo
  std::vector<std::string> sockets; // sockets que coloca
  std::array<CharacterPoseFrames2D, CHARACTER_VIEW_COUNT> poses; // posición de cada socket por vista y cuadro
  CharacterMotion2D motion; // su avance, sus apoyos y su silueta, si los declara
  std::vector<CharacterSource2D> sources; // origen del arte
};

// Referencia exacta a un catálogo.
struct CharacterCatalogReference {
  std::string catalogId;
  std::string catalogVersion;
  std::string manifest; // relativo a Content/
};

// Vista autorada de la que sale la pedida.
struct CharacterViewSource {
  CharacterView requested = CharacterView::S;
  CharacterView from = CharacterView::S; // vista autorada cuya geometría se usa
  bool mirror = false; // reflejada

  bool Authored() const { return !mirror && from == requested; }
};

// Pieza equipada con su variante.
struct CharacterEquipped2D {
  const CharacterPart2D *art = nullptr;
  std::string_view variant;
};

// Catálogo inmutable de una versión exacta.
class CharacterCatalog2D {
public:
  // Carga y valida un catálogo entero.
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
  const std::vector<CharacterRigTemplate2D> &RigTemplates() const { return rigTemplates_; }
  const CharacterRigTemplate2D *FindRigTemplate(std::string_view id) const; // nullptr si el catálogo no publica esa plantilla
  const std::vector<CharacterClipTemplate2D> &ClipTemplates() const { return clipTemplates_; }
  const CharacterClipTemplate2D *FindClipTemplate(std::string_view id) const; // nullptr si el catálogo no publica esa plantilla
  const CharacterClip2D *FindClip(std::string_view id) const;
  const CharacterClip2D *ClipOf(const CharacterRig2D &rig, std::string_view action) const;
  const CharacterPart2D *FindArt(std::string_view part) const; // busca el arte de una pieza
  const std::vector<CharacterMigrationStep> &Migrations() const { return migrations_; }

  // Vista que usa todo el conjunto equipado.
  std::optional<CharacterViewSource> ResolveView(const CharacterRig2D &rig, std::string_view action, CharacterView requested,
                                                 std::span<const CharacterEquipped2D> equipped, const CharacterTrack2D *track = nullptr) const;

  // Comprueba que una pieza cubre una alternativa.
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
  std::vector<CharacterRigTemplate2D> rigTemplates_;
  std::vector<CharacterClipTemplate2D> clipTemplates_;
  std::vector<CharacterClip2D> clips_;
  std::map<std::string, CharacterPart2D, std::less<>> art_; // referencia de la pieza -> su arte 2D
  std::vector<CharacterMigrationStep> migrations_;
};
