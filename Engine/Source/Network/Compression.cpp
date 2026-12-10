#include "Network/Compression.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

namespace Network {
  namespace {
    constexpr std::size_t MIN_MATCH = 4; // coincidencia más corta que se codifica: con menos no compensan los dos bytes del desplazamiento
    constexpr std::size_t MAX_OFFSET = 65535; // el desplazamiento ocupa dos bytes
    constexpr std::size_t NIBBLE = 15; // valor de un medio byte del testigo que anuncia bytes de longitud detrás
    constexpr int HASH_BITS = 14; // 16384 posiciones recordadas: 64 KB de tabla por llamada
    constexpr unsigned char RAW = 0; // cuerpo de trama con el mensaje tal cual
    constexpr unsigned char PACKED = 1; // cuerpo de trama con el tamaño original y un bloque comprimido
    constexpr std::size_t PACKED_HEADER = 5; // marca y tamaño original de un cuerpo comprimido

    std::uint32_t Read32(const unsigned char *at) {
      std::uint32_t value = 0;
      std::memcpy(&value, at, sizeof value); // lectura sin alinear; el orden de bytes da igual porque solo se compara
      return value;
    }

    // Multiplicación de Knuth: reparte bien cuatro bytes de texto en la tabla.
    std::size_t Hash(std::uint32_t value) { return (value * 2654435761u) >> (32 - HASH_BITS); }

    // Longitud que no cabe en el testigo: bytes de 255 y un último menor que 255.
    void PutLength(std::string &out, std::size_t length) {
      for (; length >= 255; length -= 255) {
        out.push_back(static_cast<char>(255));
      }
      out.push_back(static_cast<char>(length));
    }

    // Testigo (literales en el medio byte alto, coincidencia - 4 en el bajo), literales, desplazamiento little-endian y resto de la coincidencia.
    void PutSequence(std::string &out, const unsigned char *literals, std::size_t literalCount, std::size_t offset, std::size_t matchLength) {
      const std::size_t literalCode = std::min(literalCount, NIBBLE);
      const std::size_t matchCode = matchLength == 0 ? 0 : std::min(matchLength - MIN_MATCH, NIBBLE);
      out.push_back(static_cast<char>((literalCode << 4) | matchCode));
      if (literalCount >= NIBBLE) {
        PutLength(out, literalCount - NIBBLE);
      }
      out.append(reinterpret_cast<const char *>(literals), literalCount);
      if (matchLength == 0) {
        return; // la última secuencia solo lleva literales: el bloque termina con ellos
      }
      out.push_back(static_cast<char>(offset & 0xFF));
      out.push_back(static_cast<char>(offset >> 8));
      if (matchLength - MIN_MATCH >= NIBBLE) {
        PutLength(out, matchLength - MIN_MATCH - NIBBLE);
      }
    }

    // Suma los bytes de longitud a length; false si el bloque se acaba antes o la longitud pasa de limit.
    bool GetLength(std::string_view block, std::size_t &position, std::size_t &length, std::size_t limit) {
      while (position < block.size()) {
        const auto byte = static_cast<unsigned char>(block[position++]);
        length += byte;
        if (length > limit) {
          return false; // ninguna longitud válida supera lo que falta por escribir
        }
        if (byte != 255) {
          return true;
        }
      }
      return false;
    }

    std::size_t ReadBigEndian32(std::string_view bytes) {
      std::size_t value = 0;
      for (std::size_t i = 0; i < 4; ++i) {
        value = (value << 8) | static_cast<unsigned char>(bytes[i]);
      }
      return value;
    }
  } // namespace

  std::string Compress(std::string_view input) {
    std::string out;
    const std::size_t size = input.size();
    if (size == 0) {
      return out;
    }
    out.reserve(size + size / 255 + 16); // el peor caso: todo literales con sus bytes de longitud
    const auto *source = reinterpret_cast<const unsigned char *>(input.data());
    std::size_t anchor = 0; // primer byte aún no escrito
    // Las posiciones se guardan + 1 en 32 bits (0 es «vacía»); una entrada mayor se guarda entera como literales.
    if (size >= MIN_MATCH && size < std::numeric_limits<std::uint32_t>::max()) {
      std::vector<std::uint32_t> table(std::size_t(1) << HASH_BITS, 0);
      std::size_t position = 0;
      while (position + MIN_MATCH <= size) {
        const std::uint32_t value = Read32(source + position);
        std::uint32_t &slot = table[Hash(value)];
        const std::size_t candidate = slot;
        slot = static_cast<std::uint32_t>(position + 1);
        if (candidate == 0 || position - (candidate - 1) > MAX_OFFSET || Read32(source + candidate - 1) != value) {
          ++position;
          continue;
        }
        const std::size_t from = candidate - 1;
        std::size_t length = MIN_MATCH;
        while (position + length < size && source[from + length] == source[position + length]) {
          ++length;
        }
        PutSequence(out, source + anchor, position - anchor, position - from, length);
        position += length;
        anchor = position;
        if (position >= 2 && position - 2 + MIN_MATCH <= size) {
          table[Hash(Read32(source + position - 2))] = static_cast<std::uint32_t>(position - 1); // la cola de la coincidencia también sirve de origen
        }
      }
    }
    PutSequence(out, source + anchor, size - anchor, 0, 0);
    return out;
  }

  std::optional<std::string> Decompress(std::string_view block, std::size_t originalSize, std::size_t limit) {
    if (originalSize > limit) {
      return std::nullopt; // el tamaño anunciado se comprueba antes de reservar memoria: sin bombas de descompresión
    }
    std::string out;
    out.reserve(originalSize);
    std::size_t position = 0;
    bool ended = block.empty(); // un bloque termina siempre con una secuencia de solo literales: si no, está cortado
    while (position < block.size()) {
      const auto token = static_cast<unsigned char>(block[position++]);
      std::size_t literals = token >> 4;
      if (literals == NIBBLE && !GetLength(block, position, literals, originalSize)) {
        return std::nullopt;
      }
      if (literals > block.size() - position || literals > originalSize - out.size()) {
        return std::nullopt;
      }
      out.append(block.data() + position, literals);
      position += literals;
      if (position == block.size()) {
        ended = true; // la última secuencia acaba con sus literales
        break;
      }
      if (block.size() - position < 2) {
        return std::nullopt;
      }
      const std::size_t offset = static_cast<unsigned char>(block[position]) | (std::size_t(static_cast<unsigned char>(block[position + 1])) << 8);
      position += 2;
      if (offset == 0 || offset > out.size()) {
        return std::nullopt; // apunta antes del principio de lo descomprimido
      }
      std::size_t length = (token & NIBBLE) + MIN_MATCH;
      if ((token & NIBBLE) == NIBBLE && !GetLength(block, position, length, originalSize)) {
        return std::nullopt;
      }
      if (length > originalSize - out.size()) {
        return std::nullopt;
      }
      const std::size_t start = out.size();
      out.resize(start + length);
      char *data = out.data();
      if (offset >= length) {
        std::memcpy(data + start, data + start - offset, length);
      } else {
        for (std::size_t i = 0; i < length; ++i) {
          data[start + i] = data[start - offset + i]; // se solapa con lo que escribe: repite el patrón byte a byte
        }
      }
    }
    if (!ended || out.size() != originalSize) {
      return std::nullopt;
    }
    return out;
  }

  std::string PackMessage(std::string_view message) {
    if (message.size() > CompressThreshold && message.size() <= std::numeric_limits<std::uint32_t>::max()) {
      const std::string block = Compress(message);
      if (block.size() + PACKED_HEADER < message.size() + 1) { // solo si ahorra algo frente al cuerpo sin comprimir
        std::string payload;
        payload.reserve(block.size() + PACKED_HEADER);
        payload.push_back(static_cast<char>(PACKED));
        const std::size_t size = message.size();
        for (int shift = 24; shift >= 0; shift -= 8) {
          payload.push_back(static_cast<char>((size >> shift) & 0xFF));
        }
        payload += block;
        return payload;
      }
    }
    std::string payload;
    payload.reserve(message.size() + 1);
    payload.push_back(static_cast<char>(RAW));
    payload.append(message);
    return payload;
  }

  std::optional<std::string> UnpackMessage(std::string_view payload, std::size_t limit) {
    if (payload.empty()) {
      return std::nullopt;
    }
    const auto kind = static_cast<unsigned char>(payload.front());
    if (kind == RAW) {
      if (payload.size() - 1 > limit) {
        return std::nullopt;
      }
      return std::string(payload.substr(1));
    }
    if (kind == PACKED && payload.size() >= PACKED_HEADER) {
      return Decompress(payload.substr(PACKED_HEADER), ReadBigEndian32(payload.substr(1, 4)), limit);
    }
    return std::nullopt;
  }
} // namespace Network
