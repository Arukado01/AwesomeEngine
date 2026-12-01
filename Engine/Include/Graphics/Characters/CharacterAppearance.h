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

// Núcleo lógico del Character System, sin SFML.

// Un problema al leer o validar.
struct CharacterProblem {
  std::string code; // causa estable en inglés, por ejemplo "incompatible-part"
  std::string catalog; // catálogo con su versión
  std::string file; // archivo de origen
  std::string field; // campo con el problema, por ejemplo "slots.torso.partId"
  std::string id; // ID afectado
  std::string detail; // explicación en inglés, con la combinación que falla
};
using CharacterProblems = std::vector<CharacterProblem>;

std::string DescribeCharacterProblem(const CharacterProblem &problem); // una línea legible para el registro o la consola

// Reglas de los IDs.
namespace CharacterIds {
  inline constexpr std::size_t MAX_LENGTH = 64; // largo máximo de un ID

  bool IsLocal(std::string_view id); // ID dentro de su catálogo, como "linen01"
  bool IsReference(std::string_view reference); // ID local o importado
  std::string_view Alias(std::string_view reference); // alias de una referencia
  std::string_view Local(std::string_view reference); // el ID sin su alias
  bool IsVersion(std::string_view version); // versión exacta de tres números, como "1.0.0"
  bool IsRepresentation(std::string_view kind); // tipo de representación, como "2d"
} // namespace CharacterIds

// Color de un canal, en "#RRGGBBAA".
struct CharacterColor {
  std::uint8_t r = 255;
  std::uint8_t g = 255;
  std::uint8_t b = 255;
  std::uint8_t a = 255;

  static std::optional<CharacterColor> Parse(std::string_view text); // admite dígitos en mayúsculas o minúsculas
  std::string ToString() const; // en mayúsculas
  auto operator<=>(const CharacterColor &) const = default;
};

// Un slot de una definición.
struct CharacterSlot {
  std::string id; // por ejemplo "torso" o "tool.right"
  bool required = false; // un slot obligatorio nunca queda vacío
  std::string fallback; // pieza de reserva de un slot obligatorio
  std::vector<std::string> accepts; // piezas admitidas
};

// Familia y slots de un tipo de personaje.
struct CharacterDefinition {
  std::string id; // definitionId
  std::string family; // familia del personaje
  std::vector<CharacterSlot> slots; // en el orden declarado
  std::map<std::string, std::string> representations; // representaciones y sus perfiles

  const CharacterSlot *FindSlot(std::string_view slot) const; // nullptr si la definición no tiene ese slot
};

// Una pieza intercambiable.
struct CharacterPart {
  std::string id; // ID de la pieza
  std::string slot; // slot que ocupa
  std::vector<std::string> families; // familias que la admiten
  std::vector<std::string> variants; // variantes, la primera por defecto
  std::vector<std::string> channels; // canales tintables, cada uno con su color en la apariencia
  bool visibilityEditable = false; // la apariencia puede ocultarla
  std::vector<std::string> excludes; // piezas con las que no puede llevarse a la vez
  std::vector<std::string> representations; // tipos de representación con arte publicado, como "2d"

  bool HasVariant(std::string_view variant) const;
  bool HasChannel(std::string_view channel) const;
};

// Lee los registros del catálogo.
std::optional<CharacterDefinition> ReadCharacterDefinition(const nlohmann::json &json, const std::string &file,
                                                           CharacterProblems &problems);
std::optional<CharacterPart> ReadCharacterPart(const nlohmann::json &json, const std::string &file, CharacterProblems &problems);

// Lo elegido en un slot.
struct CharacterSelection {
  std::string part; // partId
  std::string variant; // variantId
  std::map<std::string, CharacterColor> colors; // canal de la pieza y su color
  bool visible = true;

  bool operator==(const CharacterSelection &) const = default;
};

// Documento de apariencia v1.
struct CharacterAppearance {
  static constexpr int SCHEMA_VERSION = 1; // versión del formato del documento, no del arte

  std::string catalogId;
  std::string catalogVersion; // versión exacta del catálogo con el que se validó
  std::string definition; // definitionId
  std::map<std::string, CharacterSelection> slots; // un slot opcional sin pieza no aparece

  bool operator==(const CharacterAppearance &) const = default;

  nlohmann::json ToJson() const; // mismas claves, mismos bytes
  std::string ToText() const; // JSON con sangría de dos espacios
  // Lee una apariencia y rechaza lo desconocido.
  static std::optional<CharacterAppearance> FromJson(const nlohmann::json &json, const std::string &file,
                                                     CharacterProblems &problems);
};

// Un slot resuelto para el adaptador.
struct CharacterResolvedSlot {
  const CharacterSlot *slot = nullptr; // vive en el modelo que resolvió
  const CharacterPart *part = nullptr; // vive en el modelo que resolvió
  const CharacterSelection *selection = nullptr; // vive en la apariencia resuelta
};

// Definiciones y piezas de una versión de catálogo.
class CharacterModel {
public:
  // Crea el modelo y comprueba su catálogo.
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

  // Apariencia inicial de una definición.
  std::optional<CharacterAppearance> DefaultAppearance(std::string_view definition, CharacterProblems &problems) const;

  // Valida una copia normalizada de la apariencia.
  std::optional<CharacterAppearance> Validate(const CharacterAppearance &appearance, CharacterProblems &problems) const;

  // Slots ocupados en el orden de la definición.
  std::vector<CharacterResolvedSlot> Resolve(const CharacterAppearance &validated) const;

  // Comprueba que hay arte de cada pieza en esa representación.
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

// Paso de migración entre dos versiones.
struct CharacterMigrationStep {
  std::string catalogId;
  std::string from; // versión de origen exacta
  std::string to; // versión de destino exacta
  std::map<std::string, std::string> definitions; // alias de definición, de la anterior a la nueva
  std::map<std::string, std::string> slots; // alias de slot
  std::map<std::string, std::string> parts; // alias de pieza
  std::map<std::string, std::map<std::string, std::string>> variants; // variantes renombradas por pieza
  std::map<std::string, std::string> reasons; // motivo de cada alias, por ID anterior
  std::string file; // archivo del que se leyó, para los diagnósticos
};

std::optional<CharacterMigrationStep> ReadCharacterMigration(const nlohmann::json &json, const std::string &file,
                                                             CharacterProblems &problems);

// Un valor que cambia al migrar.
struct CharacterMigrationChange {
  std::string kind; // "definition", "slot", "part", "variant" o "version"
  std::string slot; // slot afectado
  std::string before;
  std::string after;
  std::string reason; // motivo del paso
};

struct CharacterMigrationReport {
  std::string fromVersion;
  std::string toVersion;
  std::vector<std::string> steps; // "origen->destino" de cada paso aplicado, en orden
  std::vector<CharacterMigrationChange> changes;
};

// Migra una copia hasta la versión del modelo.
std::optional<CharacterAppearance> MigrateCharacterAppearance(const CharacterAppearance &appearance,
                                                              const std::vector<CharacterMigrationStep> &steps,
                                                              const CharacterModel &target, CharacterMigrationReport &report,
                                                              CharacterProblems &problems);
