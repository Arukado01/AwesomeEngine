#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

// Lectura y escritura de los archivos del editor sin excepciones: cada fallo vuelve con el archivo y su causa.
// Reutiliza las operaciones del generador (ae_project_core): una sola implementación de la sustitución segura.
namespace AeEditor::Storage {
  enum class ReadStatus {
    Ok, // bytes leídos
    Missing, // el archivo no existe
    IoError // existe pero no se pudo leer
  };

  struct ReadResult {
    ReadStatus status = ReadStatus::Missing;
    std::string bytes; // contenido completo, solo con Ok
    std::string message; // archivo y causa, solo con IoError
  };

  ReadResult Read(const std::filesystem::path &path);

  // Sustituye el archivo sin dejarlo a medias: temporal en la misma carpeta y renombrado, con un solo escritor a la vez.
  std::string Replace(const std::filesystem::path &path, std::string_view bytes); // vacío si salió bien; si no, la causa

  // Aparta un archivo que no se entiende, sin pisar ningún otro. Devuelve dónde quedó; vacío si no se pudo, con la causa en error.
  std::optional<std::filesystem::path> SetAside(const std::filesystem::path &path, std::string &error);
} // namespace AeEditor::Storage
