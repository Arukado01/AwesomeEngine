#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// Textos que llegan de la red (nombres de sala, motivos de cierre): se validan antes de enseñarlos.
namespace Network::Text {
  // Longitud de la secuencia UTF-8 que empieza en text[at]; 0 si no es válida (sobrelarga, sustituta, fuera de rango o cortada).
  inline std::size_t Utf8Sequence(std::string_view text, std::size_t at) {
    const auto lead = static_cast<unsigned char>(text[at]);
    std::size_t length = 0;
    unsigned int minimum = 0; // el menor código que debe llevar esa longitud: rechaza las formas sobrelargas
    unsigned int code = 0;
    if (lead < 0x80) {
      return 1;
    }
    if ((lead & 0xE0) == 0xC0) {
      length = 2;
      minimum = 0x80;
      code = lead & 0x1F;
    } else if ((lead & 0xF0) == 0xE0) {
      length = 3;
      minimum = 0x800;
      code = lead & 0x0F;
    } else if ((lead & 0xF8) == 0xF0) {
      length = 4;
      minimum = 0x10000;
      code = lead & 0x07;
    } else {
      return 0;
    }
    if (text.size() - at < length) {
      return 0;
    }
    for (std::size_t i = 1; i < length; ++i) {
      const auto next = static_cast<unsigned char>(text[at + i]);
      if ((next & 0xC0) != 0x80) {
        return 0;
      }
      code = (code << 6) | (next & 0x3F);
    }
    if (code < minimum || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) {
      return 0;
    }
    return length;
  }

  // UTF-8 válido y sin caracteres de control: se puede enseñar tal cual.
  inline bool IsPrintableUtf8(std::string_view text) {
    for (std::size_t at = 0; at < text.size();) {
      const std::size_t length = Utf8Sequence(text, at);
      if (length == 0 || (length == 1 && (static_cast<unsigned char>(text[at]) < 0x20 || text[at] == 0x7F))) {
        return false;
      }
      at += length;
    }
    return true;
  }

  // Prefijo de como mucho bytes que no parte ningún carácter (text debe ser UTF-8 válido).
  inline std::string TruncateUtf8(std::string_view text, std::size_t bytes) {
    std::size_t end = 0;
    while (end < text.size()) {
      const std::size_t length = Utf8Sequence(text, end);
      if (length == 0 || end + length > bytes) {
        break;
      }
      end += length;
    }
    return std::string(text.substr(0, end));
  }

  // IPv4 en decimal con puntos, estricta: cuatro partes de 1 a 3 cifras y 255 como máximo (sin octal, hexadecimal ni espacios).
  inline std::optional<std::array<std::uint8_t, 4>> ParseIpv4(std::string_view text) {
    std::array<std::uint8_t, 4> bytes{};
    std::size_t at = 0;
    for (std::size_t part = 0; part < bytes.size(); ++part) {
      if (part > 0) {
        if (at >= text.size() || text[at] != '.') {
          return std::nullopt;
        }
        ++at;
      }
      unsigned int value = 0;
      std::size_t digits = 0;
      while (at < text.size() && text[at] >= '0' && text[at] <= '9' && digits < 4) {
        value = value * 10 + static_cast<unsigned int>(text[at] - '0');
        ++at;
        ++digits;
      }
      if (digits == 0 || digits > 3 || value > 255) {
        return std::nullopt;
      }
      bytes[part] = static_cast<std::uint8_t>(value);
    }
    if (at != text.size()) {
      return std::nullopt;
    }
    return bytes;
  }

  // Texto "a.b.c.d" de cuatro bytes.
  inline std::string FormatIpv4(const std::array<std::uint8_t, 4> &bytes) {
    return std::to_string(bytes[0]) + "." + std::to_string(bytes[1]) + "." + std::to_string(bytes[2]) + "." + std::to_string(bytes[3]);
  }
} // namespace Network::Text
