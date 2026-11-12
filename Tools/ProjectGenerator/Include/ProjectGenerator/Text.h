#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

// Reglas de texto compartidas: UTF-8, identificadores, literales C++ y rutas.
namespace AeProject::Text {
  constexpr std::size_t MAX_ID_LENGTH = 48; // deja margen a las rutas largas de Windows

  bool IsValidUtf8(std::string_view text); // rechaza secuencias cortadas, sobrelargas y sustitutos
  std::size_t CodePoints(std::string_view utf8); // caracteres visibles para el autor, no bytes
  std::string CppLiteral(std::string_view utf8); // literal C++ solo ASCII con los bytes exactos del texto
  std::string Lower(std::string_view ascii); // minúsculas ASCII, para comparar como lo hace Windows

  bool IsIdentifier(std::string_view id); // mayúscula inicial, letras ASCII y dígitos, longitud acotada
  bool IsModuleId(std::string_view id); // minúsculas y dígitos separados por guiones, como "render-2d"
  bool IsTargetName(std::string_view name); // letra ASCII inicial y luego letras, dígitos, '_' o '-', como "demos"
  bool IsWindowsDeviceName(std::string_view name); // CON, NUL, COM1...: Windows no deja crear esos archivos
  bool IsCppKeyword(std::string_view name); // palabra reservada o token alternativo de C++20
  std::string MacroName(std::string_view moduleId); // "render-2d" -> "RENDER_2D"

  std::string RelativePathProblem(std::string_view path); // vacío si es relativa, con '/', sin '..' ni unidad
  std::string NormalizeNewlines(std::string_view text); // CRLF y CR pasan a LF: salida idéntica en cualquier checkout
  std::filesystem::path PathFromUtf8(std::string_view utf8); // sin pasar por la página de códigos de Windows
  std::string PathToUtf8(const std::filesystem::path &path); // con barras '/' en todos los sistemas
} // namespace AeProject::Text
