#include "Managers/CursorManager.h"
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

  // 5. Lo cargado, para las herramientas (4C.8): solo lo que entró en la caché, ordenado y sin cargar nada al consultar.
  {
    TestSupport::TempWorkspace workspace("ae_resource_tests");
    const fs::path content = workspace.Content();
    fs::create_directories(content / "Textures" / "Isla");
    fs::create_directories(content / "Sounds");
    fs::create_directories(content / "Fonts");
    ResourceManager resources;
    EXPECT_TRUE(resources.Loaded().textures.empty() && resources.Loaded().sounds.empty() && resources.Loaded().fonts.empty());

    WriteValidPng(content / "Textures" / "zeta.png", {1, 1});
    WriteValidPng(content / "Textures" / "Isla" / "mar.png", {1, 1});
    WriteGarbage(content / "Textures" / "rota.png");
    WriteValidWav(content / "Sounds" / "click.wav");
    CopyTestFont(content / "Fonts" / "ui.otf");
    EXPECT_TRUE(resources.FetchTexture("zeta.png") != nullptr);
    EXPECT_TRUE(resources.FetchTexture("Isla/mar.png") != nullptr);
    EXPECT_TRUE(resources.FetchTexture("rota.png") == nullptr); // un fallo no entra en la lista
    EXPECT_TRUE(resources.FetchTexture("falta.png") == nullptr);
    EXPECT_TRUE(resources.AcquireSound("click.wav") != nullptr);
    EXPECT_TRUE(resources.FetchFont("ui.otf") != nullptr);
    EXPECT_FALSE(resources.FetchMusic("tema.ogg").has_value()); // las músicas no se guardan, tampoco las que fallan

    const LoadedResources loaded = resources.Loaded();
    EXPECT_TRUE(loaded.textures == std::vector<std::string>({"Isla/mar.png", "zeta.png"}));
    EXPECT_TRUE(loaded.sounds == std::vector<std::string>({"click.wav"}));
    EXPECT_TRUE(loaded.fonts == std::vector<std::string>({"ui.otf"}));
  }

  // 6. El cursor del motor usa su propia textura si la carpeta la tiene y, si no, el icono: un proyecto con su icono de
  //    ventana no cambia el cursor. Una carpeta con ese nombre no cuenta.
  {
    TestSupport::TempWorkspace workspace("ae_resource_tests");
    const fs::path textures = workspace.Content() / "Textures";
    fs::create_directories(textures);
    EXPECT_TRUE(CursorTextureName() == "Icon.png"); // sin ninguna de las dos
    WriteValidPng(textures / "Icon.png", {4, 4});
    EXPECT_TRUE(CursorTextureName() == "Icon.png");
    WriteValidPng(textures / "Cursor.png", {8, 2});
    EXPECT_TRUE(CursorTextureName() == "Cursor.png" && CursorTextureName(textures) == "Cursor.png");
    ResourceManager resources;
    const sf::Texture *cursor = resources.FetchTexture(CursorTextureName());
    EXPECT_TRUE(cursor != nullptr && cursor->getSize() == sf::Vector2u(8, 2)); // la del cursor, no la del icono
    EXPECT_TRUE(CursorTextureName(workspace.Content()) == "Icon.png"); // en otra carpeta no la hay
    fs::remove(textures / "Cursor.png");
    fs::create_directories(textures / "Cursor.png");
    EXPECT_TRUE(CursorTextureName() == "Icon.png");
  }

  return TestSupport::Result();
}
