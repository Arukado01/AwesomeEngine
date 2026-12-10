#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

// Compresión LZ77 propia de los mensajes.
namespace Network {
  // Solo se comprime lo que pasa de este tamaño.
  inline constexpr std::size_t CompressThreshold = 512;

  // Comprime un bloque.
  std::string Compress(std::string_view input);
  // Descomprime un bloque, vacío si está dañado.
  std::optional<std::string> Decompress(std::string_view block, std::size_t originalSize, std::size_t limit);

  // Empaqueta un mensaje, comprimido si conviene.
  std::string PackMessage(std::string_view message);
  // Desempaqueta un mensaje, vacío si no es válido.
  std::optional<std::string> UnpackMessage(std::string_view payload, std::size_t limit);
} // namespace Network
