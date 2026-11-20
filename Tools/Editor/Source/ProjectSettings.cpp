#include "Editor/ProjectSettings.h"

#include "Core/EngineConfig.h"
#include "Editor/Storage.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace AeEditor {
  namespace {
    using Json = nlohmann::ordered_json;

    constexpr double LARGEST_WHOLE = 9.0e15; // por debajo, un double sin decimales es un entero exacto

    // Un valor en una línea, con «, » entre elementos: «[800, 800]», como en la plantilla de ae-project.
    std::string Compact(const Json &value) {
      if (value.is_array()) {
        std::string text = "[";
        for (std::size_t index = 0; index < value.size(); ++index) {
          text += (index == 0 ? "" : ", ") + Compact(value[index]);
        }
        return text + "]";
      }
      if (value.is_object()) {
        std::string text = "{";
        bool first = true;
        for (const auto &item : value.items()) {
          text += (first ? "" : ", ") + Json(item.key()).dump() + ": " + Compact(item.value());
          first = false;
        }
        return text + "}";
      }
      return value.dump(); // números, textos con sus escapes, true, false y null
    }

    // Un número del borrador: entero si no tiene decimales, sin signo si además no es negativo, como lo leería el motor.
    Json NumberValue(double value) {
      if (std::isfinite(value) && std::floor(value) == value && std::fabs(value) < LARGEST_WHOLE) {
        return value >= 0 ? Json(static_cast<std::uint64_t>(value)) : Json(static_cast<std::int64_t>(value));
      }
      return Json(value);
    }
  } // namespace

  bool ConfigDraft::Load(const std::filesystem::path &root) {
    file_ = root / CONFIG_FILE;
    base_.clear();
    loaded_ = Json();
    document_ = Json();
    problem_.clear();
    loadedIssues_.clear();
    Changed();
    const Storage::ReadResult read = Storage::Read(file_);
    if (read.status == Storage::ReadStatus::Missing) {
      problem_ = std::string(CONFIG_FILE) + ": the file does not exist";
      return false;
    }
    if (read.status != Storage::ReadStatus::Ok) {
      problem_ = read.message;
      return false;
    }
    base_ = read.bytes;
    // Lo que no se puede leer campo a campo no se toca aquí: el diagnóstico es el mismo que daría el motor.
    const std::vector<std::string> issues = EngineConfig::Parse(base_).issues;
    Json parsed = Json::parse(base_, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
      problem_ = issues.empty() ? std::string(CONFIG_FILE) + ": expected a JSON object" : issues.front();
      return false;
    }
    loaded_ = std::move(parsed);
    document_ = loaded_;
    loadedIssues_ = issues;
    crlf_ = base_.find("\r\n") != std::string::npos;
    finalNewline_ = !base_.empty() && base_.back() == '\n';
    return true;
  }

  std::string ConfigDraft::Text(const char *key, const std::string &fallback) const {
    const auto found = document_.find(key);
    return found != document_.end() && found->is_string() ? found->get<std::string>() : fallback;
  }

  double ConfigDraft::Number(const char *key, double fallback) const {
    const auto found = document_.find(key);
    return found != document_.end() && found->is_number() ? found->get<double>() : fallback;
  }

  bool ConfigDraft::Flag(const char *key, bool fallback) const {
    const auto found = document_.find(key);
    return found != document_.end() && found->is_boolean() ? found->get<bool>() : fallback;
  }

  std::vector<double> ConfigDraft::Numbers(const char *key, const std::vector<double> &fallback) const {
    const auto found = document_.find(key);
    if (found == document_.end() || !found->is_array() || found->size() != fallback.size()) {
      return fallback;
    }
    std::vector<double> numbers = fallback;
    for (std::size_t index = 0; index < numbers.size(); ++index) {
      if ((*found)[index].is_number()) {
        numbers[index] = (*found)[index].get<double>();
      }
    }
    return numbers;
  }

  void ConfigDraft::SetText(const char *key, std::string value) {
    document_[key] = std::move(value);
    Changed();
  }

  void ConfigDraft::SetNumber(const char *key, double value) {
    document_[key] = NumberValue(value);
    Changed();
  }

  void ConfigDraft::SetFlag(const char *key, bool value) {
    document_[key] = value;
    Changed();
  }

  void ConfigDraft::SetNumbers(const char *key, const std::vector<double> &values) {
    Json list = Json::array();
    for (const double value : values) {
      list.push_back(NumberValue(value));
    }
    document_[key] = std::move(list);
    Changed();
  }

  const std::vector<std::string> &ConfigDraft::Issues() const {
    if (revisionChecked_ != revision_) {
      issues_ = Loaded() ? EngineConfig::Parse(Render()).issues : std::vector<std::string>();
      revisionChecked_ = revision_;
    }
    return issues_;
  }

  std::vector<std::string> ConfigDraft::NewIssues() const {
    const std::set<std::string> known(loadedIssues_.begin(), loadedIssues_.end());
    std::vector<std::string> fresh;
    for (const std::string &issue : Issues()) {
      if (!known.contains(issue)) {
        fresh.push_back(issue);
      }
    }
    return fresh;
  }

  std::string ConfigDraft::Render() const {
    const std::string newline = crlf_ ? "\r\n" : "\n";
    std::string text = "{" + newline;
    std::size_t index = 0;
    for (const auto &item : document_.items()) {
      const Json &value = item.value();
      text += "    " + Json(item.key()).dump() + ": ";
      // Una lista de objetos, como «games», lleva un elemento por línea; lo demás cabe en una.
      const bool nested = value.is_array() && std::ranges::any_of(value, [](const Json &element) { return element.is_object() || element.is_array(); });
      if (nested) {
        text += "[" + newline;
        for (std::size_t element = 0; element < value.size(); ++element) {
          text += "        " + Compact(value[element]) + (element + 1 < value.size() ? "," : "") + newline;
        }
        text += "    ]";
      } else {
        text += Compact(value);
      }
      text += (++index < document_.size() ? "," : "") + newline;
    }
    return text + "}" + (finalNewline_ ? newline : "");
  }

  ConfigSave ConfigDraft::Save(std::string &message) {
    message.clear();
    if (!Loaded() || !Dirty()) {
      return ConfigSave::Unchanged;
    }
    if (!NewIssues().empty()) {
      return ConfigSave::Invalid;
    }
    // Lo que se escribe parte de lo leído: si alguien lo cambió desde entonces, se le avisa en lugar de pisarlo.
    const Storage::ReadResult current = Storage::Read(file_);
    if (current.status != Storage::ReadStatus::Ok || current.bytes != base_) {
      message = AeProject::Text::PathToUtf8(file_) + ": changed since it was read; nothing was written";
      return ConfigSave::ChangedOutside;
    }
    const std::string bytes = Render();
    if (std::string error = Storage::Replace(file_, bytes); !error.empty()) {
      message = std::move(error);
      return ConfigSave::Failed;
    }
    base_ = bytes;
    loaded_ = document_;
    loadedIssues_ = Issues();
    return ConfigSave::Saved;
  }
} // namespace AeEditor
