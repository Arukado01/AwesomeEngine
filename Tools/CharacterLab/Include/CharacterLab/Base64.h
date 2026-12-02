#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Base64 estándar para guardar capas en el JSON.
namespace AeCharacterLab {
  std::string EncodeBase64(std::span<const std::uint8_t> bytes);
  // Descodifica estricta, vacío si algo no cuadra.
  std::optional<std::vector<std::uint8_t>> DecodeBase64(std::string_view text);
} // namespace AeCharacterLab
