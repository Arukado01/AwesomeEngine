#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <iterator>

namespace AeProject::Text {
  bool IsValidUtf8(std::string_view text) {
    std::size_t i = 0;
    while (i < text.size()) {
      const auto lead = static_cast<unsigned char>(text[i]);
      if (lead < 0x80) {
        ++i;
        continue;
      }
      std::size_t extra = 0;
      std::uint32_t point = 0;
      if ((lead & 0xE0) == 0xC0) {
        extra = 1;
        point = lead & 0x1F;
      } else if ((lead & 0xF0) == 0xE0) {
        extra = 2;
        point = lead & 0x0F;
      } else if ((lead & 0xF8) == 0xF0) {
        extra = 3;
        point = lead & 0x07;
      } else {
        return false; // byte de continuación suelto o cabecera imposible
      }
      if (i + extra >= text.size()) {
        return false; // la secuencia se corta al final del texto
      }
      for (std::size_t k = 1; k <= extra; ++k) {
        const auto next = static_cast<unsigned char>(text[i + k]);
        if ((next & 0xC0) != 0x80) {
          return false;
        }
        point = (point << 6) | (next & 0x3F);
      }
      // Cada carácter tiene una sola codificación válida: la más corta, fuera de los sustitutos UTF-16.
      constexpr std::array<std::uint32_t, 4> MINIMUM = {0, 0x80, 0x800, 0x10000};
      if (point < MINIMUM[extra] || point > 0x10FFFF || (point >= 0xD800 && point <= 0xDFFF)) {
        return false;
      }
      i += extra + 1;
    }
    return true;
  }

  std::size_t CodePoints(std::string_view utf8) {
    return static_cast<std::size_t>(
        std::ranges::count_if(utf8, [](char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }));
  }

  std::string CppLiteral(std::string_view utf8) {
    std::string literal = "\"";
    for (const char byte : utf8) {
      const auto code = static_cast<unsigned char>(byte);
      switch (code) {
      case '"':
        literal += "\\\"";
        break;
      case '\\':
        literal += "\\\\";
        break;
      case '\n':
        literal += "\\n";
        break;
      case '\r':
        literal += "\\r";
        break;
      case '\t':
        literal += "\\t";
        break;
      default:
        if (code < 0x20 || code >= 0x7F) {
          // Octal de tres cifras: nunca se come el carácter siguiente, a diferencia de \x.
          char escaped[8];
          std::snprintf(escaped, sizeof(escaped), "\\%03o", static_cast<unsigned>(code));
          literal += escaped;
        } else {
          literal += byte;
        }
      }
    }
    return literal + "\"";
  }

  std::string Lower(std::string_view ascii) {
    std::string lower(ascii);
    std::ranges::transform(lower, lower.begin(), [](char c) { return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c; });
    return lower;
  }

  namespace {
    bool IsUpper(char c) { return c >= 'A' && c <= 'Z'; }
    bool IsLowerOrDigit(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }
    bool IsAlnum(char c) { return IsUpper(c) || IsLowerOrDigit(c); }
  } // namespace

  bool IsIdentifier(std::string_view id) {
    return !id.empty() && id.size() <= MAX_ID_LENGTH && IsUpper(id.front()) && std::ranges::all_of(id, IsAlnum);
  }

  bool IsModuleId(std::string_view id) {
    if (id.empty() || id.size() > MAX_ID_LENGTH || !(id.front() >= 'a' && id.front() <= 'z') || id.back() == '-') {
      return false;
    }
    for (std::size_t i = 0; i < id.size(); ++i) {
      if (id[i] == '-') {
        if (id[i - 1] == '-') {
          return false; // dos guiones seguidos no separan nada
        }
      } else if (!IsLowerOrDigit(id[i])) {
        return false;
      }
    }
    return true;
  }

  bool IsTargetName(std::string_view name) {
    const auto letter = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); };
    return !name.empty() && name.size() <= MAX_ID_LENGTH && letter(name.front()) &&
           std::ranges::all_of(name, [&](char c) { return letter(c) || (c >= '0' && c <= '9') || c == '_' || c == '-'; });
  }

  bool IsWindowsDeviceName(std::string_view name) {
    const std::string lower = Lower(name);
    if (lower == "con" || lower == "prn" || lower == "aux" || lower == "nul") {
      return true;
    }
    // COM0-COM9 y LPT0-LPT9 también están reservados, con o sin extensión.
    return lower.size() == 4 && (lower.starts_with("com") || lower.starts_with("lpt")) && lower[3] >= '0' &&
           lower[3] <= '9';
  }

  bool IsCppKeyword(std::string_view name) {
    static constexpr std::string_view KEYWORDS[] = {
        "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor", "bool", "break", "case", "catch",
        "char", "char8_t", "char16_t", "char32_t", "class", "compl", "concept", "const", "consteval", "constexpr",
        "constinit", "const_cast", "continue", "co_await", "co_return", "co_yield", "decltype", "default", "delete",
        "do", "double", "dynamic_cast", "else", "enum", "explicit", "export", "extern", "false", "float", "for",
        "friend", "goto", "if", "inline", "int", "long", "mutable", "namespace", "new", "noexcept", "not", "not_eq",
        "nullptr", "operator", "or", "or_eq", "private", "protected", "public", "register", "reinterpret_cast",
        "requires", "return", "short", "signed", "sizeof", "static", "static_assert", "static_cast", "struct",
        "switch", "template", "this", "thread_local", "throw", "true", "try", "typedef", "typeid", "typename",
        "union", "unsigned", "using", "virtual", "void", "volatile", "wchar_t", "while", "xor", "xor_eq", "final",
        "override", "import", "module"};
    return std::ranges::find(KEYWORDS, name) != std::end(KEYWORDS);
  }

  std::string MacroName(std::string_view moduleId) {
    std::string macro;
    for (const char c : moduleId) {
      macro += c == '-' ? '_' : (c >= 'a' && c <= 'z') ? char(c - 'a' + 'A') : c;
    }
    return macro;
  }

  std::string RelativePathProblem(std::string_view path) {
    if (path.empty()) {
      return "must not be empty";
    }
    if (path.find('\\') != std::string_view::npos) {
      return "must use '/' as separator";
    }
    if (path.front() == '/' || path.find(':') != std::string_view::npos) {
      return "must be relative to Content/ (absolute paths are not allowed)";
    }
    std::size_t start = 0;
    while (start <= path.size()) {
      const std::size_t slash = std::min(path.find('/', start), path.size());
      const std::string_view component = path.substr(start, slash - start);
      if (component.empty() || component == "." || component == "..") {
        return "must not contain empty, '.' or '..' components";
      }
      start = slash + 1;
    }
    return "";
  }

  std::string NormalizeNewlines(std::string_view text) {
    std::string normalized;
    normalized.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
      if (text[i] == '\r') {
        normalized += '\n';
        if (i + 1 < text.size() && text[i + 1] == '\n') {
          ++i; // CRLF cuenta como un solo salto
        }
      } else {
        normalized += text[i];
      }
    }
    return normalized;
  }

  std::filesystem::path PathFromUtf8(std::string_view utf8) {
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t *>(utf8.data()), utf8.size()));
  }

  std::string PathToUtf8(const std::filesystem::path &path) {
    const std::u8string text = path.generic_u8string();
    return std::string(text.begin(), text.end());
  }
} // namespace AeProject::Text
