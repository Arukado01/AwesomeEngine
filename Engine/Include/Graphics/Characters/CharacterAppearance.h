#pragma once
#include <nlohmann/json.hpp>

#include <compare>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Núcleo lógico del Character System (Docs 04 §3): IDs y valores portables, sin texturas, coordenadas ni SFML.

// Un problema al leer o validar; significa lo mismo en la herramienta de autoría y en el juego.
struct CharacterProblem {
  std::string code; // causa estable en inglés, por ejemplo "incompatible-part"
  std::string catalog; // "catalogId@versión" implicado; vacío si no hay catálogo
  std::string file; // archivo leído; vacío si el valor no salió de un archivo
  std::string field; // campo con el problema, por ejemplo "slots.torso.partId"
  std::string id; // ID implicado: pieza, slot, definición, versión...
  std::string detail; // explicación en inglés, con la combinación que falla
};
using CharacterProblems = std::vector<CharacterProblem>;

std::string DescribeCharacterProblem(const CharacterProblem &problem); // una línea legible para el registro o la consola

// Reglas de nombres de 04 §3.2: minúsculas ASCII, dígitos, '.', '_' y '-', empezando por letra.
namespace CharacterIds {
  inline constexpr std::size_t MAX_LENGTH = 64; // un ID más largo se rechaza: los tamaños están acotados

  bool IsLocal(std::string_view id); // ID dentro de su catálogo, como "linen01"
  bool IsReference(std::string_view reference); // un ID local o "alias:id" de un catálogo importado
  std::string_view Alias(std::string_view reference); // el alias de "alias:id"; vacío si es local
  std::string_view Local(std::string_view reference); // el ID sin su alias
  bool IsVersion(std::string_view version); // versión exacta de tres números, como "1.0.0"
  bool IsRepresentation(std::string_view kind); // tipo de representación, como "2d" o "3d": minúsculas y dígitos
} // namespace CharacterIds

// Color de un canal tintable; se escribe "#RRGGBBAA".
struct CharacterColor {
  std::uint8_t r = 255;
  std::uint8_t g = 255;
  std::uint8_t b = 255;
  std::uint8_t a = 255;

  static std::optional<CharacterColor> Parse(std::string_view text); // admite dígitos en mayúsculas o minúsculas
  std::string ToString() const; // siempre en mayúsculas: la misma apariencia da los mismos bytes
  auto operator<=>(const CharacterColor &) const = default;
};

// Un slot de una definición: qué piezas admite y cuál ocupa su lugar si es obligatorio.
struct CharacterSlot {
  std::string id; // por ejemplo "torso" o "tool.right"
  bool required = false; // un slot obligatorio nunca queda vacío
  std::string fallback; // pieza de reserva de un slot obligatorio; vacío en uno opcional
  std::vector<std::string> accepts; // piezas admitidas, como "linen01" o "common:hat01"
};

// Familia y slots de un tipo de personaje; el juego sigue siendo dueño de su identidad y su inventario.
struct CharacterDefinition {
  std::string id; // definitionId
  std::string family; // familyId: las piezas declaran qué familias admiten
  std::vector<CharacterSlot> slots; // en el orden declarado
  std::map<std::string, std::string> representations; // tipo de representación ("2d") e ID de su perfil (el rig)

  const CharacterSlot *FindSlot(std::string_view slot) const; // nullptr si la definición no tiene ese slot
};

// Una pieza intercambiable; su arte vive en cada representación y aquí solo consta que existe.
struct CharacterPart {
  std::string id; // partId, o "alias:id" si viene de un catálogo importado
  std::string slot; // slot que ocupa
  std::vector<std::string> families; // familias que la admiten
  std::vector<std::string> variants; // variantIds; la primera es la de por defecto
  std::vector<std::string> channels; // canales tintables, cada uno con su color en la apariencia
  bool visibilityEditable = false; // la apariencia puede ocultarla
  std::vector<std::string> excludes; // piezas con las que no puede llevarse a la vez
  std::vector<std::string> representations; // tipos de representación con arte publicado, como "2d"

  bool HasVariant(std::string_view variant) const;
  bool HasChannel(std::string_view channel) const;
};

// Lectura de los registros del catálogo; los campos de cada representación los lee su adaptador.
std::optional<CharacterDefinition> ReadCharacterDefinition(const nlohmann::json &json, const std::string &file,
                                                           CharacterProblems &problems);
std::optional<CharacterPart> ReadCharacterPart(const nlohmann::json &json, const std::string &file, CharacterProblems &problems);

// Lo elegido en un slot: valores lógicos, sin coordenadas de atlas ni capas pintadas.
struct CharacterSelection {
  std::string part; // partId
  std::string variant; // variantId
  std::map<std::string, CharacterColor> colors; // canal de la pieza y su color
  bool visible = true;

  bool operator==(const CharacterSelection &) const = default;
};

// Documento de apariencia v1 (04 §3.2): lo que se guarda y lo que reabre cualquier consumidor.
struct CharacterAppearance {
  static constexpr int SCHEMA_VERSION = 1; // versión del formato del documento, no del arte

  std::string catalogId;
  std::string catalogVersion; // versión exacta del catálogo con el que se validó
  std::string definition; // definitionId
  std::map<std::string, CharacterSelection> slots; // un slot opcional sin pieza no aparece

  bool operator==(const CharacterAppearance &) const = default;

  nlohmann::json ToJson() const; // claves ordenadas: la misma apariencia da siempre los mismos bytes
  std::string ToText() const; // el JSON con sangría de dos espacios y salto de línea final
  // Rechaza campos desconocidos, tipos inesperados y un esquema que no sea el 1; no comprueba el catálogo.
  static std::optional<CharacterAppearance> FromJson(const nlohmann::json &json, const std::string &file,
                                                     CharacterProblems &problems);
};

// Lo que un adaptador de representación recibe de una apariencia validada, slot a slot.
struct CharacterResolvedSlot {
  const CharacterSlot *slot = nullptr; // vive en el modelo que resolvió
  const CharacterPart *part = nullptr; // vive en el modelo que resolvió
  const CharacterSelection *selection = nullptr; // vive en la apariencia resuelta
};

// Definiciones y piezas de una versión exacta de catálogo, con sus importaciones ya resueltas.
class CharacterModel {
public:
  // Comprueba IDs, slots, piezas de reserva, compatibilidades y exclusiones; vacío si algo falla.
  static std::optional<CharacterModel> Create(std::string catalogId, std::string catalogVersion,
                                              std::vector<CharacterDefinition> definitions, std::vector<CharacterPart> parts,
                                              CharacterProblems &problems);

  const std::string &CatalogId() const { return catalogId_; }
  const std::string &CatalogVersion() const { return catalogVersion_; }
  std::string Identity() const { return catalogId_ + "@" + catalogVersion_; } // como aparece en los diagnósticos
  const std::vector<CharacterDefinition> &Definitions() const { return definitions_; }
  const std::vector<CharacterPart> &Parts() const { return parts_; }
  const CharacterDefinition *FindDefinition(std::string_view id) const;
  const CharacterPart *FindPart(std::string_view reference) const;

  // Apariencia inicial: cada slot obligatorio con su reserva, la primera variante, canales en blanco y visible.
  std::optional<CharacterAppearance> DefaultAppearance(std::string_view definition, CharacterProblems &problems) const;

  // Devuelve una copia normalizada (reservas y canales materializados) o vacío con los problemas; la entrada no cambia.
  std::optional<CharacterAppearance> Validate(const CharacterAppearance &appearance, CharacterProblems &problems) const;

  // Los slots ocupados de una apariencia ya validada, en el orden de su definición.
  std::vector<CharacterResolvedSlot> Resolve(const CharacterAppearance &validated) const;

  // Cada pieza que admite la definición tiene arte en esa representación; si no, un problema por pieza.
  bool Covers(std::string_view definition, std::string_view representation, CharacterProblems &problems) const;

private:
  CharacterModel() = default;

  std::string catalogId_;
  std::string catalogVersion_;
  std::vector<CharacterDefinition> definitions_;
  std::vector<CharacterPart> parts_;
  std::map<std::string, std::size_t, std::less<>> definitionIndex_; // definitionId -> posición en definitions_
  std::map<std::string, std::size_t, std::less<>> partIndex_; // referencia de la pieza -> posición en parts_
};

// Un paso de migración dirigido por el catálogo entre dos versiones exactas (04 §6.3).
struct CharacterMigrationStep {
  std::string catalogId;
  std::string from; // versión de origen exacta
  std::string to; // versión de destino exacta
  std::map<std::string, std::string> definitions; // alias de definición: anterior -> nueva
  std::map<std::string, std::string> slots; // alias de slot
  std::map<std::string, std::string> parts; // alias de pieza
  std::map<std::string, std::map<std::string, std::string>> variants; // por pieza (ya renombrada): variante anterior -> nueva
  std::map<std::string, std::string> reasons; // motivo de cada alias, por ID anterior
  std::string file; // archivo del que se leyó, para los diagnósticos
};

std::optional<CharacterMigrationStep> ReadCharacterMigration(const nlohmann::json &json, const std::string &file,
                                                             CharacterProblems &problems);

// Un valor que la migración cambia, para enseñar el original y el propuesto antes de aceptar.
struct CharacterMigrationChange {
  std::string kind; // "definition", "slot", "part", "variant" o "version"
  std::string slot; // slot afectado (el de destino); vacío para la definición y la versión
  std::string before;
  std::string after;
  std::string reason; // el motivo declarado en el paso; vacío si no hay
};

struct CharacterMigrationReport {
  std::string fromVersion;
  std::string toVersion;
  std::vector<std::string> steps; // "origen->destino" de cada paso aplicado, en orden
  std::vector<CharacterMigrationChange> changes;
};

// Migra una copia por la única ruta de pasos hasta la versión del modelo y la valida; si no, vacío y la entrada intacta.
std::optional<CharacterAppearance> MigrateCharacterAppearance(const CharacterAppearance &appearance,
                                                              const std::vector<CharacterMigrationStep> &steps,
                                                              const CharacterModel &target, CharacterMigrationReport &report,
                                                              CharacterProblems &problems);
