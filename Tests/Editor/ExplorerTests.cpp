// Explorador, Contenido y Detalles con ventana (ED-14, 4C.2B), manejados con mensajes publicados en el editor (EditorSession.h).
// Con AE_TEST_DEMOS_ROOT apuntando a AwesomeDemos, recorre además una copia de sus nueve juegos.
#include "EditorSession.h"
#include "Editor/Panels/ConsolePanel.h"
#include "Editor/Panels/RootPanels.h"
#include "ProjectGenerator/Project.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Graphics/Font.hpp>

#include <cmath>
#include <cstdlib>
#include <set>

namespace {
  using namespace EditorTest;

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  // Copia una raíz sin su carpeta de compilación ni el repositorio.
  void CopyRoot(const fs::path &from, const fs::path &to) {
    for (auto it = fs::recursive_directory_iterator(from); it != fs::recursive_directory_iterator(); ++it) {
      const fs::path relative = it->path().lexically_relative(from);
      const std::string first = AeProject::Text::PathToUtf8(*relative.begin());
      if (first == "Build" || first == ".git") {
        it.disable_recursion_pending();
        continue;
      }
      if (it->is_directory()) {
        fs::create_directories(to / relative);
      } else if (it->is_regular_file()) {
        fs::create_directories((to / relative).parent_path());
        fs::copy_file(it->path(), to / relative);
      }
    }
  }

  // La miniatura que muestra Contenido es la imagen del archivo, píxel a píxel.
  bool SamePixels(AeEditor::ContentPanel &content, const std::string &asset, const fs::path &file) {
    sf::Image expected;
    const sf::Texture *shown = content.ThumbnailOf(asset);
    if (!expected.loadFromFile(file) || shown == nullptr) {
      return false;
    }
    const sf::Image image = shown->copyToImage();
    if (image.getSize() != expected.getSize()) {
      return false;
    }
    for (unsigned y = 0; y < expected.getSize().y; ++y) {
      for (unsigned x = 0; x < expected.getSize().x; ++x) {
        if (image.getPixel({x, y}) != expected.getPixel({x, y})) {
          return false;
        }
      }
    }
    return true;
  }

  // La vista previa de un audio dice lo mismo que el archivo leído entero.
  bool SameSound(const AeEditor::AssetPreview &preview, const fs::path &file) {
    sf::SoundBuffer buffer;
    return buffer.loadFromFile(file) && preview.ok && preview.channels == buffer.getChannelCount() && preview.sampleRate == buffer.getSampleRate() &&
           std::abs(preview.seconds - buffer.getDuration().asSeconds()) < 0.001f;
  }

  const AeEditor::AssetEntry *FindAsset(const AeEditor::ProjectView &view, const std::string &path) {
    for (const AeEditor::AssetEntry &asset : view.Assets()) {
      if (asset.path == path) {
        return &asset;
      }
    }
    return nullptr;
  }

  bool DeclaredBy(const AeEditor::ProjectView &view, const std::string &path, const std::string &game) {
    const AeEditor::AssetEntry *asset = FindAsset(view, path);
    const AeEditor::AssetUse *use = asset != nullptr ? AeEditor::UseBy(*asset, game) : nullptr;
    return use != nullptr && use->origin == AeEditor::AssetOrigin::Declared;
  }

  // Elige un filtro del panel Contenido en su lista desplegable: «content.game.<clave>» o «content.type.<carpeta>».
  bool Choose(Session &session, const std::string &combo, const std::string &item) { return session.Click(combo) && session.Click(combo + "." + item); }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // una comprobación interna fallida termina la prueba sin abrir un diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const TestSupport::TempWorkspace workspace("ae_editor_explorer");
  const RootFixture::Layout layout = RootFixture::Build(workspace.Root());
  // Una fuente sin asignar, para su vista previa: la del motor, copiada al Content/ de la raíz.
  const fs::path engineFont = AeProject::Text::PathFromUtf8(AE_TEST_ENGINE_DIR) / "Content" / "Fonts" / "Relidux.otf";
  const fs::path rootFont = layout.root / "Content" / "Fonts" / "Relidux.otf";
  fs::create_directories(rootFont.parent_path());
  fs::copy_file(engineFont, rootFont);
  // El PNG que se importará, fuera de la raíz: importar lo copia y no lo mueve.
  const fs::path importFile = workspace.Root() / "descargas" / "Faro de noche.png";
  RootFixture::Png(importFile, 9, 9, 77);
  const std::map<std::string, std::string> outsideBefore = RootFixture::Snapshot(layout.outside);
  const std::map<std::string, std::string> downloadsBefore = RootFixture::Snapshot(importFile.parent_path());
  const char *captureFolder = std::getenv("AE_EDITOR_TEST_CAPTURES");

  std::vector<fs::path> opened; // lo que se habría abierto en el editor de código
  int picks = 0; // veces que se pidió elegir un archivo
  AeEditor::ContentPanel *content = nullptr;
  SessionOptions options;
  options.home = workspace.Root() / "editor-home";
  options.captures = captureFolder != nullptr ? fs::path(captureFolder) : fs::path();
  options.openFile = [&opened](const fs::path &file, int) {
    opened.push_back(file);
    return true;
  };
  options.pickFile = [&picks, &importFile](const std::string &) -> std::optional<fs::path> {
    ++picks;
    return importFile;
  };
  options.panels = [&content](AeEditor::EditorApp &app) {
    app.AddPanel(std::make_unique<AeEditor::ConsolePanel>(app.Console()));
    app.AddPanel(std::make_unique<AeEditor::ExplorerPanel>(app));
    auto panel = std::make_unique<AeEditor::ContentPanel>(app);
    content = panel.get();
    app.AddPanel(std::move(panel));
    app.AddPanel(std::make_unique<AeEditor::DetailsPanel>(app));
  };

  Session session(options);
  EXPECT_TRUE(session.Start());
  AeEditor::EditorApp &app = session.App();
  // Sin raíz abierta, los paneles de la raíz están cerrados: el editor sin proyecto es el de 4C.1.
  EXPECT_FALSE(app.IsPanelOpen("explorer") || app.IsPanelOpen("content") || app.IsPanelOpen("details"));
  EXPECT_TRUE(app.Projects()->AddExisting(layout.root).Listed());
  app.OpenRoot(layout.root);
  session.Frames(6);
  AeEditor::ProjectView &view = app.View();
  EXPECT_TRUE(view.IsOpen() && view.Problem().empty() && view.Games().size() == 2);
  EXPECT_TRUE(app.IsPanelOpen("explorer") && app.IsPanelOpen("content") && app.IsPanelOpen("details"));
  const HWND main = session.Window();

  // 1. Explorador: los juegos con sus archivos, los comunes y el enlace, que no se sigue. Doble clic abre el archivo.
  EXPECT_TRUE(app.Probe().Find("explorer.game.Isla").has_value() && app.Probe().Find("explorer.game.Faro").has_value());
  EXPECT_TRUE(session.Click("explorer.game.Isla"));
  EXPECT_TRUE(view.CurrentGame() == "Isla");
  for (const char *file : {"Games/Projects/Isla.json", "Games/Source/Isla.cpp", "Games/Include/Isla.h", "Games/Include/Config/IslaConfig.h",
                           "Games/Include/Types/IslaTypes.h", "Games/Source/Isla/Rules.cpp", "Games/Include/Isla/Rules.h", "Content/Textures/Isla/Palmera.png"}) {
    EXPECT_TRUE(app.Probe().Find(std::string("explorer.file.") + file).has_value());
  }
  EXPECT_TRUE(session.DoubleClick("explorer.file.Games/Source/Isla.cpp"));
  EXPECT_TRUE(opened.size() == 1 && AeEditor::SameRoot(opened[0], layout.root / "Games" / "Source" / "Isla.cpp"));
  EXPECT_TRUE(view.SelectedFile() == "Games/Source/Isla.cpp");
  EXPECT_TRUE(session.Click("explorer.common"));
  EXPECT_TRUE(app.Probe().Find("explorer.file.README.md").has_value() && app.Probe().Find("explorer.file.Content/Textures/Otra.png").has_value());
  EXPECT_FALSE(app.Probe().Find("explorer.file.Build/CMakeCache.txt").has_value());
  EXPECT_TRUE(view.Tree().links == std::vector<std::string>{"Content/Externa"});
  session.Capture("01-explorador-contenido-y-detalles");

  // 2. Contenido: filtro por juego y por tipo. Al abrir la raíz su pestaña quedó al frente de la zona que comparte con la Consola.
  EXPECT_TRUE(session.Where("content").shown && AeEditor::DockLayout::TabSelected(app.PanelWindow("content").c_str()));
  EXPECT_TRUE(session.Where("content").node == session.Where("console").node);
  EXPECT_TRUE(Choose(session, "content.game", "Isla"));
  EXPECT_TRUE(content != nullptr && content->Filter().game == "Isla");
  EXPECT_TRUE(app.Probe().Find("content.asset.Textures/Isla/Palmera.png").has_value() && app.Probe().Find("content.asset.Musics/Tema.wav").has_value());
  EXPECT_FALSE(app.Probe().Find("content.asset.Textures/Otra.png").has_value());
  EXPECT_TRUE(Choose(session, "content.type", "Textures"));
  EXPECT_FALSE(app.Probe().Find("content.asset.Musics/Tema.wav").has_value());

  // 3. Vista previa de una textura, un sonido, una música y una fuente: cada una coincide con su archivo.
  EXPECT_TRUE(session.Click("content.asset.Textures/Isla/Palmera.png"));
  EXPECT_TRUE(content != nullptr && content->Selected() == "Textures/Isla/Palmera.png" && content->Preview().ok && content->Preview().size == sf::Vector2u(12, 8));
  EXPECT_TRUE(content != nullptr && SamePixels(*content, "Textures/Isla/Palmera.png", layout.root / "Content" / "Textures" / "Isla" / "Palmera.png"));
  EXPECT_TRUE(Choose(session, "content.game", "all") && Choose(session, "content.type", "Sounds"));
  EXPECT_TRUE(session.Click("content.asset.Sounds/Ola.wav"));
  EXPECT_TRUE(content != nullptr && SameSound(content->Preview(), layout.root / "Content" / "Sounds" / "Ola.wav") && content->Preview().channels == 1);
  EXPECT_TRUE(Choose(session, "content.type", "Musics") && session.Click("content.asset.Musics/Tema.wav"));
  EXPECT_TRUE(content != nullptr && SameSound(content->Preview(), layout.root / "Content" / "Musics" / "Tema.wav") && content->Preview().channels == 2);
  EXPECT_TRUE(Choose(session, "content.type", "Fonts") && session.Click("content.asset.Fonts/Relidux.otf"));
  {
    sf::Font font;
    EXPECT_TRUE(font.openFromFile(rootFont));
    EXPECT_TRUE(content != nullptr && content->Preview().ok && content->Preview().family == font.getInfo().family && content->HasFontSample());
  }
  session.Capture("02-vista-previa-de-una-fuente");

  // 4. Asignar a Isla un asset que nadie usaba: queda declarado en su descriptor con el protocolo de 05 §6.
  EXPECT_TRUE(Choose(session, "content.game", AeEditor::UNASSIGNED_ASSETS) && Choose(session, "content.type", "Textures"));
  EXPECT_TRUE(session.Click("content.asset.Textures/Otra.png"));
  EXPECT_TRUE(content != nullptr && content->Selected() == "Textures/Otra.png");
  const std::optional<AeEditor::UiRect> assign = app.Probe().Find("content.assign");
  EXPECT_TRUE(assign.has_value() && assign->max.y <= session.Where("content").max.y); // el botón se ve entero dentro del panel
  EXPECT_TRUE(session.Click("content.assign"));
  EXPECT_TRUE(Contains(RootFixture::Read(layout.root / "Games" / "Projects" / "Isla.json"), "\"assets\": [\"Textures/Otra.png\"]"));
  EXPECT_TRUE(DeclaredBy(view, "Textures/Otra.png", "Isla"));
  session.Capture("03-asset-asignado");

  // 5. Importar con el filtro en Isla: el archivo se copia a su carpeta de Content/ y queda declarado en su descriptor.
  EXPECT_TRUE(Choose(session, "content.game", "Isla") && session.Click("content.import"));
  EXPECT_TRUE(picks == 1);
  const fs::path imported = layout.root / "Content" / "Textures" / "Isla" / "Faro de noche.png";
  EXPECT_TRUE(fs::is_regular_file(imported) && RootFixture::Read(imported) == RootFixture::Read(importFile));
  EXPECT_TRUE(Contains(RootFixture::Read(layout.root / "Games" / "Projects" / "Isla.json"), "\"Textures/Isla/Faro de noche.png\""));
  EXPECT_TRUE(DeclaredBy(view, "Textures/Isla/Faro de noche.png", "Isla"));
  EXPECT_TRUE(content != nullptr && content->Selected() == "Textures/Isla/Faro de noche.png");
  {
    std::vector<AeProject::Problem> problems; // validate acepta los dos descriptores tras las ediciones
    (void)AeProject::LoadProjects(*view.Catalog(), layout.root, {{"AE_ENABLE_LAN", false}}, AeProject::ResolveMode::Strict, problems);
    EXPECT_TRUE(problems.empty());
  }

  // 6. Cambiar de juego con la ventana «Abrir juego» y con el selector.
  EXPECT_TRUE(session.Click("menu.file") && session.Click("menu.file.open_game"));
  EXPECT_TRUE(app.Probe().Find("opengame.Faro").has_value() && app.Probe().Find("opengame.Isla").has_value());
  session.Capture("04-abrir-juego");
  EXPECT_TRUE(session.Click("opengame.Faro"));
  EXPECT_TRUE(view.CurrentGame() == "Faro");
  EXPECT_TRUE(session.Click("explorer.selector") && session.Click("explorer.selector.Isla"));
  EXPECT_TRUE(view.CurrentGame() == "Isla");

  // 7. Detalles: el menú del juego se edita y se guarda en su descriptor.
  EXPECT_TRUE(session.Click("details.title"));
  session.Type(L" II", main);
  EXPECT_TRUE(session.Click("details.save"));
  EXPECT_TRUE(Contains(RootFixture::Read(layout.root / "Games" / "Projects" / "Isla.json"), "\"title\": \"Isla del tesoro II\""));
  EXPECT_TRUE(view.Game("Isla") != nullptr && view.Game("Isla")->menu.title == "Isla del tesoro II");

  // 8. Un archivo añadido desde fuera del editor aparece sin reiniciar: el editor mira cada dos segundos. Nadie lo usa todavía.
  EXPECT_TRUE(Choose(session, "content.game", AeEditor::UNASSIGNED_ASSETS) && Choose(session, "content.type", "Textures"));
  RootFixture::Png(layout.root / "Content" / "Textures" / "Nueva.png", 3, 3, 90);
  session.Frames(130);
  EXPECT_TRUE(app.Probe().Find("content.asset.Textures/Nueva.png").has_value());

  // 9. Búsqueda por nombre, sin distinguir mayúsculas.
  EXPECT_TRUE(Choose(session, "content.game", "all") && Choose(session, "content.type", "all"));
  EXPECT_TRUE(session.Click("content.search"));
  session.Type(L"PALM", main);
  EXPECT_TRUE(app.Probe().Find("content.asset.Textures/Isla/Palmera.png").has_value() && !app.Probe().Find("content.asset.Textures/Otra.png").has_value());

  // 10. Nada se escribió fuera de la raíz: ni tras el enlace ni en la carpeta de la que se importó.
  EXPECT_TRUE(RootFixture::Snapshot(layout.outside) == outsideBefore);
  EXPECT_TRUE(RootFixture::Snapshot(importFile.parent_path()) == downloadsBefore);

  // 11. «Abrir el editor sin proyecto» desde el gestor deja el editor vacío: sin raíz y sin sus paneles.
  EXPECT_TRUE(session.Click("menu.file") && session.Click("menu.file.projects") && app.ProjectsOpen());
  EXPECT_TRUE(session.Click("projects.open_empty"));
  EXPECT_TRUE(!app.ProjectsOpen() && app.MainVisible() && !app.CurrentRoot().has_value() && !view.IsOpen() && view.Games().empty());
  EXPECT_FALSE(app.IsPanelOpen("explorer") || app.IsPanelOpen("content") || app.IsPanelOpen("details"));
  EXPECT_TRUE(session.Close());

  // AwesomeDemos, si se da: una copia, con sus nueve juegos recorridos uno a uno en el Explorador y Runner en Contenido.
  if (const char *demos = std::getenv("AE_TEST_DEMOS_ROOT"); demos != nullptr && *demos != '\0') {
    const fs::path root = workspace.Root() / "demos";
    CopyRoot(AeProject::Text::PathFromUtf8(demos), root);
    Session again(options);
    EXPECT_TRUE(again.Start());
    AeEditor::EditorApp &demosApp = again.App();
    EXPECT_TRUE(demosApp.Projects()->AddExisting(root).Listed());
    demosApp.OpenRoot(root);
    again.Frames(6);
    AeEditor::ProjectView &demosView = demosApp.View();
    EXPECT_TRUE(demosView.Problem().empty() && demosView.Games().size() == 9 && demosView.Tree().games.size() == 9);

    // Juego a juego: se despliega, se ven su descriptor, sus cuatro fuentes y sus pares, y se vuelve a plegar.
    std::set<std::string> listed;
    for (const AeEditor::GameNode &game : demosView.Tree().games) {
      int sources = 0;
      bool descriptor = false;
      EXPECT_TRUE(again.Click("explorer.game." + game.id));
      EXPECT_TRUE(demosView.CurrentGame() == game.id);
      for (const AeEditor::TreeFile &file : game.files) {
        listed.insert(file.path);
        descriptor |= file.kind == AeEditor::FileKind::Descriptor;
        sources += (file.kind == AeEditor::FileKind::Config || file.kind == AeEditor::FileKind::Types || file.kind == AeEditor::FileKind::Header ||
                    file.kind == AeEditor::FileKind::Source)
                       ? 1
                       : 0;
        EXPECT_TRUE(demosApp.Probe().Find("explorer.file." + file.path).has_value());
      }
      std::printf("demos: %s con %d archivos\n", game.id.c_str(), static_cast<int>(game.files.size()));
      EXPECT_TRUE(descriptor && sources == 4);
      EXPECT_TRUE(again.Click("explorer.game." + game.id));
    }
    // Sin que falte ni sobre: lo listado es lo que hay en el disco, contado aparte (la copia no lleva Build/ ni .git/).
    for (const AeEditor::TreeFile &file : demosView.Tree().common) {
      listed.insert(file.path);
    }
    std::size_t onDisk = 0;
    for (const fs::directory_entry &entry : fs::recursive_directory_iterator(root)) {
      onDisk += entry.is_regular_file() ? 1 : 0;
    }
    EXPECT_TRUE(listed == std::set<std::string>(demosView.Tree().onDisk.begin(), demosView.Tree().onDisk.end()) && listed.size() == onDisk);
    EXPECT_TRUE(demosView.Tree().links.empty());

    // «Abrir juego» lista los nueve y el selector llega también al último.
    EXPECT_TRUE(again.Click("menu.file") && again.Click("menu.file.open_game"));
    EXPECT_TRUE(std::ranges::all_of(demosView.Games(), [&demosApp](const AeProject::Descriptor &game) { return demosApp.Probe().Find("opengame." + game.id).has_value(); }));
    EXPECT_TRUE(again.Click("opengame.Runner") && demosView.CurrentGame() == "Runner");
    EXPECT_TRUE(again.Click("explorer.selector") && again.Click("explorer.selector.TicTacToe") && demosView.CurrentGame() == "TicTacToe");

    // Runner en Contenido: sus assets detectados en sus fuentes, por tipo y por nombre, y la vista previa de una textura.
    const std::vector<const AeEditor::AssetEntry *> runner = AeEditor::FilterAssets(demosView.Assets(), {"Runner", {}, ""});
    const std::vector<const AeEditor::AssetEntry *> textures = AeEditor::FilterAssets(demosView.Assets(), {"Runner", AeEditor::AssetType::Texture, ""});
    const std::vector<const AeEditor::AssetEntry *> shared = AeEditor::FilterAssets(demosView.Assets(), {AeEditor::SHARED_ASSETS, {}, ""});
    std::printf("demos: %d assets, %d de Runner (%d texturas), %d compartidos\n", static_cast<int>(demosView.Assets().size()), static_cast<int>(runner.size()),
                static_cast<int>(textures.size()), static_cast<int>(shared.size()));
    EXPECT_TRUE(runner.size() == 11 && textures.size() == 6);
    EXPECT_TRUE(std::ranges::all_of(runner, [](const AeEditor::AssetEntry *asset) {
      const AeEditor::AssetUse *use = AeEditor::UseBy(*asset, "Runner");
      return use != nullptr && use->origin == AeEditor::AssetOrigin::Detected;
    }));
    EXPECT_TRUE(std::ranges::any_of(shared, [](const AeEditor::AssetEntry *asset) { return asset->path == "Musics/PongMusic.wav"; }));
    const AeEditor::AssetEntry *notRunner = nullptr;
    for (const AeEditor::AssetEntry &asset : demosView.Assets()) {
      notRunner = notRunner == nullptr && AeEditor::UseBy(asset, "Runner") == nullptr ? &asset : notRunner;
    }
    EXPECT_TRUE(Choose(again, "content.game", "Runner"));
    EXPECT_TRUE(content != nullptr && content->Filter().game == "Runner");
    EXPECT_TRUE(!runner.empty() && demosApp.Probe().Find("content.asset." + runner.front()->path).has_value());
    EXPECT_TRUE(notRunner != nullptr && !demosApp.Probe().Find("content.asset." + notRunner->path).has_value());
    EXPECT_TRUE(Choose(again, "content.type", "Textures"));
    EXPECT_TRUE(std::ranges::none_of(runner, [&demosApp](const AeEditor::AssetEntry *asset) {
      return asset->type != AeEditor::AssetType::Texture && demosApp.Probe().Find("content.asset." + asset->path).has_value();
    }));
    EXPECT_TRUE(again.Click("content.search"));
    again.Type(L"runnercity", again.Window());
    EXPECT_TRUE(demosApp.Probe().Find("content.asset.Textures/RunnerCity.png").has_value() && !demosApp.Probe().Find("content.asset.Textures/Runner.png").has_value());
    EXPECT_TRUE(again.Click("content.asset.Textures/RunnerCity.png"));
    EXPECT_TRUE(content != nullptr && content->Preview().ok && SamePixels(*content, "Textures/RunnerCity.png", root / "Content" / "Textures" / "RunnerCity.png"));
    again.Capture("05-demos-runner");
    EXPECT_TRUE(again.Close());
  } else {
    std::printf("sin AE_TEST_DEMOS_ROOT: no se recorre AwesomeDemos\n");
  }
  return TestSupport::Result();
}
