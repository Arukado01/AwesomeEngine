#include "Network/RoomCode.h"

#include "Network/LanTransport.h"
#include "NetworkText.h"

#include <array>
#include <cctype>

namespace Network {
  namespace {
    constexpr std::string_view ALPHABET = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"; // base 32 de Crockford: sin I, L, O ni U
    constexpr std::size_t SYMBOLS = 12; // 60 bits: 48 de datos y 12 de comprobación
    constexpr std::size_t GROUP = 4; // símbolos entre guiones
    constexpr std::uint32_t POLYNOMIAL = 0x80F; // CRC-12 (x^12+x^11+x^3+x^2+x+1): detecta cualquier error de hasta 12 bits seguidos, un símbolo mal o dos vecinos cambiados

    using Data = std::array<std::uint8_t, 6>; // cuatro bytes de la dirección y dos del puerto

    std::uint32_t Crc12(const Data &data) {
      std::uint32_t crc = 0;
      for (const std::uint8_t byte : data) {
        crc ^= std::uint32_t(byte) << 4; // el byte entra por los bits altos del registro de 12
        for (int bit = 0; bit < 8; ++bit) {
          crc = (crc & 0x800) != 0 ? ((crc << 1) ^ POLYNOMIAL) : (crc << 1);
          crc &= 0xFFF;
        }
      }
      return crc;
    }

    std::string_view Trim(std::string_view text) {
      const auto first = text.find_first_not_of(" \t\r\n");
      if (first == std::string_view::npos) {
        return {};
      }
      return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
    }

    // "a.b.c.d" o "a.b.c.d:puerto".
    std::optional<std::pair<std::string, std::uint16_t>> DecodePlain(std::string_view text) {
      const std::size_t colon = text.find(':');
      const auto bytes = Text::ParseIpv4(text.substr(0, colon));
      if (!bytes) {
        return std::nullopt;
      }
      std::uint32_t port = DefaultPort;
      if (colon != std::string_view::npos) {
        const std::string_view digits = text.substr(colon + 1);
        if (digits.empty() || digits.size() > 5) {
          return std::nullopt;
        }
        port = 0;
        for (const char c : digits) {
          if (c < '0' || c > '9') {
            return std::nullopt;
          }
          port = port * 10 + static_cast<std::uint32_t>(c - '0');
        }
      }
      if (port == 0 || port > 65535) {
        return std::nullopt;
      }
      return std::pair<std::string, std::uint16_t>(Text::FormatIpv4(*bytes), static_cast<std::uint16_t>(port));
    }
  } // namespace

  std::string EncodeRoomCode(std::string_view ipv4, std::uint16_t port) {
    const auto bytes = Text::ParseIpv4(ipv4);
    if (!bytes || port == 0) {
      return {};
    }
    const Data data = {(*bytes)[0], (*bytes)[1], (*bytes)[2], (*bytes)[3], static_cast<std::uint8_t>(port >> 8), static_cast<std::uint8_t>(port & 0xFF)};
    std::uint64_t word = 0;
    for (const std::uint8_t byte : data) {
      word = (word << 8) | byte;
    }
    word = (word << 12) | Crc12(data);
    std::string code;
    for (std::size_t i = 0; i < SYMBOLS; ++i) {
      if (i > 0 && i % GROUP == 0) {
        code.push_back('-');
      }
      code.push_back(ALPHABET[(word >> (5 * (SYMBOLS - 1 - i))) & 0x1F]);
    }
    return code;
  }

  std::optional<std::pair<std::string, std::uint16_t>> DecodeRoomCode(std::string_view text) {
    text = Trim(text);
    if (text.find('.') != std::string_view::npos) {
      return DecodePlain(text);
    }
    std::uint64_t word = 0;
    std::size_t count = 0;
    for (const char raw : text) {
      if (raw == '-' || raw == ' ') {
        continue;
      }
      char symbol = static_cast<char>(std::toupper(static_cast<unsigned char>(raw)));
      if (symbol == 'I' || symbol == 'L') {
        symbol = '1'; // se confunden al leer o al dictar
      } else if (symbol == 'O') {
        symbol = '0';
      }
      const std::size_t value = ALPHABET.find(symbol);
      if (value == std::string_view::npos || ++count > SYMBOLS) {
        return std::nullopt;
      }
      word = (word << 5) | value;
    }
    if (count != SYMBOLS) {
      return std::nullopt;
    }
    Data data{};
    std::uint64_t value = word >> 12;
    for (std::size_t i = data.size(); i-- > 0;) {
      data[i] = static_cast<std::uint8_t>(value & 0xFF);
      value >>= 8;
    }
    if (Crc12(data) != (word & 0xFFF)) {
      return std::nullopt;
    }
    const auto port = static_cast<std::uint16_t>((data[4] << 8) | data[5]);
    if (port == 0) {
      return std::nullopt;
    }
    return std::pair<std::string, std::uint16_t>(Text::FormatIpv4({data[0], data[1], data[2], data[3]}), port);
  }
} // namespace Network
