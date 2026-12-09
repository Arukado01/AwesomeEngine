// Código de sala (7B): ida y vuelta, lecturas tolerantes, comprobación y la forma IPv4 sin codificar.
#include "Network/LanTransport.h"
#include "Network/RoomCode.h"
#include "TestSupport.h"

#include <cctype>
#include <cstdlib>
#include <string>
#include <utility>

namespace {
  constexpr std::string_view ALPHABET = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

  bool Decodes(std::string_view text, std::string_view address, std::uint16_t port) {
    const auto decoded = Network::DecodeRoomCode(text);
    const bool same = decoded && decoded->first == address && decoded->second == port;
    if (!same) {
      std::fprintf(stderr, "  '%.*s' no da %.*s:%u\n", static_cast<int>(text.size()), text.data(), static_cast<int>(address.size()), address.data(), port);
    }
    return same;
  }

  // Solo los símbolos, sin guiones.
  std::string Symbols(const std::string &code) {
    std::string symbols;
    for (const char c : code) {
      if (c != '-') {
        symbols.push_back(c);
      }
    }
    return symbols;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // 1. Ida y vuelta con la forma XXXX-XXXX-XXXX y solo símbolos del alfabeto.
  const std::pair<std::string, std::uint16_t> rooms[] = {
      {"192.168.1.23", 55031}, {"10.0.0.1", 1}, {"203.0.113.7", 40123}, {"255.255.255.255", 65535}, {"0.0.0.0", 80}, {"100.64.12.200", 55031}};
  for (const auto &[address, port] : rooms) {
    const std::string code = Network::EncodeRoomCode(address, port);
    EXPECT_TRUE(code.size() == 14 && code[4] == '-' && code[9] == '-');
    for (const char c : Symbols(code)) {
      EXPECT_TRUE(ALPHABET.find(c) != std::string_view::npos);
    }
    EXPECT_TRUE(Decodes(code, address, port));
  }
  EXPECT_TRUE(Network::EncodeRoomCode("192.168.1.23", 55031) != Network::EncodeRoomCode("192.168.1.23", 55032));
  EXPECT_TRUE(Network::EncodeRoomCode("192.168.1.23", 55031) == Network::EncodeRoomCode("192.168.1.23", 55031)); // determinista

  // 2. Lecturas tolerantes: minúsculas, sin guiones, con espacios, y I/L por 1 y O por 0.
  {
    const std::string code = Network::EncodeRoomCode("192.168.1.23", 55031);
    std::string lower = code;
    for (char &c : lower) {
      c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    EXPECT_TRUE(Decodes(lower, "192.168.1.23", 55031));
    EXPECT_TRUE(Decodes(Symbols(code), "192.168.1.23", 55031));
    EXPECT_TRUE(Decodes("  " + code.substr(0, 4) + " " + code.substr(5, 4) + " " + code.substr(10) + "  ", "192.168.1.23", 55031));
    // Un código con unos y ceros se lee igual escrito con I, l y O.
    bool misreadChecked = false;
    for (std::uint16_t port = 1; port < 400 && !misreadChecked; ++port) {
      const std::string candidate = Network::EncodeRoomCode("10.1.0.1", port);
      if (candidate.find('1') == std::string::npos || candidate.find('0') == std::string::npos) {
        continue;
      }
      std::string misread = candidate;
      bool upper = true;
      for (char &c : misread) {
        if (c == '1') {
          c = upper ? 'I' : 'l';
          upper = !upper;
        } else if (c == '0') {
          c = upper ? 'O' : 'o';
        }
      }
      EXPECT_TRUE(Decodes(misread, "10.1.0.1", port));
      misreadChecked = true;
    }
    EXPECT_TRUE(misreadChecked);
  }

  // 3. Comprobación: cualquier símbolo cambiado y cualquier par de vecinos distintos intercambiado se rechazan.
  {
    const std::string symbols = Symbols(Network::EncodeRoomCode("192.168.1.23", 55031));
    std::size_t tried = 0;
    for (std::size_t at = 0; at < symbols.size(); ++at) {
      for (const char replacement : ALPHABET) {
        if (replacement == symbols[at]) {
          continue;
        }
        std::string wrong = symbols;
        wrong[at] = replacement;
        EXPECT_FALSE(Network::DecodeRoomCode(wrong).has_value());
        ++tried;
      }
      if (at + 1 < symbols.size() && symbols[at] != symbols[at + 1]) {
        std::string swapped = symbols;
        std::swap(swapped[at], swapped[at + 1]);
        EXPECT_FALSE(Network::DecodeRoomCode(swapped).has_value());
      }
    }
    EXPECT_TRUE(tried == 12 * 31);
  }

  // 4. Formas que no son un código: longitud distinta, U, signos y vacío.
  {
    const std::string symbols = Symbols(Network::EncodeRoomCode("192.168.1.23", 55031));
    EXPECT_FALSE(Network::DecodeRoomCode(symbols.substr(0, 11)).has_value());
    EXPECT_FALSE(Network::DecodeRoomCode(symbols + "0").has_value());
    std::string withU = symbols;
    withU[3] = 'U';
    EXPECT_FALSE(Network::DecodeRoomCode(withU).has_value());
    EXPECT_FALSE(Network::DecodeRoomCode("ABCD-EFGH-JK!M").has_value());
    EXPECT_FALSE(Network::DecodeRoomCode("").has_value());
    EXPECT_FALSE(Network::DecodeRoomCode("   ").has_value());
  }

  // 5. IPv4 sin codificar: sin puerto, el de siempre; con puerto, ese; espacios alrededor fuera; ceros a la izquierda leídos en decimal.
  {
    EXPECT_TRUE(Decodes("192.168.1.5", "192.168.1.5", Network::DefaultPort));
    EXPECT_TRUE(Decodes("192.168.1.5:40000", "192.168.1.5", 40000));
    EXPECT_TRUE(Decodes(" 10.0.0.2:80 ", "10.0.0.2", 80));
    EXPECT_TRUE(Decodes("010.000.000.001:00080", "10.0.0.1", 80));
    for (const char *wrong : {"1.2.3.4:0", "1.2.3.4:65536", "1.2.3.4:", "1.2.3", "1.2.3.4.5", "256.0.0.1", "a.b.c.d", "1.2.3.4:8x", "1..3.4", "0x7f.0.0.1",
                              "1.2.3.4:123456", "-1.2.3.4"}) {
      EXPECT_FALSE(Network::DecodeRoomCode(wrong).has_value());
    }
  }

  // 6. Lo que no se puede codificar: una dirección mal escrita o el puerto 0.
  {
    EXPECT_TRUE(Network::EncodeRoomCode("", 55031).empty());
    EXPECT_TRUE(Network::EncodeRoomCode("1.2.3.4.5", 55031).empty());
    EXPECT_TRUE(Network::EncodeRoomCode("equipo.local", 55031).empty());
    EXPECT_TRUE(Network::EncodeRoomCode("192.168.1.23", 0).empty());
  }

  return TestSupport::Result();
}
