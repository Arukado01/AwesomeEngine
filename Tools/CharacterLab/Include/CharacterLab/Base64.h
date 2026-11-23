#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Base64 estándar (RFC 4648, con relleno): las imágenes de las capas viajan como texto dentro del JSON del borrador.
namespace AeCharacterLab {
  std::string EncodeBase64(std::span<const std::uint8_t> bytes);
  // Estricta: solo el alfabeto estándar, longitud múltiplo de cuatro y relleno correcto; vacío si algo no cuadra.
  std::optional<std::vector<std::uint8_t>> DecodeBase64(std::string_view text);
} // namespace AeCharacterLab
