#include "Managers/ResourceManager.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Audio/SoundChannel.hpp>
#include <SFML/Graphics/Image.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;

  // Archivo con extensión correcta pero contenido inservible (recurso dañado).
  void WriteGarbage(const fs::path &path) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << "esto no es un recurso valido";
    EXPECT_TRUE(out.good());
  }

  // Genera un PNG válido del tamaño pedido: simula el asset ya reparado.
  void WriteValidPng(const fs::path &path, sf::Vector2u size) {
    const sf::Image image(size, sf::Color::Red);
    EXPECT_TRUE(image.saveToFile(path));
  }

  // 10 ms de silencio mono a 44,1 kHz: el WAV válido más pequeño que necesitamos.
  void WriteValidWav(const fs::path &path) {
    const std::vector<std::int16_t> samples(441, 0);
    sf::SoundBuffer buffer;
    EXPECT_TRUE(buffer.loadFromSamples(samples.data(), samples.size(), 1, 44100, {sf::SoundChannel::Mono}));
    EXPECT_TRUE(buffer.saveToFile(path));
  }

  // Copia la fuente real del proyecto para probar la carga con un archivo válido.
  void CopyTestFont(const fs::path &destination) {
    fs::copy_file(AE_TEST_FONT_PATH, destination, fs::copy_options::overwrite_existing);
  }
} // namespace

int main() {
  // 1. Textura: cada fallo devuelve nullptr y, al reparar el archivo, el reintento funciona.
  {
    TestSupport::TempWorkspace workspace("ae_resource_tests");
    const fs::path textures = workspace.Content() / "Textures";
    fs::create_directories(textures);
    ResourceManager resources;

    EXPECT_TRUE(resources.FetchTexture("hero.png") == nullptr); // no existe
    EXPECT_TRUE(resources.FetchTexture("hero.png") == nullptr); // sigue sin existir

    WriteGarbage(textures / "hero.png");
    EXPECT_TRUE(resources.FetchTexture("hero.png") == nullptr); // dañado

    WriteValidPng(textures / "hero.png", {8, 4});
    sf::Texture *texture = resources.FetchTexture("hero.png"); // reparado
    EXPECT_TRUE(texture != nullptr);
    if (texture) {
      EXPECT_TRUE(texture->getSize() == sf::Vector2u(8, 4));
    }
  }

  // 2. Identidad: el mismo nombre entrega siempre el mismo puntero, aunque entren muchos recursos más.
  {
    TestSupport::TempWorkspace workspace("ae_resource_tests");
    const fs::path textures = workspace.Content() / "Textures";
    fs::create_directories(textures);
    ResourceManager resources;

    WriteValidPng(textures / "base.png", {2, 2});
    const sf::Texture *first = resources.FetchTexture("base.png");
    EXPECT_TRUE(first != nullptr);

    for (int i = 0; i < 64; ++i) { // suficientes inserciones para forzar varios rehash del mapa
      const std::string name = "extra" + std::to_string(i) + ".png";
      WriteValidPng(textures / name, {1, 1});
      EXPECT_TRUE(resources.FetchTexture(name) != nullptr);
    }
    EXPECT_TRUE(resources.FetchTexture("base.png") == first);

    fs::remove(textures / "base.png"); // ya está en caché: no vuelve a leer el disco
    EXPECT_TRUE(resources.FetchTexture("base.png") == first);
    if (first) {
      EXPECT_TRUE(first->getSize() == sf::Vector2u(2, 2));
    }
  }

  // 3. Fuente: mismo contrato que la textura, y la fuente publicada sigue generando glifos.
  {
    TestSupport::TempWorkspace workspace("ae_resource_tests");
    const fs::path fonts = workspace.Content() / "Fonts";
    fs::create_directories(fonts);
    ResourceManager resources;

    EXPECT_TRUE(resources.FetchFont("ui.otf") == nullptr);
    EXPECT_TRUE(resources.FetchFont("ui.otf") == nullptr);

    WriteGarbage(fonts / "ui.otf");
    EXPECT_TRUE(resources.FetchFont("ui.otf") == nullptr);

    CopyTestFont(fonts / "ui.otf");
    sf::Font *font = resources.FetchFont("ui.otf");
    EXPECT_TRUE(font != nullptr);
    if (font) {
      EXPECT_FALSE(font->getInfo().family.empty());
      // Pide un glifo real: comprueba que FreeType sigue leyendo el archivo tras publicar la fuente.
      EXPECT_TRUE(font->getGlyph(U'A', 32, false).advance > 0.f);
    }

    for (int i = 0; i < 16; ++i) {
      const std::string name = "copy" + std::to_string(i) + ".otf";
      CopyTestFont(fonts / name);
      EXPECT_TRUE(resources.FetchFont(name) != nullptr);
    }
    EXPECT_TRUE(resources.FetchFont("ui.otf") == font);
    if (font) {
      EXPECT_TRUE(font->getGlyph(U'g', 48, true).advance > 0.f); // tamaño nuevo: vuelve a leer
    }
  }

  // 4. Sonido: ya cumplía el contrato; queda como regresión.
  {
    TestSupport::TempWorkspace workspace("ae_resource_tests");
    const fs::path sounds = workspace.Content() / "Sounds";
    fs::create_directories(sounds);
    ResourceManager resources;

    EXPECT_TRUE(resources.FetchSound("click.wav") == nullptr);
    EXPECT_TRUE(resources.AcquireSound("click.wav") == nullptr);

    WriteValidWav(sounds / "click.wav");
    const auto buffer = resources.AcquireSound("click.wav");
    EXPECT_TRUE(buffer != nullptr);
    EXPECT_TRUE(resources.FetchSound("click.wav") == buffer.get());
  }

  return TestSupport::Result();
}
