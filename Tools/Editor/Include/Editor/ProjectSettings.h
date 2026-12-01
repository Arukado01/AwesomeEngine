#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// Ajustes del proyecto (4C.8, Docs 12 §7): Content/Config.json de una raíz, validado igual que lo leerá el motor al arrancar.
namespace AeEditor {
  inline constexpr const char *CONFIG_FILE = "Content/Config.json"; // relativo a la raíz; los diagnósticos del motor lo nombran así

  // Cómo terminó guardar el borrador.
  enum class ConfigSave {
    Saved, // escrito entero, de una vez
    Unchanged, // no había cambios
    Invalid, // el borrador trae problemas que el archivo no tenía: el motor usaría valores por defecto
    ChangedOutside, // el archivo cambió desde que se leyó: no se pisa
    Failed, // el sistema no dejó escribirlo
  };

  // Borrador de Content/Config.json: se edita campo a campo y conserva lo que el panel no edita, como la lista «games».
  class ConfigDraft {
  public:
    bool Load(const std::filesystem::path &root); // false si no existe, no se puede leer o no es un objeto JSON; Problem dice por qué
    bool Loaded() const { return loaded_.is_object(); }
    const std::string &Problem() const { return problem_; }
    const std::filesystem::path &File() const { return file_; }
    const std::string &Bytes() const { return base_; } // lo leído, para saber si el archivo cambió fuera

    // Los valores del borrador; lo que falta o tiene otro tipo devuelve fallback, el que usaría el motor.
    std::string Text(const char *key, const std::string &fallback) const;
    double Number(const char *key, double fallback) const;
    bool Flag(const char *key, bool fallback) const;
    std::vector<double> Numbers(const char *key, const std::vector<double> &fallback) const; // con el tamaño de fallback
    void SetText(const char *key, std::string value);
    void SetNumber(const char *key, double value); // sin decimales se escribe entero: «35», no «35.0»
    void SetFlag(const char *key, bool value);
    void SetNumbers(const char *key, const std::vector<double> &values);

    bool Dirty() const { return document_ != loaded_; }
    const std::vector<std::string> &Issues() const; // lo que diría el motor del borrador (EngineConfig::Parse)
    const std::vector<std::string> &LoadedIssues() const { return loadedIssues_; } // lo que dijo del archivo leído
    std::vector<std::string> NewIssues() const; // los del borrador que el archivo leído no tenía: impiden guardar
    std::string Render() const; // el archivo que se escribiría: el formato de la plantilla y los saltos de línea del original
    ConfigSave Save(std::string &message); // comprueba que el archivo no cambió desde Load y lo sustituye entero

  private:
    std::filesystem::path file_;
    std::string base_; // los bytes leídos
    nlohmann::ordered_json loaded_; // lo leído, con el orden de sus claves; nulo si no se pudo leer
    nlohmann::ordered_json document_; // el borrador
    std::string problem_;
    bool crlf_ = false; // el original separa las líneas con CRLF
    bool finalNewline_ = true; // el original termina en salto de línea
    std::vector<std::string> loadedIssues_;
    mutable std::vector<std::string> issues_; // los del borrador, calculados para revisionChecked_
    mutable std::uint64_t revisionChecked_ = 0; // la revisión de issues_; 0: sin calcular
    std::uint64_t revision_ = 1; // sube con cada cambio del borrador

    void Changed() { ++revision_; }
  };
} // namespace AeEditor
