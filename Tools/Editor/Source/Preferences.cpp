#include "Editor/Preferences.h"

#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace AeEditor {
  namespace {
    constexpr const char *FILE_NAME = "preferences.json";
    constexpr const char *TEXT_SCALE_FIELD = "textScale";
    constexpr const char *PROJECTS_FOLDER_FIELD = "projectsFolder";
    constexpr const char *CODE_EDITOR_FIELD = "codeEditor";
    constexpr const char *SAMPLES_PROMPT_FIELD = "samplesPrompt";
    constexpr const char *PAUSE_GAME_FIELD = "pauseWithoutGameFocus";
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
    if (!value.projectsFolder.empty()) {
      document[PROJECTS_FOLDER_FIELD] = AeProject::Text::PathToUtf8(value.projectsFolder);
    }
    if (value.codeEditor.empty()) {
      document.erase(CODE_EDITOR_FIELD); // vacía es la predeterminada: no se guarda
    } else {
      document[CODE_EDITOR_FIELD] = value.codeEditor;
    }
    if (value.samplesPrompt) {
      document.erase(SAMPLES_PROMPT_FIELD); // preguntar es lo predeterminado: no se guarda
    } else {
      document[SAMPLES_PROMPT_FIELD] = false;
    }
    if (value.pauseWithoutGameFocus) {
      document[PAUSE_GAME_FIELD] = true;
    } else {
      document.erase(PAUSE_GAME_FIELD); // seguir avanzando es lo predeterminado: no se guarda
    }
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
    if (const auto folder = document.find(PROJECTS_FOLDER_FIELD); folder != document.end()) {
      if (folder->is_string() && !folder->get<std::string>().empty()) {
        value.projectsFolder = AeProject::Text::PathFromUtf8(folder->get<std::string>());
      } else {
        problems.push_back(std::format("field '{}': expected the path of a folder; it is chosen again", PROJECTS_FOLDER_FIELD));
      }
    }
    if (const auto editor = document.find(CODE_EDITOR_FIELD); editor != document.end()) {
      if (editor->is_string()) {
        value.codeEditor = editor->get<std::string>();
      } else {
        problems.push_back(std::format("field '{}': expected a command; the associated application is used", CODE_EDITOR_FIELD));
      }
    }
    if (const auto prompt = document.find(SAMPLES_PROMPT_FIELD); prompt != document.end()) {
      if (prompt->is_boolean()) {
        value.samplesPrompt = prompt->get<bool>();
      } else {
        problems.push_back(std::format("field '{}': expected true or false; the samples are offered again", SAMPLES_PROMPT_FIELD));
      }
    }
    if (const auto pause = document.find(PAUSE_GAME_FIELD); pause != document.end()) {
      if (pause->is_boolean()) {
        value.pauseWithoutGameFocus = pause->get<bool>();
      } else {
        problems.push_back(std::format("field '{}': expected true or false; the game keeps running without game focus", PAUSE_GAME_FIELD));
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

  void PreferencesModel::SetProjectsFolder(const std::filesystem::path &folder) {
    if (folder != value_.projectsFolder) {
      value_.projectsFolder = folder;
      changed_ = true;
    }
  }

  void PreferencesModel::SetCodeEditor(const std::string &command) {
    if (command != value_.codeEditor) {
      value_.codeEditor = command;
      changed_ = true;
    }
  }

  void PreferencesModel::SetSamplesPrompt(bool ask) {
    if (ask != value_.samplesPrompt) {
      value_.samplesPrompt = ask;
      changed_ = true;
    }
  }

  void PreferencesModel::SetPauseWithoutGameFocus(bool pause) {
    if (pause != value_.pauseWithoutGameFocus) {
      value_.pauseWithoutGameFocus = pause;
      changed_ = true;
    }
  }

  void PreferencesModel::RestoreDefaults() { SetTextScale(Preferences().textScale); } // la carpeta de proyectos no es un aspecto

  bool PreferencesModel::TakeChanged() { return std::exchange(changed_, false); }
} // namespace AeEditor
