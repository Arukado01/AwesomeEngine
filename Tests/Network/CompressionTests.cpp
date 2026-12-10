// Códec de los mensajes del transporte (7B): ida y vuelta, tamaños límite y entradas dañadas, sin red.
#include "Network/Compression.h"
#include "TestSupport.h"

#include <cstdint>
#include <cstdlib>
#include <random>
#include <string>

namespace {
  constexpr std::size_t LIMIT = 512 * 1024; // el límite por defecto de un mensaje del transporte

  // Ida y vuelta de un bloque; devuelve el tamaño comprimido.
  std::size_t RoundTrip(const std::string &input) {
    const std::string block = Network::Compress(input);
    const auto back = Network::Decompress(block, input.size(), LIMIT);
    EXPECT_TRUE(back.has_value() && *back == input);
    // Lo incompresible crece como mucho un byte de longitud cada 255 y un testigo.
    EXPECT_TRUE(block.size() <= input.size() + input.size() / 255 + 16);
    return block.size();
  }

  std::string Random(std::size_t size, unsigned seed) {
    std::mt19937 generator(seed);
    std::string bytes(size, '\0');
    for (char &byte : bytes) {
      byte = static_cast<char>(generator() & 0xFF);
    }
    return bytes;
  }

  // Una instantánea JSON como las del juego: claves repetidas y números que cambian.
  std::string Snapshot(std::size_t bytes) {
    std::string json = "{\"tick\":1234,\"entities\":[";
    for (std::size_t i = 0; json.size() < bytes; ++i) {
      json += "{\"id\":" + std::to_string(i) + ",\"x\":" + std::to_string((i * 37) % 1000) + ".5,\"y\":" + std::to_string((i * 91) % 700) +
              ".25,\"state\":\"patrol\",\"visible\":true},";
    }
    json.resize(bytes);
    return json;
  }

  // Bloque a mano: un testigo, sus literales y, si hay coincidencia, su desplazamiento y su longitud extendida.
  std::string Block(std::initializer_list<unsigned char> bytes) { return std::string(bytes.begin(), bytes.end()); }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // 1. Vacío: el bloque vacío vuelve a dar vacío y no puede anunciar otro tamaño.
  {
    EXPECT_TRUE(Network::Compress("").empty());
    EXPECT_TRUE(Network::Decompress("", 0, LIMIT) == std::string());
    EXPECT_FALSE(Network::Decompress("", 1, LIMIT).has_value());
  }

  // 2. Aleatorio: incompresible, vuelve igual en todos los tamaños frontera del formato (15 y 255 literales, 4 bytes de coincidencia).
  for (const std::size_t size : {1u, 3u, 4u, 5u, 14u, 15u, 16u, 254u, 255u, 256u, 269u, 270u, 271u, 1000u, 65535u, 65536u, 70000u}) {
    RoundTrip(Random(size, static_cast<unsigned>(size)));
  }

  // 3. Repetitivo: un byte, un patrón que se solapa con su copia y JSON; vuelven igual y comprimen mucho.
  {
    EXPECT_TRUE(RoundTrip(std::string(100000, 'a')) < 1000);
    std::string pattern;
    for (int i = 0; i < 20000; ++i) {
      pattern += "abc";
    }
    EXPECT_TRUE(RoundTrip(pattern) < 1000);
    const std::string snapshot = Snapshot(70 * 1024);
    EXPECT_TRUE(RoundTrip(snapshot) * 3 < snapshot.size()); // una instantánea típica queda en menos de un tercio
  }

  // 4. Coincidencia a 65535 bytes, el desplazamiento más largo que cabe; a 65536 ya no se usa y también vuelve igual.
  for (const std::size_t gap : {65535u, 65536u}) {
    const std::string marker = Random(64, 7);
    RoundTrip(marker + Random(gap - marker.size(), 8) + marker);
  }

  // 5. Tamaño máximo: exactamente el límite pasa; un byte más se rechaza antes de reservar nada.
  {
    const std::string biggest = Snapshot(LIMIT);
    const std::string block = Network::Compress(biggest);
    EXPECT_TRUE(Network::Decompress(block, LIMIT, LIMIT) == biggest);
    EXPECT_FALSE(Network::Decompress(Network::Compress(Snapshot(LIMIT + 1)), LIMIT + 1, LIMIT).has_value());
    RoundTrip(Random(LIMIT, 11));
  }

  // 6. Dañados: desplazamiento cero o antes del principio, literales o longitudes que se salen, bloques cortados y tamaños que no cuadran.
  {
    // Un literal, 4 copias y la secuencia final de literales (vacía): el bloque válido de referencia.
    EXPECT_TRUE(Network::Decompress(Block({0x10, 'a', 0x01, 0x00, 0x00}), 5, LIMIT) == std::string("aaaaa"));
    EXPECT_FALSE(Network::Decompress(Block({0x10, 'a', 0x01, 0x00}), 5, LIMIT).has_value()); // sin la secuencia final: cortado
    EXPECT_FALSE(Network::Decompress(Block({0x10, 'a', 0x00, 0x00, 0x00}), 5, LIMIT).has_value()); // desplazamiento 0
    EXPECT_FALSE(Network::Decompress(Block({0x10, 'a', 0x02, 0x00, 0x00}), 5, LIMIT).has_value()); // apunta antes del primer byte
    EXPECT_FALSE(Network::Decompress(Block({0x30, 'a', 'b'}), 3, LIMIT).has_value()); // anuncia 3 literales y trae 2
    EXPECT_FALSE(Network::Decompress(Block({0x10, 'a', 0x01}), 5, LIMIT).has_value()); // desplazamiento cortado
    EXPECT_FALSE(Network::Decompress(Block({0xF0}), 15, LIMIT).has_value()); // falta la longitud extendida
    EXPECT_FALSE(Network::Decompress(Block({0x10, 'a', 0x01, 0x00, 0x00}), 4, LIMIT).has_value()); // da más de lo anunciado
    EXPECT_FALSE(Network::Decompress(Block({0x10, 'a', 0x01, 0x00, 0x00}), 6, LIMIT).has_value()); // da menos de lo anunciado
    EXPECT_FALSE(Network::Decompress(Block({0x00}), 1, LIMIT).has_value());
    const std::string block = Network::Compress(Snapshot(4096));
    for (std::size_t cut = 0; cut < block.size(); ++cut) {
      EXPECT_FALSE(Network::Decompress(block.substr(0, cut), 4096, LIMIT).has_value()); // ningún corte da el mensaje
    }
  }

  // 7. Bomba de descompresión (un literal y una coincidencia de 100 MB): se rechaza por el límite con su tamaño y en cuanto se pasa de uno pequeño.
  {
    std::string bomb = Block({0x1F, 'a', 0x01, 0x00});
    bomb.append(100 * 1024 * 1024 / 255, static_cast<char>(255));
    bomb.push_back(0);
    EXPECT_FALSE(Network::Decompress(bomb, 100 * 1024 * 1024, LIMIT).has_value());
    EXPECT_FALSE(Network::Decompress(bomb, 1000, LIMIT).has_value());
  }

  // 8. Bytes cambiados al azar: nunca se lee ni se escribe fuera, y lo que sale tiene justo el tamaño anunciado o nada.
  {
    const std::string original = Snapshot(8192);
    const std::string block = Network::Compress(original);
    std::mt19937 generator(42);
    for (int round = 0; round < 3000; ++round) {
      std::string damaged = block;
      const int changes = 1 + static_cast<int>(generator() % 4);
      for (int i = 0; i < changes; ++i) {
        damaged[generator() % damaged.size()] = static_cast<char>(generator() & 0xFF);
      }
      const auto result = Network::Decompress(damaged, original.size(), LIMIT);
      EXPECT_TRUE(!result || result->size() == original.size());
    }
  }

  // 9. Cuerpo de trama: corto sin comprimir, largo y repetitivo comprimido, largo y aleatorio sin comprimir; todos vuelven igual.
  {
    const std::string shortMessage = "{\"type\":\"ready\"}";
    const std::string packedShort = Network::PackMessage(shortMessage);
    EXPECT_TRUE(packedShort.size() == shortMessage.size() + 1 && packedShort[0] == 0);
    EXPECT_TRUE(Network::UnpackMessage(packedShort, LIMIT) == shortMessage);

    const std::string snapshot = Snapshot(70 * 1024);
    const std::string packed = Network::PackMessage(snapshot);
    EXPECT_TRUE(packed[0] == 1 && packed.size() < snapshot.size() / 3);
    EXPECT_TRUE(Network::UnpackMessage(packed, LIMIT) == snapshot);

    const std::string noise = Random(4096, 3);
    const std::string raw = Network::PackMessage(noise);
    EXPECT_TRUE(raw[0] == 0 && raw.size() == noise.size() + 1); // comprimir no ahorraba: va tal cual
    EXPECT_TRUE(Network::UnpackMessage(raw, LIMIT) == noise);

    const std::string threshold(Network::CompressThreshold, 'x');
    EXPECT_TRUE(Network::PackMessage(threshold)[0] == 0); // justo en el umbral no se intenta
    EXPECT_TRUE(Network::PackMessage(threshold + "x")[0] == 1);
  }

  // 10. Cuerpos inválidos: vacío, de otro tipo, comprimido sin cabecera, con un tamaño mayor que el límite o sin comprimir y demasiado largo.
  {
    EXPECT_FALSE(Network::UnpackMessage("", LIMIT).has_value());
    EXPECT_FALSE(Network::UnpackMessage(std::string("\x07hola", 5), LIMIT).has_value());
    EXPECT_FALSE(Network::UnpackMessage(std::string("\x01\x00\x00", 3), LIMIT).has_value());
    std::string declared = Network::PackMessage(Snapshot(70 * 1024));
    declared[1] = 0x7F; // el tamaño original pasa a ser de cientos de megas
    EXPECT_FALSE(Network::UnpackMessage(declared, LIMIT).has_value());
    EXPECT_FALSE(Network::UnpackMessage(Network::PackMessage(std::string(1000, 'z')), 999).has_value());
    EXPECT_FALSE(Network::UnpackMessage(std::string(1, '\0') + Random(LIMIT + 1, 5), LIMIT).has_value());
  }

  return TestSupport::Result();
}
