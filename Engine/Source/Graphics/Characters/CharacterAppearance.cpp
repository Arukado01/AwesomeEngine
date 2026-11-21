#include "Graphics/Characters/CharacterAppearance.h"

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <set>
#include <utility>

namespace {
  using Json = nlohmann::json;

  constexpr std::size_t MAX_SLOTS = 64; // slots de una definición
  constexpr std::size_t MAX_LIST = 1024; // elementos de una lista de IDs
  constexpr std::size_t MAX_CHANNELS = 16; // canales tintables de una pieza
  constexpr std::size_t MAX_VERSION_LENGTH = 32; // "1.0.0" y similares; más largo es un error de datos

  void Report(CharacterProblems &problems, std::string code, std::string catalog, std::string file, std::string field,
              std::string id, std::string detail) {
    problems.push_back({std::move(code), std::move(catalog), std::move(file), std::move(field), std::move(id), std::move(detail)});
  }

  std::string Join(const std::string &prefix, std::string_view key) {
    return prefix.empty() ? std::string(key) : prefix + "." + std::string(key);
  }

  std::string Index(const std::string &field, std::size_t index) { return field + "[" + std::to_string(index) + "]"; }

  bool Contains(const std::vector<std::string> &list, std::string_view value) { return std::ranges::find(list, value) != list.end(); }

  // Una clave que v1 no conoce es un error de escritura: no debe pasar callada con un valor por defecto.
  void RejectUnknown(const Json &json, std::initializer_list<std::string_view> known, const std::string &file,
                     const std::string &prefix, CharacterProblems &problems) {
    for (const auto &item : json.items()) {
      if (std::ranges::find(known, std::string_view(item.key())) == known.end()) {
        Report(problems, "unknown-field", "", file, Join(prefix, item.key()), "", "is not a field of this record");
      }
    }
  }

  const Json *Field(const Json &object, std::string_view key, bool required, const std::string &file, const std::string &prefix,
                    CharacterProblems &problems) {
    const auto found = object.find(std::string(key));
    if (found == object.end()) {
      if (required) {
        Report(problems, "missing-field", "", file, Join(prefix, key), "", "is required");
      }
      return nullptr;
    }
    return &*found;
  }

  std::optional<std::string> ReadString(const Json &object, std::string_view key, bool required, const std::string &file,
                                        const std::string &prefix, CharacterProblems &problems) {
    const Json *value = Field(object, key, required, file, prefix, problems);
    if (!value) {
      return std::nullopt;
    }
    if (!value->is_string()) {
      Report(problems, "invalid-type", "", file, Join(prefix, key), "", "must be a string");
      return std::nullopt;
    }
    return value->get<std::string>();
  }

  // Un ID local, o con reference también "alias:id"; el texto del error explica la regla.
  std::optional<std::string> ReadId(const Json &object, std::string_view key, bool required, bool reference, const std::string &file,
                                    const std::string &prefix, CharacterProblems &problems) {
    std::optional<std::string> text = ReadString(object, key, required, file, prefix, problems);
    if (text && !(reference ? CharacterIds::IsReference(*text) : CharacterIds::IsLocal(*text))) {
      Report(problems, "invalid-id", "", file, Join(prefix, key), *text,
             reference ? "must be an ID or alias:id with lowercase ASCII letters, digits, '.', '_' or '-'"
                       : "must use lowercase ASCII letters, digits, '.', '_' or '-', start with a letter and have at most 64 characters");
      return std::nullopt;
    }
    return text;
  }

  std::optional<bool> ReadBool(const Json &object, std::string_view key, bool required, const std::string &file,
                               const std::string &prefix, CharacterProblems &problems) {
    const Json *value = Field(object, key, required, file, prefix, problems);
    if (!value) {
      return std::nullopt;
    }
    if (!value->is_boolean()) {
      Report(problems, "invalid-type", "", file, Join(prefix, key), "", "must be true or false");
      return std::nullopt;
    }
    return value->get<bool>();
  }

  // Lista de IDs sin repetidos; una lista opcional ausente queda vacía.
  std::optional<std::vector<std::string>> ReadIds(const Json &object, std::string_view key, bool required, bool reference,
                                                  std::size_t limit, const std::string &file, const std::string &prefix,
                                                  CharacterProblems &problems) {
    const Json *value = Field(object, key, required, file, prefix, problems);
    if (!value) {
      return required ? std::nullopt : std::optional(std::vector<std::string>{});
    }
    const std::string field = Join(prefix, key);
    if (!value->is_array()) {
      Report(problems, "invalid-type", "", file, field, "", "must be a list of IDs");
      return std::nullopt;
    }
    if (value->size() > limit) {
      Report(problems, "too-many", "", file, field, "", "has more than " + std::to_string(limit) + " entries");
      return std::nullopt;
    }
    std::vector<std::string> ids;
    bool valid = true;
    for (std::size_t i = 0; i < value->size(); ++i) {
      const Json &item = (*value)[i];
      const bool good = item.is_string() && (reference ? CharacterIds::IsReference(item.get_ref<const std::string &>())
                                                       : CharacterIds::IsLocal(item.get_ref<const std::string &>()));
      if (!good) {
        Report(problems, "invalid-id", "", file, Index(field, i), item.is_string() ? item.get<std::string>() : "",
               "must be an ID with lowercase ASCII letters, digits, '.', '_' or '-'");
        valid = false;
      } else if (Contains(ids, item.get_ref<const std::string &>())) {
        Report(problems, "duplicate-id", "", file, Index(field, i), item.get<std::string>(), "appears twice in the list");
        valid = false;
      } else {
        ids.push_back(item.get<std::string>());
      }
    }
    return valid ? std::optional(std::move(ids)) : std::nullopt;
  }

  // Mapa de alias "anterior -> nuevo" de un paso de migración.
  std::map<std::string, std::string> ReadAliases(const Json &object, std::string_view key, bool reference, const std::string &file,
                                                 const std::string &prefix, CharacterProblems &problems) {
    std::map<std::string, std::string> aliases;
    const Json *value = Field(object, key, false, file, prefix, problems);
    if (!value) {
      return aliases;
    }
    if (!value->is_object()) {
      Report(problems, "invalid-type", "", file, Join(prefix, key), "", "must map each previous ID to its new ID");
      return aliases;
    }
    const auto valid = [reference](std::string_view id) { return reference ? CharacterIds::IsReference(id) : CharacterIds::IsLocal(id); };
    for (const auto &item : value->items()) {
      const std::string field = Join(Join(prefix, key), item.key());
      if (!valid(item.key()) || !item.value().is_string() || !valid(item.value().get_ref<const std::string &>())) {
        Report(problems, "invalid-id", "", file, field, item.key(), "must map a valid ID to a valid ID");
      } else {
        aliases.emplace(item.key(), item.value().get<std::string>());
      }
    }
    return aliases;
  }

  CharacterSelection DefaultSelection(const CharacterPart &part) {
    CharacterSelection selection{part.id, part.variants.front(), {}, true};
    for (const std::string &channel : part.channels) {
      selection.colors.emplace(channel, CharacterColor{}); // blanco: el dibujo neutro, sin tinte
    }
    return selection;
  }
} // namespace

std::string DescribeCharacterProblem(const CharacterProblem &problem) {
  std::string text;
  const auto add = [&text](std::string_view part, std::string_view separator) {
    if (!part.empty()) {
      text.append(text.empty() ? "" : separator).append(part);
    }
  };
  add(problem.catalog, " ");
  add(problem.file, " ");
  add(problem.field, ": ");
  add(problem.detail, ": ");
  text += " [" + problem.code + (problem.id.empty() ? "" : ": " + problem.id) + "]";
  return text;
}

namespace CharacterIds {
  bool IsLocal(std::string_view id) {
    if (id.empty() || id.size() > MAX_LENGTH || id.front() < 'a' || id.front() > 'z') {
      return false;
    }
    return std::ranges::all_of(id, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-'; });
  }

  bool IsReference(std::string_view reference) {
    const std::size_t colon = reference.find(':');
    return colon == std::string_view::npos ? IsLocal(reference) : IsLocal(reference.substr(0, colon)) && IsLocal(reference.substr(colon + 1));
  }

  std::string_view Alias(std::string_view reference) {
    const std::size_t colon = reference.find(':');
    return colon == std::string_view::npos ? std::string_view() : reference.substr(0, colon);
  }

  std::string_view Local(std::string_view reference) {
    const std::size_t colon = reference.find(':');
    return colon == std::string_view::npos ? reference : reference.substr(colon + 1);
  }

  // La misma regla que ae-project aplica a characterCatalog.catalogVersion: tres grupos de dígitos.
  bool IsVersion(std::string_view version) {
    if (version.size() > MAX_VERSION_LENGTH) {
      return false;
    }
    int dots = 0;
    std::size_t digits = 0;
    for (const char c : version) {
      if (c >= '0' && c <= '9') {
        ++digits;
      } else if (c == '.' && digits > 0) {
        ++dots;
        digits = 0;
      } else {
        return false;
      }
    }
    return digits > 0 && dots == 2;
  }

  bool IsRepresentation(std::string_view kind) {
    return !kind.empty() && kind.size() <= 16 && std::ranges::all_of(kind, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); });
  }
} // namespace CharacterIds

std::optional<CharacterColor> CharacterColor::Parse(std::string_view text) {
  if (text.size() != 9 || text.front() != '#') {
    return std::nullopt;
  }
  const auto digit = [](char c) -> int {
    if (c >= '0' && c <= '9') {
      return c - '0';
    }
    if (c >= 'A' && c <= 'F') {
      return c - 'A' + 10;
    }
    if (c >= 'a' && c <= 'f') {
      return c - 'a' + 10;
    }
    return -1;
  };
  std::uint8_t channels[4] = {};
  for (std::size_t i = 0; i < 4; ++i) {
    const int high = digit(text[1 + i * 2]);
    const int low = digit(text[2 + i * 2]);
    if (high < 0 || low < 0) {
      return std::nullopt;
    }
    channels[i] = static_cast<std::uint8_t>(high * 16 + low);
  }
  return CharacterColor{channels[0], channels[1], channels[2], channels[3]};
}

std::string CharacterColor::ToString() const {
  static constexpr char HEX[] = "0123456789ABCDEF";
  std::string text = "#";
  for (const std::uint8_t value : {r, g, b, a}) {
    text += HEX[value >> 4];
    text += HEX[value & 0x0F];
  }
  return text;
}

const CharacterSlot *CharacterDefinition::FindSlot(std::string_view slot) const {
  const auto found = std::ranges::find(slots, slot, &CharacterSlot::id);
  return found == slots.end() ? nullptr : &*found;
}

bool CharacterPart::HasVariant(std::string_view variant) const { return Contains(variants, variant); }

bool CharacterPart::HasChannel(std::string_view channel) const { return Contains(channels, channel); }

std::optional<CharacterDefinition> ReadCharacterDefinition(const Json &json, const std::string &file, CharacterProblems &problems) {
  const std::size_t before = problems.size();
  if (!json.is_object()) {
    Report(problems, "invalid-type", "", file, "", "", "a definition must be a JSON object");
    return std::nullopt;
  }
  RejectUnknown(json, {"definitionId", "familyId", "slots", "representations"}, file, "", problems);
  CharacterDefinition definition;
  definition.id = ReadId(json, "definitionId", true, false, file, "", problems).value_or("");
  definition.family = ReadId(json, "familyId", true, false, file, "", problems).value_or("");
  if (const Json *slots = Field(json, "slots", true, file, "", problems)) {
    if (!slots->is_array() || slots->empty()) {
      Report(problems, "invalid-type", "", file, "slots", "", "must be a non-empty list of slots");
    } else if (slots->size() > MAX_SLOTS) {
      Report(problems, "too-many", "", file, "slots", "", "has more than " + std::to_string(MAX_SLOTS) + " slots");
    } else {
      for (std::size_t i = 0; i < slots->size(); ++i) {
        const Json &item = (*slots)[i];
        const std::string prefix = Index("slots", i);
        if (!item.is_object()) {
          Report(problems, "invalid-type", "", file, prefix, "", "must be an object with slot, required, fallback and accepts");
          continue;
        }
        RejectUnknown(item, {"slot", "required", "fallback", "accepts"}, file, prefix, problems);
        CharacterSlot slot;
        slot.id = ReadId(item, "slot", true, false, file, prefix, problems).value_or("");
        slot.required = ReadBool(item, "required", false, file, prefix, problems).value_or(false);
        slot.fallback = ReadId(item, "fallback", false, true, file, prefix, problems).value_or("");
        slot.accepts = ReadIds(item, "accepts", true, true, MAX_LIST, file, prefix, problems).value_or(std::vector<std::string>{});
        definition.slots.push_back(std::move(slot));
      }
    }
  }
  if (const Json *representations = Field(json, "representations", false, file, "", problems)) {
    if (!representations->is_object()) {
      Report(problems, "invalid-type", "", file, "representations", "", "must map each representation to the ID of its profile");
    } else {
      for (const auto &item : representations->items()) {
        const std::string field = Join("representations", item.key());
        if (!CharacterIds::IsRepresentation(item.key()) || !item.value().is_string() ||
            !CharacterIds::IsLocal(item.value().get_ref<const std::string &>())) {
          Report(problems, "invalid-id", "", file, field, item.key(), "must map a representation such as \"2d\" to the ID of its rig");
        } else {
          definition.representations.emplace(item.key(), item.value().get<std::string>());
        }
      }
    }
  }
  if (problems.size() != before) {
    return std::nullopt;
  }
  return definition;
}

std::optional<CharacterPart> ReadCharacterPart(const Json &json, const std::string &file, CharacterProblems &problems) {
  const std::size_t before = problems.size();
  if (!json.is_object()) {
    Report(problems, "invalid-type", "", file, "", "", "a part must be a JSON object");
    return std::nullopt;
  }
  RejectUnknown(json, {"partId", "slot", "families", "variants", "channels", "visibilityEditable", "excludes", "representations"}, file, "",
                problems);
  CharacterPart part;
  part.id = ReadId(json, "partId", true, false, file, "", problems).value_or("");
  part.slot = ReadId(json, "slot", true, false, file, "", problems).value_or("");
  part.families = ReadIds(json, "families", true, false, MAX_LIST, file, "", problems).value_or(std::vector<std::string>{});
  part.variants = ReadIds(json, "variants", true, false, MAX_LIST, file, "", problems).value_or(std::vector<std::string>{});
  part.channels = ReadIds(json, "channels", false, false, MAX_CHANNELS, file, "", problems).value_or(std::vector<std::string>{});
  part.visibilityEditable = ReadBool(json, "visibilityEditable", false, file, "", problems).value_or(false);
  part.excludes = ReadIds(json, "excludes", false, true, MAX_LIST, file, "", problems).value_or(std::vector<std::string>{});
  if (problems.size() == before && part.families.empty()) {
    Report(problems, "missing-field", "", file, "families", part.id, "must list at least one family");
  }
  if (problems.size() == before && part.variants.empty()) {
    Report(problems, "missing-field", "", file, "variants", part.id, "must list at least one variant");
  }
  // El contenido de cada representación lo lee su adaptador; aquí solo consta qué representaciones hay.
  if (const Json *representations = Field(json, "representations", false, file, "", problems)) {
    if (!representations->is_object()) {
      Report(problems, "invalid-type", "", file, "representations", "", "must map each representation to its art");
    } else {
      for (const auto &item : representations->items()) {
        if (!CharacterIds::IsRepresentation(item.key()) || !item.value().is_object()) {
          Report(problems, "invalid-type", "", file, Join("representations", item.key()), item.key(),
                 "must map a representation such as \"2d\" to an object with its art");
        } else {
          part.representations.push_back(item.key());
        }
      }
    }
  }
  if (problems.size() != before) {
    return std::nullopt;
  }
  return part;
}

nlohmann::json CharacterAppearance::ToJson() const {
  Json slotsJson = Json::object();
  for (const auto &[slot, selection] : slots) {
    Json colors = Json::object();
    for (const auto &[channel, color] : selection.colors) {
      colors[channel] = color.ToString();
    }
    slotsJson[slot] = Json{{"partId", selection.part}, {"variantId", selection.variant}, {"colors", std::move(colors)}, {"visible", selection.visible}};
  }
  return Json{{"schemaVersion", SCHEMA_VERSION},
              {"catalogId", catalogId},
              {"catalogVersion", catalogVersion},
              {"definitionId", definition},
              {"slots", std::move(slotsJson)}};
}

std::string CharacterAppearance::ToText() const { return ToJson().dump(2) + "\n"; }

std::optional<CharacterAppearance> CharacterAppearance::FromJson(const Json &json, const std::string &file, CharacterProblems &problems) {
  const std::size_t before = problems.size();
  if (!json.is_object()) {
    Report(problems, "invalid-type", "", file, "", "", "an appearance must be a JSON object");
    return std::nullopt;
  }
  // Un esquema más nuevo no se toca: lo escribió otra versión y se conserva tal cual.
  const Json *schema = Field(json, "schemaVersion", true, file, "", problems);
  if (!schema) {
    return std::nullopt;
  }
  if (!schema->is_number_integer() || schema->get<long long>() != SCHEMA_VERSION) {
    const bool future = schema->is_number_integer() && schema->get<long long>() > SCHEMA_VERSION;
    Report(problems, future ? "future-schema" : "unknown-schema", "", file, "schemaVersion", schema->dump(),
           future ? "was written by a newer format; this one reads version 1" : "must be the integer 1");
    return std::nullopt;
  }
  RejectUnknown(json, {"schemaVersion", "catalogId", "catalogVersion", "definitionId", "slots"}, file, "", problems);
  CharacterAppearance appearance;
  appearance.catalogId = ReadId(json, "catalogId", true, false, file, "", problems).value_or("");
  if (const auto version = ReadString(json, "catalogVersion", true, file, "", problems)) {
    if (!CharacterIds::IsVersion(*version)) {
      Report(problems, "invalid-version", "", file, "catalogVersion", *version, "must be an exact version like \"1.0.0\"");
    }
    appearance.catalogVersion = *version;
  }
  appearance.definition = ReadId(json, "definitionId", true, false, file, "", problems).value_or("");
  if (const Json *slots = Field(json, "slots", true, file, "", problems)) {
    if (!slots->is_object()) {
      Report(problems, "invalid-type", "", file, "slots", "", "must map each slot to its selection");
    } else {
      for (const auto &item : slots->items()) {
        const std::string prefix = Join("slots", item.key());
        if (!CharacterIds::IsLocal(item.key())) {
          Report(problems, "invalid-id", "", file, prefix, item.key(), "is not a valid slot ID");
          continue;
        }
        const Json &entry = item.value();
        if (!entry.is_object()) {
          Report(problems, "invalid-type", "", file, prefix, item.key(), "must be an object with partId, variantId, colors and visible");
          continue;
        }
        RejectUnknown(entry, {"partId", "variantId", "colors", "visible"}, file, prefix, problems);
        CharacterSelection selection;
        selection.part = ReadId(entry, "partId", true, true, file, prefix, problems).value_or("");
        selection.variant = ReadId(entry, "variantId", true, false, file, prefix, problems).value_or("");
        selection.visible = ReadBool(entry, "visible", false, file, prefix, problems).value_or(true);
        if (const Json *colors = Field(entry, "colors", false, file, prefix, problems)) {
          if (!colors->is_object()) {
            Report(problems, "invalid-type", "", file, Join(prefix, "colors"), "", "must map each channel to a #RRGGBBAA color");
          } else {
            for (const auto &color : colors->items()) {
              const std::string field = Join(Join(prefix, "colors"), color.key());
              const std::optional<CharacterColor> value =
                  color.value().is_string() ? CharacterColor::Parse(color.value().get_ref<const std::string &>()) : std::nullopt;
              if (!CharacterIds::IsLocal(color.key())) {
                Report(problems, "invalid-id", "", file, field, color.key(), "is not a valid channel ID");
              } else if (!value) {
                Report(problems, "invalid-color", "", file, field, color.key(), "must be a color written #RRGGBBAA");
              } else {
                selection.colors.emplace(color.key(), *value);
              }
            }
          }
        }
        appearance.slots.emplace(item.key(), std::move(selection));
      }
    }
  }
  if (problems.size() != before) {
    return std::nullopt;
  }
  return appearance;
}

std::optional<CharacterModel> CharacterModel::Create(std::string catalogId, std::string catalogVersion,
                                                     std::vector<CharacterDefinition> definitions, std::vector<CharacterPart> parts,
                                                     CharacterProblems &problems) {
  const std::size_t before = problems.size();
  const std::string identity = catalogId + "@" + catalogVersion;
  if (!CharacterIds::IsLocal(catalogId)) {
    Report(problems, "invalid-id", identity, "", "catalogId", catalogId, "is not a valid catalog ID");
  }
  if (!CharacterIds::IsVersion(catalogVersion)) {
    Report(problems, "invalid-version", identity, "", "catalogVersion", catalogVersion, "must be an exact version like \"1.0.0\"");
  }
  std::map<std::string, std::size_t, std::less<>> partIndex;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    if (!CharacterIds::IsReference(parts[i].id)) {
      Report(problems, "invalid-id", identity, "", "parts", parts[i].id, "is not a valid part reference");
    } else if (!partIndex.emplace(parts[i].id, i).second) {
      Report(problems, "duplicate-id", identity, "", "parts", parts[i].id, "two parts use the same ID");
    }
  }
  for (const CharacterPart &part : parts) {
    for (const std::string &excluded : part.excludes) {
      if (excluded == part.id) {
        Report(problems, "invalid-exclusion", identity, "", "parts." + part.id + ".excludes", excluded, "a part cannot exclude itself");
      } else if (!partIndex.contains(excluded)) {
        Report(problems, "unknown-part", identity, "", "parts." + part.id + ".excludes", excluded, "names a part this catalog does not have");
      }
    }
  }
  const auto findPart = [&](std::string_view id) -> const CharacterPart * {
    const auto found = partIndex.find(id);
    return found == partIndex.end() ? nullptr : &parts[found->second];
  };
  const auto excludes = [](const CharacterPart &a, const CharacterPart &b) { return Contains(a.excludes, b.id) || Contains(b.excludes, a.id); };
  std::map<std::string, std::size_t, std::less<>> definitionIndex;
  for (std::size_t d = 0; d < definitions.size(); ++d) {
    const CharacterDefinition &definition = definitions[d];
    const std::string prefix = "definitions." + definition.id;
    if (!definitionIndex.emplace(definition.id, d).second) {
      Report(problems, "duplicate-id", identity, "", "definitions", definition.id, "two definitions use the same ID");
    }
    std::set<std::string> slotIds;
    std::vector<const CharacterPart *> fallbacks;
    for (const CharacterSlot &slot : definition.slots) {
      const std::string field = prefix + ".slots." + slot.id;
      if (!slotIds.insert(slot.id).second) {
        Report(problems, "duplicate-id", identity, "", prefix + ".slots", slot.id, "two slots use the same ID");
      }
      // La lista de aceptación del slot y lo que declara cada pieza deben coincidir (04 §3.2).
      for (const std::string &accepted : slot.accepts) {
        const CharacterPart *part = findPart(accepted);
        if (!part) {
          Report(problems, "unknown-part", identity, "", field + ".accepts", accepted, "names a part this catalog does not have");
        } else if (part->slot != slot.id) {
          Report(problems, "incompatible-part", identity, "", field + ".accepts", accepted,
                 "the part goes in slot '" + part->slot + "', not in '" + slot.id + "'");
        } else if (!Contains(part->families, definition.family)) {
          Report(problems, "incompatible-part", identity, "", field + ".accepts", accepted,
                 "the part does not admit the family '" + definition.family + "'");
        }
      }
      if (slot.required) {
        if (slot.fallback.empty()) {
          Report(problems, "missing-fallback", identity, "", field + ".fallback", slot.id, "a required slot needs a fallback part");
        } else if (!Contains(slot.accepts, slot.fallback)) {
          Report(problems, "incompatible-part", identity, "", field + ".fallback", slot.fallback, "the fallback must be one of the accepted parts");
        } else if (const CharacterPart *part = findPart(slot.fallback)) {
          fallbacks.push_back(part);
        }
      } else if (!slot.fallback.empty()) {
        Report(problems, "invalid-fallback", identity, "", field + ".fallback", slot.fallback, "only a required slot has a fallback part");
      }
    }
    // La apariencia por defecto tiene que ser válida: dos reservas no pueden excluirse.
    for (std::size_t a = 0; a < fallbacks.size(); ++a) {
      for (std::size_t b = a + 1; b < fallbacks.size(); ++b) {
        if (excludes(*fallbacks[a], *fallbacks[b])) {
          Report(problems, "excluded-parts", identity, "", prefix + ".slots", fallbacks[a]->id,
                 "the fallbacks '" + fallbacks[a]->id + "' and '" + fallbacks[b]->id + "' exclude each other");
        }
      }
    }
  }
  if (problems.size() != before) {
    return std::nullopt;
  }
  CharacterModel model;
  model.catalogId_ = std::move(catalogId);
  model.catalogVersion_ = std::move(catalogVersion);
  model.definitions_ = std::move(definitions);
  model.parts_ = std::move(parts);
  model.definitionIndex_ = std::move(definitionIndex);
  model.partIndex_ = std::move(partIndex);
  return model;
}

const CharacterDefinition *CharacterModel::FindDefinition(std::string_view id) const {
  const auto found = definitionIndex_.find(id);
  return found == definitionIndex_.end() ? nullptr : &definitions_[found->second];
}

const CharacterPart *CharacterModel::FindPart(std::string_view reference) const {
  const auto found = partIndex_.find(reference);
  return found == partIndex_.end() ? nullptr : &parts_[found->second];
}

std::optional<CharacterAppearance> CharacterModel::DefaultAppearance(std::string_view definitionId, CharacterProblems &problems) const {
  const CharacterDefinition *definition = FindDefinition(definitionId);
  if (!definition) {
    Report(problems, "unknown-definition", Identity(), "", "definitionId", std::string(definitionId), "names a definition this catalog does not have");
    return std::nullopt;
  }
  CharacterAppearance appearance{catalogId_, catalogVersion_, definition->id, {}};
  for (const CharacterSlot &slot : definition->slots) {
    if (slot.required) {
      appearance.slots.emplace(slot.id, DefaultSelection(*FindPart(slot.fallback)));
    }
  }
  return appearance;
}

std::optional<CharacterAppearance> CharacterModel::Validate(const CharacterAppearance &appearance, CharacterProblems &problems) const {
  const std::size_t before = problems.size();
  const std::string identity = Identity();
  // Una apariencia de otro catálogo se rechaza aunque sus IDs locales existan en este (04 §6.2).
  if (appearance.catalogId != catalogId_ || appearance.catalogVersion != catalogVersion_) {
    Report(problems, "foreign-catalog", identity, "", "catalogId", appearance.catalogId + "@" + appearance.catalogVersion,
           "the appearance belongs to " + appearance.catalogId + "@" + appearance.catalogVersion + ", not to the active catalog " + identity);
    return std::nullopt;
  }
  const CharacterDefinition *definition = FindDefinition(appearance.definition);
  if (!definition) {
    Report(problems, "unknown-definition", identity, "", "definitionId", appearance.definition, "names a definition this catalog does not have");
    return std::nullopt;
  }
  CharacterAppearance result{catalogId_, catalogVersion_, definition->id, {}};
  for (const auto &[slotId, selection] : appearance.slots) {
    const std::string field = "slots." + slotId;
    const CharacterSlot *slot = definition->FindSlot(slotId);
    if (!slot) {
      Report(problems, "unknown-slot", identity, "", field, slotId, "the definition '" + definition->id + "' has no such slot");
      continue;
    }
    const CharacterPart *part = FindPart(selection.part);
    if (!part) {
      Report(problems, "unknown-part", identity, "", field + ".partId", selection.part, "names a part this catalog does not have");
      continue;
    }
    if (!Contains(slot->accepts, part->id)) {
      Report(problems, "incompatible-part", identity, "", field + ".partId", part->id,
             "the slot '" + slotId + "' of '" + definition->id + "' does not accept this part");
      continue;
    }
    if (!part->HasVariant(selection.variant)) {
      Report(problems, "unknown-variant", identity, "", field + ".variantId", selection.variant, "the part '" + part->id + "' has no such variant");
    }
    for (const auto &channel : selection.colors) {
      if (!part->HasChannel(channel.first)) {
        Report(problems, "unknown-channel", identity, "", field + ".colors." + channel.first, channel.first,
               "the part '" + part->id + "' has no such tintable channel");
      }
    }
    if (!selection.visible && !part->visibilityEditable) {
      Report(problems, "visibility-locked", identity, "", field + ".visible", part->id, "the part '" + part->id + "' cannot be hidden");
    }
    CharacterSelection normalized = selection;
    for (const std::string &channel : part->channels) {
      normalized.colors.try_emplace(channel); // un canal sin color queda en blanco, el dibujo neutro
    }
    result.slots.emplace(slotId, std::move(normalized));
  }
  // El documento guardado materializa la reserva de cada slot obligatorio que llega vacío.
  for (const CharacterSlot &slot : definition->slots) {
    if (slot.required && !appearance.slots.contains(slot.id)) {
      result.slots.emplace(slot.id, DefaultSelection(*FindPart(slot.fallback)));
    }
  }
  // Las exclusiones se evalúan sobre el conjunto final, una vez por pareja.
  for (auto a = result.slots.begin(); a != result.slots.end(); ++a) {
    const CharacterPart *first = FindPart(a->second.part);
    for (auto b = std::next(a); b != result.slots.end(); ++b) {
      const CharacterPart *second = FindPart(b->second.part);
      if (first && second && (Contains(first->excludes, second->id) || Contains(second->excludes, first->id))) {
        Report(problems, "excluded-parts", identity, "", "slots." + a->first, first->id,
               "'" + first->id + "' in '" + a->first + "' and '" + second->id + "' in '" + b->first + "' cannot be worn together");
      }
    }
  }
  if (problems.size() != before) {
    return std::nullopt;
  }
  return result;
}

std::vector<CharacterResolvedSlot> CharacterModel::Resolve(const CharacterAppearance &validated) const {
  std::vector<CharacterResolvedSlot> resolved;
  const CharacterDefinition *definition = FindDefinition(validated.definition);
  if (!definition || validated.catalogId != catalogId_ || validated.catalogVersion != catalogVersion_) {
    return resolved;
  }
  for (const CharacterSlot &slot : definition->slots) {
    const auto found = validated.slots.find(slot.id);
    if (found == validated.slots.end()) {
      continue;
    }
    if (const CharacterPart *part = FindPart(found->second.part)) {
      resolved.push_back({&slot, part, &found->second});
    }
  }
  return resolved;
}

bool CharacterModel::Covers(std::string_view definitionId, std::string_view representation, CharacterProblems &problems) const {
  const std::size_t before = problems.size();
  const std::string identity = Identity();
  const CharacterDefinition *definition = FindDefinition(definitionId);
  if (!definition) {
    Report(problems, "unknown-definition", identity, "", "definitionId", std::string(definitionId), "names a definition this catalog does not have");
    return false;
  }
  if (!definition->representations.contains(std::string(representation))) {
    Report(problems, "missing-representation", identity, "", "definitions." + definition->id + ".representations", definition->id,
           "the definition has no '" + std::string(representation) + "' representation");
  }
  for (const CharacterSlot &slot : definition->slots) {
    for (const std::string &accepted : slot.accepts) {
      const CharacterPart *part = FindPart(accepted);
      if (part && !Contains(part->representations, representation)) {
        Report(problems, "missing-representation", identity, "", "parts." + part->id + ".representations", part->id,
               "the part has no '" + std::string(representation) + "' art");
      }
    }
  }
  return problems.size() == before;
}

std::optional<CharacterMigrationStep> ReadCharacterMigration(const Json &json, const std::string &file, CharacterProblems &problems) {
  const std::size_t before = problems.size();
  if (!json.is_object()) {
    Report(problems, "invalid-type", "", file, "", "", "a migration step must be a JSON object");
    return std::nullopt;
  }
  const Json *schema = Field(json, "schemaVersion", true, file, "", problems);
  if (schema && (!schema->is_number_integer() || schema->get<long long>() != 1)) {
    Report(problems, "unknown-schema", "", file, "schemaVersion", schema->dump(), "must be the integer 1");
    return std::nullopt;
  }
  RejectUnknown(json, {"schemaVersion", "catalogId", "from", "to", "definitions", "slots", "parts", "variants", "reasons"}, file, "", problems);
  CharacterMigrationStep step;
  step.file = file;
  step.catalogId = ReadId(json, "catalogId", true, false, file, "", problems).value_or("");
  for (const auto &[key, target] : {std::pair{"from", &step.from}, std::pair{"to", &step.to}}) {
    if (const auto version = ReadString(json, key, true, file, "", problems)) {
      if (!CharacterIds::IsVersion(*version)) {
        Report(problems, "invalid-version", "", file, key, *version, "must be an exact version like \"1.0.0\"");
      }
      *target = *version;
    }
  }
  if (!step.from.empty() && step.from == step.to) {
    Report(problems, "invalid-version", "", file, "to", step.to, "a step must go to a different version");
  }
  step.definitions = ReadAliases(json, "definitions", false, file, "", problems);
  step.slots = ReadAliases(json, "slots", false, file, "", problems);
  step.parts = ReadAliases(json, "parts", true, file, "", problems);
  if (const Json *variants = Field(json, "variants", false, file, "", problems)) {
    if (!variants->is_object()) {
      Report(problems, "invalid-type", "", file, "variants", "", "must map each part to its variant aliases");
    } else {
      for (const auto &item : variants->items()) {
        if (!CharacterIds::IsReference(item.key())) {
          Report(problems, "invalid-id", "", file, Join("variants", item.key()), item.key(), "is not a valid part ID");
          continue;
        }
        step.variants.emplace(item.key(), ReadAliases(*variants, item.key(), false, file, "variants", problems));
      }
    }
  }
  if (const Json *reasons = Field(json, "reasons", false, file, "", problems)) {
    if (!reasons->is_object()) {
      Report(problems, "invalid-type", "", file, "reasons", "", "must map previous IDs to the reason of their change");
    } else {
      for (const auto &item : reasons->items()) {
        if (!item.value().is_string()) {
          Report(problems, "invalid-type", "", file, Join("reasons", item.key()), item.key(), "must be a text");
        } else {
          step.reasons.emplace(item.key(), item.value().get<std::string>());
        }
      }
    }
  }
  if (problems.size() != before) {
    return std::nullopt;
  }
  return step;
}

std::optional<CharacterAppearance> MigrateCharacterAppearance(const CharacterAppearance &appearance,
                                                              const std::vector<CharacterMigrationStep> &steps,
                                                              const CharacterModel &target, CharacterMigrationReport &report,
                                                              CharacterProblems &problems) {
  const std::size_t before = problems.size();
  const std::string identity = target.Identity();
  report = CharacterMigrationReport{appearance.catalogVersion, target.CatalogVersion(), {}, {}};
  if (appearance.catalogId != target.CatalogId()) {
    Report(problems, "foreign-catalog", identity, "", "catalogId", appearance.catalogId,
           "a migration stays inside one catalog; the appearance belongs to " + appearance.catalogId);
    return std::nullopt;
  }
  // Una copia ya migrada no repite pasos: basta validarla.
  if (appearance.catalogVersion == target.CatalogVersion()) {
    return target.Validate(appearance, problems);
  }
  std::map<std::string, std::vector<const CharacterMigrationStep *>> edges;
  std::set<std::pair<std::string, std::string>> declared;
  for (const CharacterMigrationStep &step : steps) {
    if (step.catalogId != target.CatalogId()) {
      continue;
    }
    if (!declared.emplace(step.from, step.to).second) {
      Report(problems, "duplicate-migration", identity, step.file, "from", step.from + "->" + step.to, "two steps cover the same versions");
    }
    edges[step.from].push_back(&step);
  }
  if (problems.size() != before) {
    return std::nullopt;
  }
  // Se buscan todas las rutas simples: debe haber exactamente una, y ningún ciclo en el camino.
  std::vector<std::vector<const CharacterMigrationStep *>> paths;
  std::vector<const CharacterMigrationStep *> current;
  std::set<std::string> visiting{appearance.catalogVersion};
  std::string cycle;
  const std::function<void(const std::string &)> visit = [&](const std::string &version) {
    if (version == target.CatalogVersion()) {
      paths.push_back(current);
      return;
    }
    const auto found = edges.find(version);
    if (found == edges.end()) {
      return;
    }
    for (const CharacterMigrationStep *step : found->second) {
      if (!cycle.empty() || paths.size() > 1) {
        return;
      }
      if (visiting.contains(step->to)) {
        cycle = step->from + "->" + step->to;
        return;
      }
      visiting.insert(step->to);
      current.push_back(step);
      visit(step->to);
      current.pop_back();
      visiting.erase(step->to);
    }
  };
  visit(appearance.catalogVersion);
  const std::string jump = appearance.catalogVersion + "->" + target.CatalogVersion();
  if (!cycle.empty()) {
    Report(problems, "migration-cycle", identity, "", "migrations", cycle, "the migration steps form a cycle");
    return std::nullopt;
  }
  if (paths.empty()) {
    Report(problems, "no-migration-path", identity, "", "migrations", jump, "no chain of declared steps goes from one version to the other");
    return std::nullopt;
  }
  if (paths.size() > 1) {
    Report(problems, "ambiguous-migration", identity, "", "migrations", jump, "more than one chain of steps goes from one version to the other");
    return std::nullopt;
  }
  CharacterAppearance migrated = appearance;
  for (const CharacterMigrationStep *step : paths.front()) {
    report.steps.push_back(step->from + "->" + step->to);
    const auto reason = [step](const std::string &id) {
      const auto found = step->reasons.find(id);
      return found == step->reasons.end() ? std::string() : found->second;
    };
    if (const auto found = step->definitions.find(migrated.definition); found != step->definitions.end()) {
      report.changes.push_back({"definition", "", found->first, found->second, reason(found->first)});
      migrated.definition = found->second;
    }
    std::map<std::string, CharacterSelection> slots;
    for (auto [slotId, selection] : migrated.slots) {
      std::string slot = slotId;
      if (const auto found = step->slots.find(slotId); found != step->slots.end()) {
        slot = found->second;
        report.changes.push_back({"slot", slot, found->first, found->second, reason(found->first)});
      }
      if (const auto found = step->parts.find(selection.part); found != step->parts.end()) {
        report.changes.push_back({"part", slot, found->first, found->second, reason(found->first)});
        selection.part = found->second;
      }
      if (const auto part = step->variants.find(selection.part); part != step->variants.end()) {
        if (const auto found = part->second.find(selection.variant); found != part->second.end()) {
          report.changes.push_back({"variant", slot, found->first, found->second, reason(found->first)});
          selection.variant = found->second;
        }
      }
      if (!slots.emplace(slot, std::move(selection)).second) {
        Report(problems, "migration-collision", identity, step->file, "slots", slot, "two slots of the appearance end in the same slot");
      }
    }
    migrated.slots = std::move(slots);
    migrated.catalogVersion = step->to;
  }
  if (problems.size() != before) {
    return std::nullopt;
  }
  report.changes.push_back({"version", "", appearance.catalogVersion, target.CatalogVersion(), ""});
  return target.Validate(migrated, problems);
}
