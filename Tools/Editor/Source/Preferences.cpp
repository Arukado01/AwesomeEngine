#include "Editor/Preferences.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace AeEditor {
  namespace {
    constexpr const char *FILE_NAME = "preferences.json";
    constexpr const char *TEXT_SCALE_FIELD = "textScale";
  } // namespace

  float ClampTextScale(float scale) {
    if (!std::isfinite(scale)) {
      return Preferences().textScale;
    }
    return std::round(std::clamp(scale, MIN_TEXT_SCALE, MAX_TEXT_SCALE) * 100.f) / 100.f;
  }

  void WritePreferences(const Preferences &value, nlohmann::json &document) {
    if (!document.is_object()) {
      document = nlohmann::json::object();
    }
    document[TEXT_SCALE_FIELD] = ClampTextScale(value.textScale);
  }

  Preferences ReadPreferences(const nlohmann::json &document, std::vector<std::string> &problems) {
    Preferences value;
    if (!document.is_object()) {
      return value;
    }
    if (const auto scale = document.find(TEXT_SCALE_FIELD); scale != document.end()) {
      const float read = scale->is_number() ? scale->get<float>() : std::nanf("");
      if (std::isfinite(read) && read >= MIN_TEXT_SCALE && read <= MAX_TEXT_SCALE) {
        value.textScale = ClampTextScale(read);
      } else {
        problems.push_back(std::format("field '{}': expected a number between {} and {}; the default is used", TEXT_SCALE_FIELD,
                                       MIN_TEXT_SCALE, MAX_TEXT_SCALE));
      }
    }
    return value;
  }

  PreferencesStore::PreferencesStore(const std::filesystem::path &home) : document_(home / FILE_NAME, PREFERENCES_SCHEMA_VERSION) {}

  DocumentResult PreferencesStore::Load(Preferences &value, std::vector<std::string> &problems) {
    nlohmann::json data;
    DocumentResult result = document_.Load(data);
    if (result) {
      value = ReadPreferences(data, problems);
      loaded_ = std::move(data);
    }
    return result;
  }

  DocumentResult PreferencesStore::Save(const Preferences &value) {
    WritePreferences(value, loaded_);
    return document_.Save(loaded_);
  }

  void PreferencesModel::Reset(const Preferences &value) {
    value_ = value;
    value_.textScale = ClampTextScale(value.textScale);
    changed_ = false;
  }

  void PreferencesModel::SetTextScale(float scale) {
    const float clamped = ClampTextScale(scale);
    if (clamped != value_.textScale) {
      value_.textScale = clamped;
      changed_ = true;
    }
  }

  void PreferencesModel::RestoreDefaults() { SetTextScale(Preferences().textScale); }

  bool PreferencesModel::TakeChanged() { return std::exchange(changed_, false); }
} // namespace AeEditor
