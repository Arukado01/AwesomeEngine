#pragma once
#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

/* Cómo terminó una operación de guardado. */
enum class SaveStatus {
  Ok, // terminó bien
  Missing, // no hay documento: no existe o está vacío
  InvalidData, // contenido dañado o con una forma inesperada
  FutureVersion, // lo escribió una versión más nueva: no se toca
  Busy, // otro escritor lo está usando
  IoError, // no se pudo leer, escribir o sustituir el archivo
  InvalidArgument // nombre de slot o versión no admitidos
};

struct SaveResult {
  SaveStatus status = SaveStatus::Ok;
  std::string message; // archivo y causa, para diagnosticar

  explicit operator bool() const { return status == SaveStatus::Ok; }
};

/* Resultado de leer un slot. data es propio del juego: el motor no lo interpreta. */
struct SlotDocument {
  SaveResult result;
  int version = 0;
  nlohmann::json data = nullptr;
};

class SaveManager {
private:
  std::filesystem::path root_;
  nlohmann::json values_ = nlohmann::json::object();
  SaveResult loadResult_;
  bool dirty_ = false; // hay cambios en memoria que todavía no están en disco

  std::filesystem::path SavePath() const;
  std::filesystem::path SlotPath(std::string_view name) const;

public:
  explicit SaveManager(std::filesystem::path root = "Content");
  ~SaveManager();

  /* Una copia sería un segundo escritor del mismo archivo. */
  SaveManager(const SaveManager &) = delete;
  SaveManager &operator=(const SaveManager &) = delete;

  void Set(std::string_view key, auto value) {
    values_[key] = value;
    dirty_ = true;
  }
  auto Get(std::string_view key, auto defatultValue = {}) const {
    return values_.value(key, defatultValue);
  }

  bool Has(std::string_view key) const;
  void Erase(std::string_view key);
  void Clear();

  /* Escribe los cambios pendientes de Save.json. Si falla, el archivo anterior queda intacto. */
  SaveResult Flush();

  /* Qué pasó al leer Save.json al arrancar. */
  const SaveResult &LoadResult() const { return loadResult_; }

  /* Slots: un archivo por slot en <raíz>/Slots/<nombre>.json, con su propia versión. */
  SlotDocument ReadSlot(std::string_view name, int supportedVersion) const;
  SaveResult WriteSlot(std::string_view name, int version, const nlohmann::json &data);

  // Consultas para las herramientas (Docs 12 §7): no cambian nada.
  const nlohmann::json &Values() const { return values_; } // las claves de Save.json tal como están en memoria
  bool HasPendingChanges() const { return dirty_; } // hay cambios que Flush todavía no escribió
  std::vector<std::string> Slots() const; // los slots de <raíz>/Slots con un nombre que ReadSlot acepta, ordenados
};
