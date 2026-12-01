// Explorador sin ventana (ED-14, 4C.2B): el árbol de una raíz agrupado por juego, sin que falte ni sobre ningún archivo
// frente al disco, sin la compilación ni los internos del generador, y sin seguir enlaces.
#include "Editor/ProjectView.h"
#include "Platform.h"
#include "ProjectGenerator/Project.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <algorithm>
#include <chrono>
#include <set>
#include <thread>

namespace {
  namespace fs = std::filesystem;
  using AeEditor::FileKind;

  const AeEditor::GameNode *Find(const AeEditor::RootTree &tree, const std::string &id) {
    const auto found = std::ranges::find_if(tree.games, [&id](const AeEditor::GameNode &game) { return game.id == id; });
    return found != tree.games.end() ? &*found : nullptr;
  }

  bool Has(const std::vector<AeEditor::TreeFile> &files, const std::string &path, FileKind kind) {
    return std::ranges::any_of(files, [&](const AeEditor::TreeFile &file) { return file.path == path && file.kind == kind; });
  }

  bool HasPath(const std::vector<AeEditor::TreeFile> &files, const std::string &path) {
    return std::ranges::any_of(files, [&](const AeEditor::TreeFile &file) { return file.path == path; });
  }

  std::vector<AeProject::Descriptor> Games(const AeProject::Catalog &catalog, const fs::path &root) {
    std::vector<AeProject::Problem> problems;
    std::vector<AeProject::Descriptor> games;
    for (const AeProject::LoadedProject &project : AeProject::LoadProjects(catalog, root, {{"AE_ENABLE_LAN", false}}, AeProject::ResolveMode::Strict, problems).projects) {
      games.push_back(project.descriptor);
    }
    for (const AeProject::Problem &problem : problems) {
      std::fprintf(stderr, "%s\n", AeProject::Format(problem).c_str());
    }
    return games;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_editor_file_tree");
  const RootFixture::Layout layout = RootFixture::Build(workspace.Root());
  const AeProject::Catalog catalog = AeProject::LoadCatalog(RootFixture::CATALOG);
  const std::vector<AeProject::Descriptor> games = Games(catalog, layout.root);
  EXPECT_TRUE(games.size() == 2);
  EXPECT_TRUE(AeEditor::Platform::IsLink(layout.root / "Content" / "Externa")); // la unión se creó y se reconoce
  const fs::path engineContent = AeProject::Text::PathFromUtf8(AE_TEST_ENGINE_DIR) / "Content";
  const AeEditor::RootTree tree = AeEditor::ScanRoot(layout.root, games, engineContent);

  // 1. Cada juego con su descriptor, sus cuatro fuentes, sus pares, sus otros archivos y sus assets.
  const AeEditor::GameNode *isla = Find(tree, "Isla");
  const AeEditor::GameNode *faro = Find(tree, "Faro");
  EXPECT_TRUE(isla != nullptr && faro != nullptr && tree.games.size() == 2);
  if (isla != nullptr && faro != nullptr) {
    EXPECT_TRUE(isla->title == "Isla del tesoro" && isla->visible && !faro->visible);
    EXPECT_TRUE(Has(isla->files, "Games/Projects/Isla.json", FileKind::Descriptor));
    EXPECT_TRUE(Has(isla->files, "Games/Include/Config/IslaConfig.h", FileKind::Config));
    EXPECT_TRUE(Has(isla->files, "Games/Include/Types/IslaTypes.h", FileKind::Types));
    EXPECT_TRUE(Has(isla->files, "Games/Include/Isla.h", FileKind::Header));
    EXPECT_TRUE(Has(isla->files, "Games/Source/Isla.cpp", FileKind::Source));
    EXPECT_TRUE(Has(isla->files, "Games/Include/Isla/Rules.h", FileKind::Part) && Has(isla->files, "Games/Source/Isla/Rules.cpp", FileKind::Part));
    EXPECT_TRUE(Has(isla->files, "Games/Source/Isla/Ayuda.cpp", FileKind::GameFile));
    EXPECT_TRUE(Has(isla->files, "Content/Textures/Isla/Palmera.png", FileKind::Asset)); // por su carpeta
    EXPECT_TRUE(Has(faro->files, "Games/Projects/Faro.json", FileKind::Descriptor) && Has(faro->files, "Games/Source/Faro.cpp", FileKind::Source));
    EXPECT_FALSE(HasPath(faro->files, "Content/Textures/Isla/Palmera.png"));
  }

  // 2. Lo común de la raíz: los archivos de raíz, las pruebas, lo detectado o sin asignar. Nada de Build/ ni .ae-*.
  EXPECT_TRUE(HasPath(tree.common, "CMakeLists.txt") && HasPath(tree.common, "Content/Config.json") && HasPath(tree.common, "README.md"));
  EXPECT_TRUE(HasPath(tree.common, "Tests/IslaTests.cpp") && HasPath(tree.common, "Content/Textures/Otra.png"));
  EXPECT_TRUE(HasPath(tree.common, "Content/Musics/Tema.wav")); // detectada en una fuente: es una pista, no la hace suya
  for (const std::string &path : tree.onDisk) {
    EXPECT_FALSE(path.rfind("Build/", 0) == 0 || path.find(".ae-") != std::string::npos);
  }

  // 3. Sin que falte ni sobre: cada archivo del disco está en algún juego o en los comunes, y todo lo listado existe.
  std::set<std::string> listed;
  for (const AeEditor::GameNode &game : tree.games) {
    for (const AeEditor::TreeFile &file : game.files) {
      listed.insert(file.path);
    }
  }
  for (const AeEditor::TreeFile &file : tree.common) {
    listed.insert(file.path);
  }
  const std::set<std::string> onDisk(tree.onDisk.begin(), tree.onDisk.end());
  EXPECT_TRUE(listed == onDisk);
  for (const std::string &path : listed) {
    EXPECT_TRUE(fs::is_regular_file(layout.root / AeProject::Text::PathFromUtf8(path)));
  }
  std::size_t expected = 0; // lo mismo contado de otra forma: el disco sin Build/, .ae-* ni lo que hay tras el enlace
  for (auto it = fs::recursive_directory_iterator(layout.root); it != fs::recursive_directory_iterator(); ++it) {
    const std::string relative = AeProject::Text::PathToUtf8(it->path().lexically_relative(layout.root));
    if (relative.rfind("Build", 0) == 0 || relative.find(".ae-") != std::string::npos || relative.rfind("Content/Externa", 0) == 0) {
      if (it->is_directory()) {
        it.disable_recursion_pending();
      }
      continue;
    }
    expected += it->is_regular_file() ? 1 : 0;
  }
  EXPECT_TRUE(onDisk.size() == expected);

  // 4. El enlace se lista y no se sigue: nada de lo que hay detrás aparece.
  EXPECT_TRUE(tree.links == std::vector<std::string>{"Content/Externa"});
  EXPECT_TRUE(std::ranges::none_of(tree.onDisk, [](const std::string &path) { return path.find("secreto.txt") != std::string::npos; }));
  // La carpeta leída de una vez (4C.9) da lo mismo que std::filesystem: nombres, carpetas, enlaces y tamaños.
  {
    const fs::path folder = layout.root / "Content";
    std::set<std::string> fromPlatform;
    for (const AeEditor::Platform::FolderEntry &entry : AeEditor::Platform::ListFolder(folder)) {
      fromPlatform.insert(AeProject::Text::PathToUtf8(entry.name) + (entry.link ? "|link" : entry.directory ? "|dir" : "|" + std::to_string(entry.size)));
    }
    std::set<std::string> fromStd;
    for (const fs::directory_entry &entry : fs::directory_iterator(folder)) {
      const bool link = AeEditor::Platform::IsLink(entry.path());
      fromStd.insert(AeProject::Text::PathToUtf8(entry.path().filename()) + (link ? "|link" : entry.is_directory() ? "|dir" : "|" + std::to_string(entry.file_size())));
    }
    EXPECT_TRUE(fromPlatform == fromStd && fromPlatform.contains("Externa|link") && fromPlatform.contains("Textures|dir"));
    EXPECT_TRUE(AeEditor::Platform::ListFolder(layout.root / "NoExiste").empty());
  }

  // 5. La base del motor, en solo lectura y aparte.
  EXPECT_TRUE(std::ranges::find(tree.engineBase, "Fonts/Relidux.otf") != tree.engineBase.end());

  // 6. La vista de la raíz: el primer juego elegido, el selector y los cambios hechos desde fuera.
  AeEditor::ProjectView view;
  view.Configure(&catalog, {{"AE_ENABLE_LAN", false}}, engineContent);
  EXPECT_TRUE(view.Open(layout.root, "Archipielago") && view.Problem().empty());
  EXPECT_TRUE(view.CurrentGame() == "Faro"); // el primero en orden de ID
  EXPECT_TRUE(view.SelectGame("Isla") && view.CurrentGame() == "Isla");
  EXPECT_FALSE(view.SelectGame("NoExiste"));
  const int revision = view.Revision();
  EXPECT_FALSE(view.RefreshIfChanged()); // nada cambió
  RootFixture::Write(layout.root / "Content" / "Textures" / "Nueva.png", RootFixture::Read(layout.root / "Content" / "Textures" / "Otra.png"));
  EXPECT_TRUE(view.RefreshIfChanged() && view.Revision() > revision);
  EXPECT_TRUE(HasPath(view.Tree().common, "Content/Textures/Nueva.png"));
  EXPECT_TRUE(std::ranges::any_of(view.Assets(), [](const AeEditor::AssetEntry &asset) { return asset.path == "Textures/Nueva.png"; }));
  // Un cambio que no altera el tamaño también se ve: la huella lleva la fecha de escritura de cada archivo.
  {
    const fs::path readme = layout.root / "README.md";
    std::string text = RootFixture::Read(readme);
    EXPECT_FALSE(text.empty());
    text[0] = text[0] == 'X' ? 'Y' : 'X';
    const int beforeSameSize = view.Revision();
    EXPECT_FALSE(view.RefreshIfChanged());
    std::this_thread::sleep_for(std::chrono::milliseconds(50)); // la fecha de escritura avanza a saltos del reloj del sistema
    RootFixture::Write(readme, text);
    EXPECT_TRUE(view.RefreshIfChanged() && view.Revision() > beforeSameSize);
  }
  // Lo que pide un panel mientras dibuja se aplica una sola vez, cuando el editor lo recoge antes del siguiente frame.
  const int beforeRequest = view.Revision();
  view.RequestRefresh();
  EXPECT_TRUE(view.Revision() == beforeRequest); // pedirlo no lee nada todavía
  EXPECT_TRUE(view.RefreshIfRequested() && view.Revision() > beforeRequest);
  EXPECT_FALSE(view.RefreshIfRequested());

  // 7. El editor de código configurado recibe el archivo y la línea. Aquí la orden es de cmd y escribe lo recibido.
  {
    const fs::path marker = workspace.Root() / "abierto.txt";
    const fs::path file = layout.root / "Games" / "Source" / "Isla.cpp";
    const std::string command = "echo \"{file}:{line}\" > \"" + AeProject::Text::PathToUtf8(marker) + "\"";
    EXPECT_TRUE(AeEditor::Platform::OpenInEditor(command, file, 12));
    std::string received;
    for (int wait = 0; wait < 100 && received.find('\n') == std::string::npos; ++wait) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50)); // la orden corre en otro proceso: hasta 5 s
      received = RootFixture::Read(marker);
    }
    std::printf("editor de codigo: %s", received.c_str());
    EXPECT_TRUE(received.find(file.string() + ":12") != std::string::npos);
  }
  return TestSupport::Result();
}
