#pragma once

#include "ProjectGenerator/Diagnostics.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// Lee campos JSON acumulando un problema por campo.
namespace AeProject::JsonFields {
  using Json = nlohmann::json;

  // Nombre completo del campo para los mensajes, como "menu.title".
  inline std::string Join(std::string_view prefix, std::string_view key) {
    return prefix.empty() ? std::string(key) : std::string(prefix) + "." + std::string(key);
  }

  // Lee JSON y anota línea y columna si está roto.
  inline std::optional<Json> Parse(std::string_view bytes, const std::string &file, std::vector<Problem> &problems) {
    try {
      return Json::parse(bytes.begin(), bytes.end());
    } catch (const Json::parse_error &cause) {
      problems.push_back({file, "", std::string("invalid JSON (") + cause.what() + ")"});
      return std::nullopt;
    }
  }

  // Rechaza campos desconocidos, que suelen ser erratas.
  inline void RejectUnknown(const Json &object, std::initializer_list<std::string_view> known, const std::string &file,
                            std::string_view prefix, std::vector<Problem> &problems) {
    for (auto it = object.begin(); it != object.end(); ++it) {
      if (std::find(known.begin(), known.end(), it.key()) == known.end()) {
        problems.push_back({file, Join(prefix, it.key()), "unknown field; check its spelling against the v1 contract"});
      }
    }
  }

  inline const Json *Field(const Json &object, std::string_view key, bool required, const std::string &file,
                           std::string_view prefix, std::vector<Problem> &problems) {
    const auto found = object.find(std::string(key));
    if (found == object.end()) {
      if (required) {
        problems.push_back({file, Join(prefix, key), "is missing"});
      }
      return nullptr;
    }
    return &*found;
  }

  inline std::optional<std::string> String(const Json &object, std::string_view key, bool required,
                                           const std::string &file, std::string_view prefix,
                                           std::vector<Problem> &problems) {
    const Json *value = Field(object, key, required, file, prefix, problems);
    if (!value) {
      return std::nullopt;
    }
    if (!value->is_string()) {
      problems.push_back({file, Join(prefix, key), std::string("must be a string (found ") + value->type_name() + ")"});
      return std::nullopt;
    }
    return value->get<std::string>();
  }

  inline std::optional<int> Integer(const Json &object, std::string_view key, int min, int max,
                                    const std::string &file, std::string_view prefix, std::vector<Problem> &problems) {
    const Json *value = Field(object, key, true, file, prefix, problems);
    if (!value) {
      return std::nullopt;
    }
    if (!value->is_number_integer() || value->get<long long>() < min || value->get<long long>() > max) {
      problems.push_back({file, Join(prefix, key),
                          "must be a whole number between " + std::to_string(min) + " and " + std::to_string(max)});
      return std::nullopt;
    }
    return value->get<int>();
  }

  inline std::optional<bool> Boolean(const Json &object, std::string_view key, const std::string &file,
                                     std::string_view prefix, std::vector<Problem> &problems) {
    const Json *value = Field(object, key, true, file, prefix, problems);
    if (!value) {
      return std::nullopt;
    }
    if (!value->is_boolean()) {
      problems.push_back({file, Join(prefix, key), "must be true or false"});
      return std::nullopt;
    }
    return value->get<bool>();
  }

  // Lista de textos sin repetidos, cada fallo con su índice.
  inline std::optional<std::vector<std::string>> StringList(const Json &object, std::string_view key, bool required,
                                                            const std::string &file, std::string_view prefix,
                                                            std::vector<Problem> &problems) {
    const Json *value = Field(object, key, required, file, prefix, problems);
    if (!value) {
      return required ? std::nullopt : std::optional<std::vector<std::string>>(std::vector<std::string>{});
    }
    if (!value->is_array()) {
      problems.push_back({file, Join(prefix, key), "must be a list of strings"});
      return std::nullopt;
    }
    std::vector<std::string> items;
    std::set<std::string> seen;
    bool valid = true;
    for (std::size_t i = 0; i < value->size(); ++i) {
      const std::string field = Join(prefix, key) + "[" + std::to_string(i) + "]";
      const Json &item = (*value)[i];
      if (!item.is_string()) {
        problems.push_back({file, field, "must be a string"});
        valid = false;
        continue;
      }
      const std::string text = item.get<std::string>();
      if (!seen.insert(text).second) {
        problems.push_back({file, field, "repeats '" + text + "'"});
        valid = false;
        continue;
      }
      items.push_back(text);
    }
    return valid ? std::optional<std::vector<std::string>>(std::move(items)) : std::nullopt;
  }
} // namespace AeProject::JsonFields
