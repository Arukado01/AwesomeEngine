// Contenido y Detalles sin ventana (ED-14, 4C.2B): origen de cada asset, filtros, vista previa fiel al archivo, importar y
// asignar con el protocolo de 05 §6 y cambiar el menú, sin escribir nunca fuera de la raíz.
#include "Editor/ProjectView.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Publisher.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Graphics/Image.hpp>

#include <algorithm>
#include <cmath>
#include <sstream>

namespace {
  namespace fs = std::filesystem;
  using AeEditor::AssetOrigin;
  using AeEditor::AssetType;

  const AeEditor::AssetEntry *Asset(const std::vector<AeEditor::AssetEntry> &assets, const std::string &path) {
    const auto found = std::ranges::find_if(assets, [&path](const AeEditor::AssetEntry &asset) { return asset.path == path; });
    return found != assets.end() ? &*found : nullptr;
  }

  bool UsedAs(const AeEditor::AssetEntry *asset, const std::string &game, AssetOrigin origin) {
    const AeEditor::AssetUse *use = asset != nullptr ? AeEditor::UseBy(*asset, game) : nullptr;
    return use != nullptr && use->origin == origin;
  }

  std::vector<std::string> Paths(const std::vector<const AeEditor::AssetEntry *> &assets) {
    std::vector<std::string> paths;
    for (const AeEditor::AssetEntry *asset : assets) {
      paths.push_back(asset->path);
    }
    std::ranges::sort(paths);
    return paths;
  }

  std::vector<AeProject::Descriptor> Games(const AeProject::Catalog &catalog, const fs::path &root, std::vector<AeProject::Problem> &problems) {
    std::vector<AeProject::Descriptor> games;
    for (const AeProject::LoadedProject &project : AeProject::LoadProjects(catalog, root, {{"AE_ENABLE_LAN", false}}, AeProject::ResolveMode::Strict, problems).projects) {
      games.push_back(project.descriptor);
    }
    return games;
  }

  // Lo que cambia entre dos versiones de un descriptor, línea a línea: solo debe tocar el campo editado.
  std::vector<std::string> ChangedLines(const std::string &before, const std::string &after) {
    std::vector<std::string> a, b, changed;
    std::istringstream left(before), right(after);
    for (std::string line; std::getline(left, line);) {
      a.push_back(line);
    }
    for (std::string line; std::getline(right, line);) {
      b.push_back(line);
    }
    for (const std::string &line : b) {
      if (std::ranges::find(a, line) == a.end()) {
        changed.push_back(line);
      }
    }
    return changed;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_editor_asset_index");
  const RootFixture::Layout layout = RootFixture::Build(workspace.Root());
  const AeProject::Catalog catalog = AeProject::LoadCatalog(RootFixture::CATALOG);
  std::vector<AeProject::Problem> problems;

  // Faro declara el sonido con el protocolo de 05 §6: solo cambia el campo «assets».
  const std::string faroBefore = RootFixture::Read(layout.root / "Games" / "Projects" / "Faro.json");
  const AeEditor::EditResult declared = AeEditor::AssignAssets(catalog, layout.root, "Faro", {"Sounds/Ola.wav"});
  EXPECT_TRUE(declared.ok);
  const std::string faroAfter = RootFixture::Read(layout.root / "Games" / "Projects" / "Faro.json");
  const std::vector<std::string> faroChanges = ChangedLines(faroBefore, faroAfter);
  EXPECT_TRUE(faroChanges.size() == 1 && faroChanges[0].find("\"assets\": [\"Sounds/Ola.wav\"]") != std::string::npos);
  const std::vector<AeProject::Descriptor> games = Games(catalog, layout.root, problems);
  EXPECT_TRUE(problems.empty() && games.size() == 2); // validate acepta el descriptor editado

  // 1. El origen de cada asset: declarado, carpeta o detectado en las fuentes; compartido o sin asignar.
  const std::vector<AeEditor::AssetEntry> assets = AeEditor::IndexAssets(layout.root, games);
  EXPECT_TRUE(assets.size() == 5); // Content/Config.json no es un asset y lo de detrás del enlace no se mira
  EXPECT_TRUE(UsedAs(Asset(assets, "Textures/Isla/Palmera.png"), "Isla", AssetOrigin::Folder));
  EXPECT_TRUE(UsedAs(Asset(assets, "Sounds/Ola.wav"), "Faro", AssetOrigin::Declared));
  EXPECT_TRUE(UsedAs(Asset(assets, "Musics/Tema.wav"), "Isla", AssetOrigin::Detected));
  EXPECT_TRUE(UsedAs(Asset(assets, "Textures/Compartida.png"), "Isla", AssetOrigin::Detected) && UsedAs(Asset(assets, "Textures/Compartida.png"), "Faro", AssetOrigin::Detected));
  EXPECT_TRUE(Asset(assets, "Textures/Otra.png") != nullptr && Asset(assets, "Textures/Otra.png")->uses.empty());
  EXPECT_TRUE(Asset(assets, "Musics/Tema.wav") != nullptr && Asset(assets, "Musics/Tema.wav")->type == AssetType::Music);
  EXPECT_TRUE(Asset(assets, "Sounds/Ola.wav") != nullptr && Asset(assets, "Sounds/Ola.wav")->type == AssetType::Sound);

  // 2. Filtros: por juego, compartidos, sin asignar, por tipo y por nombre sin distinguir mayúsculas.
  using Filter = AeEditor::AssetFilter;
  EXPECT_TRUE(Paths(AeEditor::FilterAssets(assets, Filter{"Isla", {}, ""})) ==
              (std::vector<std::string>{"Musics/Tema.wav", "Textures/Compartida.png", "Textures/Isla/Palmera.png"}));
  EXPECT_TRUE(Paths(AeEditor::FilterAssets(assets, Filter{"Faro", {}, ""})) == (std::vector<std::string>{"Sounds/Ola.wav", "Textures/Compartida.png"}));
  EXPECT_TRUE(Paths(AeEditor::FilterAssets(assets, Filter{AeEditor::SHARED_ASSETS, {}, ""})) == std::vector<std::string>{"Textures/Compartida.png"});
  EXPECT_TRUE(Paths(AeEditor::FilterAssets(assets, Filter{AeEditor::UNASSIGNED_ASSETS, {}, ""})) == std::vector<std::string>{"Textures/Otra.png"});
  EXPECT_TRUE(AeEditor::FilterAssets(assets, Filter{"", AssetType::Texture, ""}).size() == 3);
  EXPECT_TRUE(Paths(AeEditor::FilterAssets(assets, Filter{"", {}, "PALM"})) == std::vector<std::string>{"Textures/Isla/Palmera.png"});
  EXPECT_TRUE(AeEditor::FilterAssets(assets, Filter{"Isla", AssetType::Sound, ""}).empty());
  EXPECT_TRUE(AeEditor::AssetTypeOf("Fonts/Letra.TTF") == AssetType::Font && AeEditor::AssetTypeOf("Data/tabla.json") == AssetType::Data &&
              AeEditor::AssetTypeOf("Other/x.bin") == AssetType::Other);

  // 3. Vista previa fiel al archivo: dimensiones de una textura, duración y formato de un audio, familia de una fuente.
  {
    const fs::path png = layout.root / "Content" / "Textures" / "Isla" / "Palmera.png";
    const AeEditor::AssetPreview texture = AeEditor::InspectAsset(png, AssetType::Texture);
    EXPECT_TRUE(texture.ok && texture.size == sf::Vector2u(12, 8));
    const fs::path wav = layout.root / "Content" / "Musics" / "Tema.wav";
    sf::SoundBuffer buffer;
    EXPECT_TRUE(buffer.loadFromFile(wav));
    const AeEditor::AssetPreview sound = AeEditor::InspectAsset(wav, AssetType::Music);
    EXPECT_TRUE(sound.ok && sound.channels == 2 && sound.sampleRate == 44100 && std::abs(sound.seconds - buffer.getDuration().asSeconds()) < 0.001f);
    const AeEditor::AssetPreview font = AeEditor::InspectAsset(AeProject::Text::PathFromUtf8(AE_TEST_ENGINE_DIR) / "Content" / "Fonts" / "Relidux.otf", AssetType::Font);
    EXPECT_TRUE(font.ok && !font.family.empty());
    const AeEditor::AssetPreview data = AeEditor::InspectAsset(layout.root / "Content" / "Config.json", AssetType::Data);
    EXPECT_TRUE(data.ok && data.text == RootFixture::Read(layout.root / "Content" / "Config.json"));
    EXPECT_FALSE(AeEditor::InspectAsset(layout.root / "no-existe.png", AssetType::Texture).ok);
  }

  // 4. Importar un PNG de fuera y asignarlo a Isla: se copia a su carpeta, sin sustituir nada, y queda declarado.
  const fs::path outsidePng = workspace.Root() / "descargas" / "Faro de noche.png";
  RootFixture::Png(outsidePng, 9, 9, 77);
  const AeEditor::EditResult imported = AeEditor::ImportAsset(layout.root, outsidePng, "Isla");
  EXPECT_TRUE(imported.ok && imported.asset == "Textures/Isla/Faro de noche.png");
  EXPECT_TRUE(RootFixture::Read(layout.root / "Content" / "Textures" / "Isla" / "Faro de noche.png") == RootFixture::Read(outsidePng));
  const AeEditor::EditResult again = AeEditor::ImportAsset(layout.root, outsidePng, "Isla");
  EXPECT_TRUE(again.ok && again.asset == "Textures/Isla/Faro de noche-2.png"); // el primero sigue intacto
  const std::string islaBefore = RootFixture::Read(layout.root / "Games" / "Projects" / "Isla.json");
  EXPECT_TRUE(AeEditor::AssignAssets(catalog, layout.root, "Isla", {imported.asset}).ok);
  const std::string islaAfter = RootFixture::Read(layout.root / "Games" / "Projects" / "Isla.json");
  EXPECT_TRUE(islaAfter.find("\"assets\": [\"Textures/Isla/Faro de noche.png\"]") != std::string::npos);
  EXPECT_TRUE(ChangedLines(islaBefore, islaAfter).size() == 1);
  problems.clear();
  EXPECT_TRUE(Games(catalog, layout.root, problems).size() == 2 && problems.empty());
  // El audio entra como sonido; como música solo si quien importa lo dice, porque el motor abre las músicas desde Musics/.
  {
    const fs::path outsideWav = workspace.Root() / "descargas" / "Viento.wav";
    RootFixture::Wav(outsideWav, 22050, 1, 1000);
    const AeEditor::EditResult sound = AeEditor::ImportAsset(layout.root, outsideWav, "");
    const AeEditor::EditResult music = AeEditor::ImportAsset(layout.root, outsideWav, "Faro", AssetType::Music);
    const AeEditor::EditResult texture = AeEditor::ImportAsset(layout.root, outsidePng, "", AssetType::Music); // no es audio: sigue siendo textura
    EXPECT_TRUE(sound.ok && sound.asset == "Sounds/Viento.wav" && AeEditor::AssetTypeOf(sound.asset) == AssetType::Sound);
    EXPECT_TRUE(music.ok && music.asset == "Musics/Faro/Viento.wav" && AeEditor::AssetTypeOf(music.asset) == AssetType::Music);
    EXPECT_TRUE(texture.ok && texture.asset == "Textures/Faro de noche.png");
    for (const std::string &path : {sound.asset, music.asset, texture.asset}) {
      fs::remove(layout.root / "Content" / AeProject::Text::PathFromUtf8(path)); // el resto de la prueba cuenta los assets de antes
    }
    fs::remove(layout.root / "Content" / "Musics" / "Faro");
  }
  // Asignar dos veces lo mismo no repite nada ni vuelve a escribir.
  EXPECT_TRUE(AeEditor::AssignAssets(catalog, layout.root, "Isla", {imported.asset}).ok);
  EXPECT_TRUE(RootFixture::Read(layout.root / "Games" / "Projects" / "Isla.json") == islaAfter);

  // 5. Protocolo de 05 §6: si otro escritor cambia el descriptor entre la lectura y la publicación, no se pisa.
  {
    const AeProject::PreparedEdit edit = AeProject::PrepareDescriptorEdit(catalog, layout.root, "Isla", [](std::string_view bytes) {
      return AeProject::SetAssetsInDescriptor(bytes, {"Textures/Otra.png"});
    });
    const std::string someoneElse = islaAfter + "\n"; // otro proceso lo reescribió
    RootFixture::Write(layout.root / "Games" / "Projects" / "Isla.json", someoneElse);
    bool conflict = false;
    try {
      (void)AeProject::CommitDescriptorEdit(edit);
    } catch (const AeProject::Failure &failure) {
      conflict = failure.Kind() == AeProject::FailureKind::Conflict;
    }
    EXPECT_TRUE(conflict && RootFixture::Read(layout.root / "Games" / "Projects" / "Isla.json") == someoneElse);
    RootFixture::Write(layout.root / "Games" / "Projects" / "Isla.json", islaAfter);
  }
  // Un resultado que validate rechazaría no se escribe: un asset con una ruta que sale de Content/.
  EXPECT_FALSE(AeEditor::AssignAssets(catalog, layout.root, "Isla", {"../fuera.png"}).ok);
  EXPECT_TRUE(RootFixture::Read(layout.root / "Games" / "Projects" / "Isla.json") == islaAfter);

  // 6. Nada se escribe fuera de la raíz: la carpeta de Faro es un enlace hacia fuera y la importación se rechaza.
  {
    const fs::path outsideFolder = workspace.Root() / "otra-carpeta";
    fs::create_directories(outsideFolder);
    EXPECT_TRUE(RootFixture::Junction(layout.root / "Content" / "Textures" / "Faro", outsideFolder));
    const AeEditor::EditResult refused = AeEditor::ImportAsset(layout.root, outsidePng, "Faro");
    std::printf("importar tras un enlace: %s\n", refused.message.c_str());
    EXPECT_TRUE(!refused.ok && fs::is_empty(outsideFolder));
  }

  // 7. Detalles: cambiar el menú solo toca el campo «menu» y el descriptor sigue siendo válido.
  {
    AeProject::MenuEntry menu;
    menu.title = "Isla del tesoro II";
    menu.controls = "Flechas: mover";
    menu.order = 2;
    menu.visible = true;
    const std::string before = RootFixture::Read(layout.root / "Games" / "Projects" / "Isla.json");
    EXPECT_TRUE(AeEditor::SaveMenu(catalog, layout.root, "Isla", menu).ok);
    const std::string after = RootFixture::Read(layout.root / "Games" / "Projects" / "Isla.json");
    EXPECT_TRUE(after.find("\"title\": \"Isla del tesoro II\"") != std::string::npos && after.find("\"order\": 2") != std::string::npos);
    for (const std::string &line : ChangedLines(before, after)) {
      EXPECT_TRUE(line.find("\"title\"") != std::string::npos || line.find("\"order\"") != std::string::npos || line.find("\"controls\"") != std::string::npos);
    }
    menu.order = 1000; // fuera de rango: no se escribe
    EXPECT_FALSE(AeEditor::SaveMenu(catalog, layout.root, "Isla", menu).ok);
    EXPECT_TRUE(RootFixture::Read(layout.root / "Games" / "Projects" / "Isla.json") == after);
  }
  return TestSupport::Result();
}
