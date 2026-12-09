#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

// Compresión de los mensajes del transporte: un códec LZ77 propio (secuencias al estilo de LZ4), sin dependencias.
namespace Network {
  // Solo se intenta comprimir lo que pasa de este tamaño: los mensajes cortos no ganan nada.
  inline constexpr std::size_t CompressThreshold = 512;

  // Bloque comprimido de input; nunca falla. Un bloque vacío representa una entrada vacía.
  std::string Compress(std::string_view input);
  // Restaura un bloque: vacío si está dañado, si no da exactamente originalSize bytes o si originalSize supera limit (sin reservar nada antes de comprobarlo).
  std::optional<std::string> Decompress(std::string_view block, std::size_t originalSize, std::size_t limit);

  // Cuerpo de una trama con un mensaje: byte 0 sin comprimir, byte 1 comprimido con el tamaño original en 4 bytes big-endian delante del bloque.
  std::string PackMessage(std::string_view message);
  // Mensaje de un cuerpo de trama de datos (byte 0 o 1); vacío si el formato es otro, está dañado o el mensaje supera limit.
  std::optional<std::string> UnpackMessage(std::string_view payload, std::size_t limit);
} // namespace Network
