#pragma once

#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>

namespace AeEditor {
  // Cómo acabó leer o escribir un archivo del editor.
  enum class DocumentStatus {
    Ok, // terminó bien
    Missing, // no existe o está vacío
    Damaged, // JSON inesperado, se conserva sin sobrescribir
    FutureVersion, // de un editor más nuevo, no se toca
    IoError, // no se pudo leer, apartar o sustituir el archivo
    Invalid // petición no válida, como un nombre no admitido
  };

  struct DocumentResult {
    DocumentStatus status = DocumentStatus::Ok;
    std::string message; // archivo y causa para la consola, o un aviso

    explicit operator bool() const { return status == DocumentStatus::Ok; }
  };

  // Archivo JSON del editor con esquema y escritura segura.
  class Document {
  private:
    std::filesystem::path file_;
    int schemaVersion_; // la versión que esta compilación sabe leer y escribir
    bool inspected_ = false; // ya se miró qué hay en el disco
    DocumentStatus found_ = DocumentStatus::Missing; // lo que había al mirar

  public:
    Document(std::filesystem::path file, int schemaVersion);

    DocumentResult Load(nlohmann::json &data); // data solo recibe el objeto leído con Ok
    DocumentResult Save(nlohmann::json data); // añade schemaVersion y aparta un dañado sin pisarlo
    void Reject() { found_ = DocumentStatus::Damaged; } // JSON válido con otra forma, se trata como dañado

    const std::filesystem::path &File() const { return file_; }
  };
} // namespace AeEditor
