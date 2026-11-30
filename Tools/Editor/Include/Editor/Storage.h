#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

// Lee y escribe archivos del editor sin excepciones.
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

  // Sustituye el archivo con temporal y renombrado atómico.
  std::string Replace(const std::filesystem::path &path, std::string_view bytes); // vacío si salió bien, si no la causa

  // Aparta un archivo ilegible sin pisar otro y dice dónde.
  std::optional<std::filesystem::path> SetAside(const std::filesystem::path &path, std::string &error);
} // namespace AeEditor::Storage
