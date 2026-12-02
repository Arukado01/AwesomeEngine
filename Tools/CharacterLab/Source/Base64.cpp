#include "CharacterLab/Base64.h"

namespace AeCharacterLab {
  namespace {
    constexpr char ALPHABET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    // Valor de seis bits de un carácter del alfabeto; -1 si no es del alfabeto.
    int Value(char c) {
      if (c >= 'A' && c <= 'Z') {
        return c - 'A';
      }
      if (c >= 'a' && c <= 'z') {
        return c - 'a' + 26;
      }
      if (c >= '0' && c <= '9') {
        return c - '0' + 52;
      }
      if (c == '+') {
        return 62;
      }
      return c == '/' ? 63 : -1;
    }

    std::uint8_t Byte(int value) { return static_cast<std::uint8_t>(value & 0xFF); }
  } // namespace

  std::string EncodeBase64(std::span<const std::uint8_t> bytes) {
    std::string text;
    text.reserve((bytes.size() + 2) / 3 * 4);
    std::size_t i = 0;
    for (; i + 3 <= bytes.size(); i += 3) {
      const std::uint32_t block = (std::uint32_t{bytes[i]} << 16) | (std::uint32_t{bytes[i + 1]} << 8) | bytes[i + 2];
      text += ALPHABET[(block >> 18) & 63];
      text += ALPHABET[(block >> 12) & 63];
      text += ALPHABET[(block >> 6) & 63];
      text += ALPHABET[block & 63];
    }
    const std::size_t rest = bytes.size() - i;
    if (rest == 1) {
      const std::uint32_t block = std::uint32_t{bytes[i]} << 16;
      text += ALPHABET[(block >> 18) & 63];
      text += ALPHABET[(block >> 12) & 63];
      text += "==";
    } else if (rest == 2) {
      const std::uint32_t block = (std::uint32_t{bytes[i]} << 16) | (std::uint32_t{bytes[i + 1]} << 8);
      text += ALPHABET[(block >> 18) & 63];
      text += ALPHABET[(block >> 12) & 63];
      text += ALPHABET[(block >> 6) & 63];
      text += '=';
    }
    return text;
  }

  std::optional<std::vector<std::uint8_t>> DecodeBase64(std::string_view text) {
    if (text.size() % 4 != 0) {
      return std::nullopt;
    }
    std::vector<std::uint8_t> bytes;
    bytes.reserve(text.size() / 4 * 3);
    for (std::size_t i = 0; i < text.size(); i += 4) {
      const bool last = i + 4 == text.size(); // el relleno solo puede ir al final
      const int a = Value(text[i]);
      const int b = Value(text[i + 1]);
      if (a < 0 || b < 0) {
        return std::nullopt;
      }
      if (last && text[i + 2] == '=' && text[i + 3] == '=') {
        if ((b & 15) != 0) {
          return std::nullopt; // bits sobrantes a cero: cada bloque tiene una sola forma de escribirse
        }
        bytes.push_back(Byte((a << 2) | (b >> 4)));
        break;
      }
      const int c = Value(text[i + 2]);
      if (c < 0) {
        return std::nullopt;
      }
      if (last && text[i + 3] == '=') {
        if ((c & 3) != 0) {
          return std::nullopt;
        }
        bytes.push_back(Byte((a << 2) | (b >> 4)));
        bytes.push_back(Byte(((b & 15) << 4) | (c >> 2)));
        break;
      }
      const int d = Value(text[i + 3]);
      if (d < 0) {
        return std::nullopt;
      }
      bytes.push_back(Byte((a << 2) | (b >> 4)));
      bytes.push_back(Byte(((b & 15) << 4) | (c >> 2)));
      bytes.push_back(Byte(((c & 3) << 6) | d));
    }
    return bytes;
  }
} // namespace AeCharacterLab
