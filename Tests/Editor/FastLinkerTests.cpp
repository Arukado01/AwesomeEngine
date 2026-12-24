// Juego y editor llevan la firma de su enlazador.
#include "TestSupport.h"

#include <windows.h>

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>

namespace {
  namespace fs = std::filesystem;

  // Versión del enlazador en la cabecera PE.
  std::pair<int, int> LinkerVersion(const fs::path &exe) {
    std::array<char, 4096> header{};
    std::ifstream file(exe, std::ios::binary);
    if (!file.read(header.data(), static_cast<std::streamsize>(header.size()))) {
      return {-1, -1};
    }
    IMAGE_DOS_HEADER dos{};
    std::memcpy(&dos, header.data(), sizeof(dos));
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0 ||
        static_cast<std::size_t>(dos.e_lfanew) + sizeof(IMAGE_NT_HEADERS64) > header.size()) {
      return {-1, -1};
    }
    IMAGE_NT_HEADERS64 nt{};
    std::memcpy(&nt, header.data() + dos.e_lfanew, sizeof(nt));
    if (nt.Signature != IMAGE_NT_SIGNATURE) {
      return {-1, -1};
    }
    return {nt.OptionalHeader.MajorLinkerVersion, nt.OptionalHeader.MinorLinkerVersion};
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  // AE_TEST_LINKER dice qué enlazador se eligió.
  const bool lld = std::string_view(AE_TEST_LINKER) == "lld";
  for (const std::string_view exe : {std::string_view(AE_TEST_ROOT_GAME), std::string_view(AE_TEST_ROOT_EDITOR)}) {
    const auto [major, minor] = LinkerVersion(fs::path(std::u8string(exe.begin(), exe.end())));
    std::printf("%.*s: enlazador %d.%d, se esperaba %s\n", static_cast<int>(exe.size()), exe.data(), major, minor, lld ? "lld" : "GNU ld");
    if (lld) {
      EXPECT_TRUE(major == 14 && minor == 0);
    } else {
      EXPECT_TRUE(major == 2);
    }
  }
  return TestSupport::Result();
}
