#pragma once
#include "Graphics/Characters/CharacterAppearance.h"

#include <algorithm>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Lectura de JSON con diagnóstico, compartida por el núcleo lógico y el adaptador 2D; no es una cabecera pública.
namespace CharacterJson {
  using Json = nlohmann::json;

  inline void Report(CharacterProblems &problems, std::string code, std::string catalog, std::string file, std::string field, std::string id,
                     std::string detail) {
    problems.push_back({std::move(code), std::move(catalog), std::move(file), std::move(field), std::move(id), std::move(detail)});
  }

  inline std::string Join(const std::string &prefix, std::string_view key) {
    return prefix.empty() ? std::string(key) : prefix + "." + std::string(key);
  }

  inline std::string Index(const std::string &field, std::size_t index) { return field + "[" + std::to_string(index) + "]"; }

  inline bool Contains(const std::vector<std::string> &list, std::string_view value) { return std::ranges::find(list, value) != list.end(); }

  // Una clave que v1 no conoce es un error de escritura: no debe pasar callada con un valor por defecto.
  inline void RejectUnknown(const Json &json, std::initializer_list<std::string_view> known, const std::string &file, const std::string &prefix,
                            CharacterProblems &problems) {
    for (const auto &item : json.items()) {
      if (std::ranges::find(known, std::string_view(item.key())) == known.end()) {
        Report(problems, "unknown-field", "", file, Join(prefix, item.key()), "", "is not a field of this record");
      }
    }
  }

  inline const Json *Field(const Json &object, std::string_view key, bool required, const std::string &file, const std::string &prefix,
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

  inline std::optional<std::string> ReadString(const Json &object, std::string_view key, bool required, const std::string &file,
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
  inline std::optional<std::string> ReadId(const Json &object, std::string_view key, bool required, bool reference, const std::string &file,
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

  inline std::optional<bool> ReadBool(const Json &object, std::string_view key, bool required, const std::string &file, const std::string &prefix,
                                      CharacterProblems &problems) {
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

  // Entero en un intervalo cerrado: un número fuera de él es un dato dañado o un tamaño sin límite.
  inline std::optional<int> ReadInt(const Json &value, int minimum, int maximum, const std::string &file, const std::string &field,
                                    CharacterProblems &problems) {
    if (!value.is_number_integer()) {
      Report(problems, "invalid-type", "", file, field, "", "must be an integer");
      return std::nullopt;
    }
    const long long number = value.get<long long>();
    if (number < minimum || number > maximum) {
      Report(problems, "out-of-range", "", file, field, std::to_string(number),
             "must be between " + std::to_string(minimum) + " and " + std::to_string(maximum));
      return std::nullopt;
    }
    return static_cast<int>(number);
  }

  // Número finito en un intervalo cerrado.
  inline std::optional<double> ReadNumber(const Json &value, double minimum, double maximum, const std::string &file, const std::string &field,
                                          CharacterProblems &problems) {
    if (!value.is_number()) {
      Report(problems, "invalid-type", "", file, field, "", "must be a number");
      return std::nullopt;
    }
    const double number = value.get<double>();
    if (!(number >= minimum && number <= maximum)) {
      Report(problems, "out-of-range", "", file, field, value.dump(), "must be a finite number between " + Json(minimum).dump() + " and " + Json(maximum).dump());
      return std::nullopt;
    }
    return number;
  }

  // Lista de IDs sin repetidos; una lista opcional ausente queda vacía.
  inline std::optional<std::vector<std::string>> ReadIds(const Json &object, std::string_view key, bool required, bool reference, std::size_t limit,
                                                         const std::string &file, const std::string &prefix, CharacterProblems &problems) {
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
} // namespace CharacterJson
