#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// Content/Config.json de una raíz, validado como el motor.
namespace AeEditor {
  inline constexpr const char *CONFIG_FILE = "Content/Config.json"; // relativo a la raíz, como lo nombra el motor

  // Cómo terminó guardar el borrador.
  enum class ConfigSave {
    Saved, // escrito entero, de una vez
    Unchanged, // no había cambios
    Invalid, // problemas nuevos que el archivo no tenía
    ChangedOutside, // cambió desde que se leyó, no se pisa
    Failed, // el sistema no dejó escribirlo
  };

  // Borrador de Config.json que conserva lo que no edita.
  class ConfigDraft {
  public:
    bool Load(const std::filesystem::path &root); // false si no existe o no es un objeto JSON
    bool Loaded() const { return loaded_.is_object(); }
    const std::string &Problem() const { return problem_; }
    const std::filesystem::path &File() const { return file_; }
    const std::string &Bytes() const { return base_; } // lo leído, para saber si el archivo cambió fuera

    // Valores del borrador, o fallback como el motor.
    std::string Text(const char *key, const std::string &fallback) const;
    double Number(const char *key, double fallback) const;
    bool Flag(const char *key, bool fallback) const;
    std::vector<double> Numbers(const char *key, const std::vector<double> &fallback) const; // con el tamaño de fallback
    void SetText(const char *key, std::string value);
    void SetNumber(const char *key, double value); // sin decimales se escribe «35», no «35.0»
    void SetFlag(const char *key, bool value);
    void SetNumbers(const char *key, const std::vector<double> &values);

    bool Dirty() const { return document_ != loaded_; }
    const std::vector<std::string> &Issues() const; // lo que diría el motor del borrador (EngineConfig::Parse)
    const std::vector<std::string> &LoadedIssues() const { return loadedIssues_; } // lo que dijo del archivo leído
    std::vector<std::string> NewIssues() const; // problemas nuevos del borrador, impiden guardar
    std::string Render() const; // archivo a escribir con formato y saltos del original
    ConfigSave Save(std::string &message); // sustituye el archivo si no cambió desde Load

  private:
    std::filesystem::path file_;
    std::string base_; // los bytes leídos
    nlohmann::ordered_json loaded_; // lo leído con su orden, nulo si falló
    nlohmann::ordered_json document_; // el borrador
    std::string problem_;
    bool crlf_ = false; // el original separa las líneas con CRLF
    bool finalNewline_ = true; // el original termina en salto de línea
    std::vector<std::string> loadedIssues_;
    mutable std::vector<std::string> issues_; // los del borrador, calculados para revisionChecked_
    mutable std::uint64_t revisionChecked_ = 0; // revisión de issues_, 0 sin calcular
    std::uint64_t revision_ = 1; // sube con cada cambio del borrador

    void Changed() { ++revision_; }
  };
} // namespace AeEditor
