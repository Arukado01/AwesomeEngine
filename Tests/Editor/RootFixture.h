#pragma once

// Raíces de prueba para Explorador, Contenido y Detalles.
#include "ProjectGenerator/Cli.h"
#include "ProjectGenerator/Text.h"

#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Graphics/Image.hpp>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace RootFixture {
  namespace fs = std::filesystem;

  inline const fs::path CATALOG = AeProject::Text::PathFromUtf8(AE_TEST_CATALOG_DIR);

  inline std::string Read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  inline void Write(const fs::path &file, const std::string &bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }

  // Rutas y bytes de una carpeta, sin seguir enlaces.
  inline std::map<std::string, std::string> Snapshot(const fs::path &root) {
    std::map<std::string, std::string> files;
    if (!fs::exists(root)) {
      return files;
    }
    for (auto it = fs::recursive_directory_iterator(root); it != fs::recursive_directory_iterator(); ++it) {
      if (it->is_regular_file()) {
        files[AeProject::Text::PathToUtf8(it->path().lexically_relative(root))] = Read(it->path());
      }
    }
    return files;
  }

  inline int Cli(std::vector<std::string> arguments) {
    std::ostringstream out, err;
    arguments.insert(arguments.begin() + 1, {"--catalog", AeProject::Text::PathToUtf8(CATALOG)});
    const int code = AeProject::RunCli(arguments, AeProject::CliDefaults{CATALOG, {"AE_ENABLE_LAN=OFF"}}, out, err);
    if (code != 0) {
      std::fprintf(stderr, "ae-project %s: %s%s\n", arguments.front().c_str(), out.str().c_str(), err.str().c_str());
    }
    return code;
  }

  inline void Png(const fs::path &file, unsigned width, unsigned height, std::uint8_t shade) {
    sf::Image image(sf::Vector2u(width, height), sf::Color(shade, static_cast<std::uint8_t>(255 - shade), 40));
    image.setPixel({0, 0}, sf::Color::White); // esquina distinta para comparar píxel a píxel
    fs::create_directories(file.parent_path());
    (void)image.saveToFile(file);
  }

  inline void Wav(const fs::path &file, unsigned sampleRate, unsigned channels, std::size_t frames) {
    std::vector<std::int16_t> samples(frames * channels);
    for (std::size_t i = 0; i < samples.size(); ++i) {
      samples[i] = static_cast<std::int16_t>((i % 100) * 300);
    }
    std::vector<sf::SoundChannel> map = channels == 1 ? std::vector<sf::SoundChannel>{sf::SoundChannel::Mono}
                                                      : std::vector<sf::SoundChannel>{sf::SoundChannel::FrontLeft, sf::SoundChannel::FrontRight};
    sf::SoundBuffer buffer(samples.data(), samples.size(), channels, sampleRate, map);
    fs::create_directories(file.parent_path());
    (void)buffer.saveToFile(file);
  }

  // Unión de Windows, que no pide administrador.
  inline bool Junction(const fs::path &link, const fs::path &target) {
    fs::create_directories(link.parent_path());
    const std::string command = "cmd /c mklink /J \"" + link.string() + "\" \"" + target.string() + "\" >nul 2>nul";
    return std::system(command.c_str()) == 0 && fs::exists(link);
  }

  struct Layout {
    fs::path root; // la raíz
    fs::path outside; // destino del enlace, fuera de la raíz
  };

  // Isla y Faro con assets de cada origen.
  inline Layout Build(const fs::path &base) {
    Layout layout{base / "Archipielago", base / "fuera"};
    const std::string root = AeProject::Text::PathToUtf8(layout.root);
    (void)Cli({"create", "--root", root, "--id", "Isla", "--profile", "minimal@1", "--part", "Rules", "--title", "Isla del tesoro"});
    (void)Cli({"create", "--root", root, "--id", "Faro", "--profile", "minimal@1", "--hidden"});
    Png(layout.root / "Content" / "Textures" / "Isla" / "Palmera.png", 12, 8, 10);
    Png(layout.root / "Content" / "Textures" / "Compartida.png", 4, 4, 120);
    Png(layout.root / "Content" / "Textures" / "Otra.png", 6, 3, 200);
    Wav(layout.root / "Content" / "Sounds" / "Ola.wav", 22050, 1, 2205);
    Wav(layout.root / "Content" / "Musics" / "Tema.wav", 44100, 2, 8820);
    // Isla nombra música y textura compartida, Faro solo esta.
    const fs::path islaConfig = layout.root / "Games" / "Include" / "Config" / "IslaConfig.h";
    Write(islaConfig, Read(islaConfig) + "\ninline const char *ISLA_MUSIC = \"Tema.wav\";\ninline const char *ISLA_SHARED = \"Textures/Compartida.png\";\n");
    const fs::path faroConfig = layout.root / "Games" / "Include" / "Config" / "FaroConfig.h";
    Write(faroConfig, Read(faroConfig) + "\ninline const char *FARO_SHARED = \"Compartida.png\";\n");
    Write(layout.root / "Games" / "Source" / "Isla" / "Ayuda.cpp", "// archivo propio de Isla fuera de sus pares\n");
    Write(layout.root / "README.md", "# Archipiélago\n");
    Write(layout.root / "Tests" / "IslaTests.cpp", "int main() { return 0; }\n");
    Write(layout.root / "Build" / "CMakeCache.txt", "CMAKE_PROJECT_NAME:STATIC=Isla\n"); // la compilación no se muestra
    Write(layout.root / "Games" / "Projects" / ".ae-journal" / "viejo.json", "{}"); // los internos del generador tampoco
    Write(layout.outside / "secreto.txt", "fuera de la raíz\n");
    (void)Junction(layout.root / "Content" / "Externa", layout.outside);
    return layout;
  }
} // namespace RootFixture
