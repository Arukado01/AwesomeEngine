#pragma once

#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>

namespace AeEditor {
  // Cómo terminó una lectura o una escritura de un archivo del editor.
  enum class DocumentStatus {
    Ok, // terminó bien
    Missing, // no hay documento: no existe o está vacío
    Damaged, // no es el JSON que se esperaba: se conserva y no se sobrescribe
    FutureVersion, // lo escribió un editor más nuevo: no se toca
    IoError, // no se pudo leer, apartar o sustituir el archivo
    Invalid // lo que se pidió leer o guardar no es válido (por ejemplo, un nombre no admitido)
  };

  struct DocumentResult {
    DocumentStatus status = DocumentStatus::Ok;
    std::string message; // archivo y causa, para la consola; con Ok puede traer un aviso

    explicit operator bool() const { return status == DocumentStatus::Ok; }
  };

  // Un archivo JSON de la carpeta del editor: versión de esquema, sustitución segura y protección de lo que no se entiende.
  class Document {
  private:
    std::filesystem::path file_;
    int schemaVersion_; // la versión que esta compilación sabe leer y escribir
    bool inspected_ = false; // ya se miró qué hay en el disco
    DocumentStatus found_ = DocumentStatus::Missing; // lo que había al mirar

  public:
    Document(std::filesystem::path file, int schemaVersion);

    DocumentResult Load(nlohmann::json &data); // data solo cambia con Ok: recibe el objeto leído
    DocumentResult Save(nlohmann::json data); // añade schemaVersion; un archivo dañado se aparta antes, nunca se pisa
    void Reject() { found_ = DocumentStatus::Damaged; } // era JSON válido pero con otra forma: se trata como dañado al guardar

    const std::filesystem::path &File() const { return file_; }
  };
} // namespace AeEditor
