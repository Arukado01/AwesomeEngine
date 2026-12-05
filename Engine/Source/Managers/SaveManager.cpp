#include "Managers/SaveManager.h"
#include "Utils/FileLock.h"
#include "Utils/Log.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <fstream>
#include <functional>
#include <iterator>
#include <system_error>
#include <thread>
#include <utility>

namespace {
  namespace fs = std::filesystem;

  constexpr const char *SAVE_FILENAME = "Save.json";
  constexpr const char *SLOTS_DIRECTORY = "Slots";
  constexpr const char *VERSION_FIELD = "schemaVersion";
  constexpr const char *DATA_FIELD = "data";
  constexpr std::size_t MAX_SLOT_NAME_LENGTH = 64;
  constexpr int REPLACE_ATTEMPTS = 20; // cerca de medio segundo de reintentos al sustituir: lo que tarda un antivirus en soltar un archivo

  /* "Save.json" + ".tmp" -> "Save.json.tmp", en la misma carpeta. */
  fs::path WithSuffix(fs::path path, const char *suffix) {
    path += suffix;
    return path;
  }

  /* Solo minúsculas, dígitos, '-' y '_': así un nombre nunca puede salirse de la carpeta de slots. */
  bool IsValidSlotName(std::string_view name) {
    return !name.empty() && name.size() <= MAX_SLOT_NAME_LENGTH &&
           std::ranges::all_of(name, [](char c) {
             return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
           });
  }

  bool ReadText(const fs::path &path, std::ios::openmode mode, std::string &text) {
    std::ifstream file(path, mode);
    if (!file) {
      return false;
    }
    text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    return !file.bad();
  }

  /* Lee un JSON completo y distingue "no hay nada" de "no se entiende". */
  SaveResult ReadJson(const fs::path &path, nlohmann::json &document) {
    std::error_code error;
    const bool exists = fs::exists(path, error);
    if (error) {
      return {SaveStatus::IoError, "Cannot access " + path.string() + ": " + error.message()};
    }
    if (!exists) {
      return {SaveStatus::Missing, {}};
    }

    std::string text;
    if (!ReadText(path, std::ios::in | std::ios::binary, text)) {
      return {SaveStatus::IoError, "Cannot read " + path.string()};
    }
    if (text.find_first_not_of(" \t\r\n") == std::string::npos) {
      return {SaveStatus::Missing, "Empty file " + path.string()}; // no hay nada que perder
    }

    try {
      document = nlohmann::json::parse(text);
    } catch (const nlohmann::json::exception &cause) {
      return {SaveStatus::InvalidData, "Invalid JSON in " + path.string() + ": " + cause.what()};
    }
    return {};
  }

  /* Un slot es un sobre {"schemaVersion": N, "data": ...}. El motor solo revisa el sobre. */
  SaveResult ReadEnvelope(const fs::path &path, std::int64_t &version, nlohmann::json &data) {
    nlohmann::json document;
    if (SaveResult read = ReadJson(path, document); !read) {
      return read;
    }
    if (!document.is_object() || !document.contains(DATA_FIELD) || !document.contains(VERSION_FIELD) ||
        !document[VERSION_FIELD].is_number_integer() || document[VERSION_FIELD].get<std::int64_t>() < 1) {
      return {SaveStatus::InvalidData, "Not a save slot: " + path.string()};
    }
    version = document[VERSION_FIELD].get<std::int64_t>();
    data = std::move(document[DATA_FIELD]);
    return {};
  }

  /* En Windows, otro proceso con el archivo abierto un instante, como el antivirus que analiza lo recién escrito, hace que sustituirlo
     falle con «permiso denegado»: se puede reintentar. Un archivo de solo lectura no se va a soltar, y ese falla enseguida. */
  bool CanRetryReplace(const std::error_code &error, const fs::path &target) {
#ifdef _WIN32
    if (error != std::errc::permission_denied) {
      return false;
    }
    std::error_code ignored;
    const fs::file_status status = fs::status(target, ignored);
    return ignored || !fs::exists(status) || (status.permissions() & fs::perms::owner_write) != fs::perms::none;
#else
    (void)error;
    (void)target;
    return false;
#endif
  }

  /* Sustituye un documento sin arriesgar el anterior:
     bloquear -> escribir un temporal al lado -> cerrar -> releer y comparar -> renombrar encima.
     precondition se ejecuta con el bloqueo ya tomado y puede cancelar la escritura. */
  SaveResult ReplaceJson(const fs::path &target, const nlohmann::json &document,
                         const std::function<SaveResult()> &precondition = {}) {
    std::string text;
    try {
      text = document.dump(4); // mismo formato que antes: sangría de 4 espacios
    } catch (const nlohmann::json::exception &cause) { // p. ej. un texto que no es UTF-8
      return {SaveStatus::InvalidData, "Cannot serialize " + target.string() + ": " + cause.what()};
    }

    std::error_code error;
    if (target.has_parent_path()) {
      fs::create_directories(target.parent_path(), error);
      if (error) {
        return {SaveStatus::IoError, "Cannot create the folder of " + target.string() + ": " + error.message()};
      }
    }

    const FileLock lock(WithSuffix(target, ".lock"));
    if (!lock.Held()) {
      if (lock.Busy()) {
        return {SaveStatus::Busy, "Another writer is using " + target.string()};
      }
      return {SaveStatus::IoError, "Cannot lock " + target.string() + ": " + lock.Error().message()};
    }

    if (precondition) {
      if (SaveResult check = precondition(); !check) {
        return check;
      }
    }

    const fs::path temporary = WithSuffix(target, ".tmp");
    const auto discard = [&temporary](std::string message) {
      std::error_code ignored;
      fs::remove(temporary, ignored);
      return SaveResult{SaveStatus::IoError, std::move(message)};
    };

    std::ofstream out(temporary, std::ios::trunc); // modo texto: mismos finales de línea que antes
    if (!out) {
      return {SaveStatus::IoError, "Cannot create " + temporary.string()};
    }
    out << text;
    out.close(); // vacía el búfer; si algo falla, queda marcado en el flujo
    if (out.fail()) {
      return discard("Incomplete write of " + temporary.string());
    }

    std::string written;
    if (!ReadText(temporary, std::ios::in, written) || written != text) {
      return discard("Verification failed for " + temporary.string());
    }

    for (int attempt = 0;; ++attempt) {
      fs::rename(temporary, target, error); // sustituye en un solo paso; si falla, target no cambia
      if (!error || attempt == REPLACE_ATTEMPTS || !CanRetryReplace(error, target)) {
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(25)); // el guardado no se pierde por un bloqueo pasajero (H-59)
    }
    if (error) {
      return discard("Cannot replace " + target.string() + ": " + error.message());
    }
    return {};
  }
} // namespace

SaveManager::SaveManager(std::filesystem::path root) : root_(std::move(root)) {
  nlohmann::json document;
  loadResult_ = ReadJson(SavePath(), document);

  if (loadResult_ && !document.is_object()) {
    loadResult_ = {SaveStatus::InvalidData, "Expected a JSON object in " + SavePath().string()};
  }

  if (loadResult_) {
    values_ = std::move(document);
  } else if (loadResult_.status != SaveStatus::Missing) {
    LOG_ERROR("{}. The file is preserved and will not be overwritten.", loadResult_.message);
  } else if (!loadResult_.message.empty()) {
    LOG_WARNING("{}", loadResult_.message);
  }
}

SaveManager::~SaveManager() {
  try { // un destructor no debe lanzar excepciones: cerraría el programa de golpe
    if (const SaveResult result = Flush(); !result) {
      LOG_ERROR("Could not save on exit: {}", result.message);
    }
  } catch (const std::exception &cause) {
    LOG_ERROR("Could not save on exit: {}", cause.what());
  }
}

std::filesystem::path SaveManager::SavePath() const { return root_ / SAVE_FILENAME; }

std::filesystem::path SaveManager::SlotPath(std::string_view name) const {
  return root_ / SLOTS_DIRECTORY / (std::string(name) + ".json");
}

bool SaveManager::Has(std::string_view key) const {
  return values_.contains(key);
}

void SaveManager::Erase(std::string_view key) {
  if (values_.erase(key) > 0) {
    dirty_ = true;
  }
}

void SaveManager::Clear() {
  if (!values_.empty()) {
    values_.clear();
    dirty_ = true;
  }
}

SaveResult SaveManager::Flush() {
  if (!dirty_) {
    return {}; // nada pendiente: no se toca el disco
  }
  // Si al arrancar no se pudo entender Save.json, se conserva tal cual para poder recuperarlo.
  if (loadResult_.status == SaveStatus::InvalidData || loadResult_.status == SaveStatus::IoError) {
    return {loadResult_.status, "Save blocked to preserve the original. " + loadResult_.message};
  }

  SaveResult result = ReplaceJson(SavePath(), values_);
  if (result) {
    dirty_ = false;
  }
  return result;
}

SlotDocument SaveManager::ReadSlot(std::string_view name, int supportedVersion) const {
  if (!IsValidSlotName(name) || supportedVersion < 1) {
    return {{SaveStatus::InvalidArgument, "Invalid slot name or version: " + std::string(name)}};
  }

  std::int64_t version = 0;
  nlohmann::json data;
  if (SaveResult read = ReadEnvelope(SlotPath(name), version, data); !read) {
    return {read};
  }
  if (version > supportedVersion) { // sin data: el juego no debe interpretar lo que no conoce
    return {{SaveStatus::FutureVersion,
             "Version " + std::to_string(version) + " is newer than supported (" +
                 std::to_string(supportedVersion) + "): " + SlotPath(name).string()},
            static_cast<int>(version)};
  }
  return {{}, static_cast<int>(version), std::move(data)};
}

// Un archivo con otro nombre no es un slot del juego: ReadSlot no lo abriría.
std::vector<std::string> SaveManager::Slots() const {
  std::vector<std::string> names;
  std::error_code error;
  fs::directory_iterator entry(root_ / SLOTS_DIRECTORY, error);
  for (const fs::directory_iterator end; !error && entry != end; entry.increment(error)) {
    std::error_code kind;
    if (entry->path().extension() != ".json" || !entry->is_regular_file(kind)) {
      continue; // los temporales y las llaves de una escritura en curso tienen otra extensión
    }
    const std::u8string stem = entry->path().stem().u8string();
    std::string name(stem.begin(), stem.end()); // un nombre válido es ASCII: lo demás no pasa la comprobación
    if (IsValidSlotName(name)) {
      names.push_back(std::move(name));
    }
  }
  std::ranges::sort(names);
  return names;
}

SaveResult SaveManager::WriteSlot(std::string_view name, int version, const nlohmann::json &data) {
  if (!IsValidSlotName(name) || version < 1) {
    return {SaveStatus::InvalidArgument, "Invalid slot name or version: " + std::string(name)};
  }

  nlohmann::json envelope = nlohmann::json::object();
  envelope[VERSION_FIELD] = version;
  envelope[DATA_FIELD] = data;

  return ReplaceJson(SlotPath(name), envelope, [this, name, version]() {
    // Con el slot ya bloqueado: nunca se pisa un documento dañado o de una versión más nueva.
    SaveResult previous = ReadSlot(name, version).result;
    return previous.status == SaveStatus::Missing ? SaveResult{} : previous;
  });
}
