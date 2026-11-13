// Gestor de proyectos sin ventana (ED-03, 4C.2): projects.json, estado de cada raíz y alta de una raíz existente.
// Las raíces se crean con ae-project create (RunCli) dentro de un TempWorkspace y con el catálogo real del motor.
#include "Editor/ProjectManager.h"
#include "Editor/ProjectStore.h"
#include "Editor/RootStatus.h"
#include "ProjectGenerator/Cli.h"
#include "ProjectGenerator/Text.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {
  const fs::path CATALOG = AeProject::Text::PathFromUtf8(AE_TEST_CATALOG_DIR);
  const fs::path ENGINE = AeProject::Text::PathFromUtf8(AE_TEST_ENGINE_DIR);

  std::string ReadBytes(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  void WriteBytes(const fs::path &file, const std::string &bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }

  // Contenido completo de una carpeta: ruta relativa y bytes. Sirve para ver que nada la tocó.
  std::map<std::string, std::string> Tree(const fs::path &root) {
    std::map<std::string, std::string> files;
    if (!fs::exists(root)) {
      return files;
    }
    for (const fs::directory_entry &entry : fs::recursive_directory_iterator(root)) {
      if (entry.is_regular_file()) {
        files[AeProject::Text::PathToUtf8(entry.path().lexically_relative(root))] = ReadBytes(entry.path());
      }
    }
    return files;
  }

  // ae-project create con el catálogo del motor; devuelve el código de salida.
  int Cli(const std::vector<std::string> &arguments) {
    std::ostringstream out, err;
    std::vector<std::string> full = arguments;
    full.insert(full.begin() + 1, {"--catalog", AeProject::Text::PathToUtf8(CATALOG)});
    const int code = AeProject::RunCli(full, AeProject::CliDefaults{CATALOG, {"AE_ENABLE_LAN=OFF"}}, out, err);
    if (code != 0) {
      std::fprintf(stderr, "ae-project %s: %s%s\n", arguments.front().c_str(), out.str().c_str(), err.str().c_str());
    }
    return code;
  }

  int CreateRoot(const fs::path &root, const std::string &id) {
    return Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", id, "--profile", "minimal@1"});
  }

  AeEditor::EngineInfo Engine() { return {ENGINE, CATALOG, {"AE_ENABLE_LAN=OFF"}}; }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_editor_project_store");
  const fs::path home = workspace.Root() / "editor-home";

  // 1. La lista, sin disco: misma carpeta escrita de otra forma, nombre por defecto, duplicados y orden por apertura.
  {
    EXPECT_TRUE(AeEditor::SameRoot(workspace.Root() / "Raiz", workspace.Root() / "Raiz" / "."));
    EXPECT_TRUE(AeEditor::SameRoot(workspace.Root() / "Raiz", workspace.Root() / "otra" / ".." / "Raiz"));
#ifdef _WIN32
    EXPECT_TRUE(AeEditor::SameRoot(workspace.Root() / "Raiz", workspace.Root() / "RAIZ")); // en Windows la carpeta es la misma
#endif
    EXPECT_FALSE(AeEditor::SameRoot(workspace.Root() / "Raiz", workspace.Root() / "Raiz2"));
    EXPECT_TRUE(AeEditor::DefaultRootName(workspace.Root() / "Mis demos") == "Mis demos");
    EXPECT_TRUE(AeEditor::DefaultRootName(fs::path("C:/juegos/Isla/")) == "Isla");

    std::vector<AeEditor::RootEntry> roots;
    EXPECT_TRUE(AeEditor::AddRoot(roots, {workspace.Root() / "B", "", "", false}));
    EXPECT_TRUE(roots.back().name == "B"); // sin nombre: el de la carpeta
    EXPECT_FALSE(AeEditor::AddRoot(roots, {workspace.Root() / "B" / ".", "Otro", "", false})); // ya estaba
    EXPECT_TRUE(roots.size() == 1 && roots[0].name == "B");
    EXPECT_TRUE(AeEditor::AddRoot(roots, {workspace.Root() / "A", "A", "", false}));
    EXPECT_TRUE(AeEditor::AddRoot(roots, {workspace.Root() / "C", "C", "2026-11-29T10:00:00Z", true}));
    EXPECT_TRUE(AeEditor::TouchRoot(roots, workspace.Root() / "B", "2026-11-30T08:00:00Z"));
    EXPECT_FALSE(AeEditor::TouchRoot(roots, workspace.Root() / "Z", "2026-11-30T08:00:00Z"));
    const std::vector<AeEditor::RootEntry> sorted = AeEditor::SortedByRecent(roots);
    EXPECT_TRUE(sorted.size() == 3 && sorted[0].name == "B" && sorted[1].name == "C" && sorted[2].name == "A"); // nunca abierta, al final
    EXPECT_TRUE(AeEditor::RemoveRoot(roots, workspace.Root() / "C") && roots.size() == 2);
    EXPECT_FALSE(AeEditor::RemoveRoot(roots, workspace.Root() / "C"));
    const std::string now = AeEditor::NowUtc();
    EXPECT_TRUE(now.size() == 24 && now[4] == '-' && now[10] == 'T' && now[19] == '.' && now.back() == 'Z');
  }

  // 2. Ida y vuelta: campos conocidos, claves de otra versión conservadas y entradas inservibles descartadas con su aviso.
  {
    nlohmann::json document = {{"schemaVersion", 1}, {"futuro", {{"x", 1}}}};
    const std::vector<AeEditor::RootEntry> roots = {{workspace.Root() / "Ñandú", "Ñandú", "2026-11-30T08:00:00Z", true}};
    AeEditor::WriteRoots(roots, document);
    EXPECT_TRUE(document.contains("futuro"));
    std::vector<std::string> problems;
    const std::vector<AeEditor::RootEntry> read = AeEditor::ReadRoots(document, problems);
    EXPECT_TRUE(problems.empty() && read.size() == 1 && read[0].name == "Ñandú" && read[0].sample && read[0].lastOpened == "2026-11-30T08:00:00Z");
    EXPECT_TRUE(AeEditor::SameRoot(read[0].path, workspace.Root() / "Ñandú"));

    const nlohmann::json broken = {{"roots",
                                    {{{"path", ""}},
                                     {{"name", "sin ruta"}},
                                     "texto",
                                     {{"path", "D:/una"}, {"name", 7}, {"sample", "si"}},
                                     {{"path", "D:/una/"}}}}};
    problems.clear();
    const std::vector<AeEditor::RootEntry> kept = AeEditor::ReadRoots(broken, problems);
    EXPECT_TRUE(kept.size() == 1 && kept[0].name == "una" && !kept[0].sample); // sin nombre válido: el de la carpeta
    EXPECT_TRUE(problems.size() == 6); // ruta vacía, sin ruta, no es objeto, nombre, sample y la repetida
    problems.clear();
    EXPECT_TRUE(AeEditor::ReadRoots(nlohmann::json{{"roots", 3}}, problems).empty() && problems.size() == 1);
  }

  // 3. projects.json en disco: sin archivo, alta, dos procesos que escriben a la vez, dañado y versión futura.
  {
    const AeEditor::ProjectStore store(home);
    std::vector<AeEditor::RootEntry> roots;
    std::vector<std::string> notes;
    EXPECT_TRUE(store.Load(roots, notes).status == AeEditor::DocumentStatus::Missing && roots.empty());
    const auto add = [](const fs::path &root) {
      return [root](std::vector<AeEditor::RootEntry> &list) { return AeEditor::AddRoot(list, {root, "", "", false}); };
    };
    EXPECT_TRUE(static_cast<bool>(store.Update(add(workspace.Root() / "Uno"), roots, notes)));
    EXPECT_TRUE(fs::is_regular_file(home / "projects.json") && roots.size() == 1);
    // Otro proceso del editor tiene su propio ProjectStore: cada cambio relee el archivo, así que no pisa lo del otro.
    const AeEditor::ProjectStore other(home);
    EXPECT_TRUE(static_cast<bool>(other.Update(add(workspace.Root() / "Dos"), roots, notes)));
    EXPECT_TRUE(static_cast<bool>(store.Update(add(workspace.Root() / "Tres"), roots, notes)));
    EXPECT_TRUE(roots.size() == 3);
    // Sin cambios no se escribe.
    const std::string before = ReadBytes(home / "projects.json");
    EXPECT_TRUE(static_cast<bool>(store.Update([](std::vector<AeEditor::RootEntry> &) { return false; }, roots, notes)));
    EXPECT_TRUE(ReadBytes(home / "projects.json") == before);
    const nlohmann::json saved = nlohmann::json::parse(before);
    EXPECT_TRUE(saved["schemaVersion"] == 1 && saved["roots"].size() == 3);

    // Dañado: leer no lo toca; el siguiente cambio lo aparta entero antes de escribir la lista nueva.
    const std::string damaged = "{\"roots\": [ esto no es JSON";
    WriteBytes(home / "projects.json", damaged);
    EXPECT_TRUE(store.Load(roots, notes).status == AeEditor::DocumentStatus::Damaged && ReadBytes(home / "projects.json") == damaged);
    EXPECT_TRUE(static_cast<bool>(store.Update(add(workspace.Root() / "Cuatro"), roots, notes)));
    EXPECT_TRUE(ReadBytes(home / "projects.damaged-1.json") == damaged && roots.size() == 1);

    // Escrito por un editor más nuevo: ni se lee ni se sustituye.
    const std::string future = "{\"schemaVersion\": 99, \"roots\": []}";
    WriteBytes(home / "projects.json", future);
    EXPECT_TRUE(store.Update(add(workspace.Root() / "Cinco"), roots, notes).status == AeEditor::DocumentStatus::FutureVersion);
    EXPECT_TRUE(ReadBytes(home / "projects.json") == future);
    fs::remove(home / "projects.json");

    // Sin carpeta del editor no hay lista: ni se lee un projects.json del directorio de trabajo ni se escribe.
    WriteBytes(workspace.Root() / "projects.json", "{\"schemaVersion\": 1, \"roots\": [{\"path\": \"D:/ajena\"}]}");
    const AeEditor::ProjectStore none{fs::path()};
    EXPECT_TRUE(none.Load(roots, notes).status == AeEditor::DocumentStatus::Missing && roots.empty());
    EXPECT_FALSE(static_cast<bool>(none.Update(add(workspace.Root() / "Seis"), roots, notes)));
    fs::remove(workspace.Root() / "projects.json");
  }

  // 4. Estado de una raíz: ruta ausente, sin descriptores, con un descriptor inválido, sin compilar, motor distinto y lista.
  const fs::path valid = workspace.Root() / "raices" / "Valida";
  const fs::path invalid = workspace.Root() / "raices" / "Invalida";
  const fs::path empty = workspace.Root() / "raices" / "Vacia";
  EXPECT_TRUE(CreateRoot(valid, "Isla") == 0);
  EXPECT_TRUE(CreateRoot(invalid, "Roca") == 0);
  fs::create_directories(empty / "Games" / "Projects");
  {
    // Un campo con un tipo que no es el suyo: el primer diagnóstico dice archivo y campo.
    const fs::path descriptor = invalid / "Games" / "Projects" / "Roca.json";
    std::string text = ReadBytes(descriptor);
    const std::size_t at = text.find("\"visible\": true");
    EXPECT_TRUE(at != std::string::npos);
    if (at != std::string::npos) {
      text.replace(at, std::string("\"visible\": true").size(), "\"visible\": \"si\"");
    }
    WriteBytes(descriptor, text);
  }
  const AeProject::Catalog catalog = AeProject::LoadCatalog(CATALOG);
  const AeProject::Options options = {{"AE_ENABLE_LAN", false}};
  {
    const AeEditor::RootReport missing = AeEditor::InspectRoot(catalog, options, workspace.Root() / "no-existe", ENGINE);
    EXPECT_TRUE(missing.state == AeEditor::RootState::Missing);
    const AeEditor::RootReport bare = AeEditor::InspectRoot(catalog, options, empty, ENGINE);
    EXPECT_TRUE(bare.state == AeEditor::RootState::Errors && bare.diagnostic.find("Games/Projects") != std::string::npos);
    const AeEditor::RootReport broken = AeEditor::InspectRoot(catalog, options, invalid, ENGINE);
    std::printf("raíz inválida: %s\n", broken.diagnostic.c_str());
    EXPECT_TRUE(broken.state == AeEditor::RootState::Errors && broken.diagnostic.find("Roca.json") != std::string::npos &&
                broken.diagnostic.find("menu.visible") != std::string::npos);
    const AeEditor::RootReport fresh = AeEditor::InspectRoot(catalog, options, valid, ENGINE);
    EXPECT_TRUE(fresh.state == AeEditor::RootState::NotBuilt && fresh.games.size() == 1 && fresh.games[0].id == "Isla");
    EXPECT_TRUE(AeEditor::SameRoot(fresh.binaryDir, valid / "Build"));

    // Configurada contra otro motor: su caché de CMake lo dice.
    WriteBytes(valid / "Build" / "CMakeCache.txt", "CMAKE_PROJECT_NAME:STATIC=Isla\nAE_ENGINE_DIR:PATH=D:/otro/motor\n");
    EXPECT_TRUE(AeEditor::InspectRoot(catalog, options, valid, ENGINE).state == AeEditor::RootState::OtherEngine);
    // Contra este motor, pero sin el ejecutable: sin compilar. Con él: lista para abrir.
    WriteBytes(valid / "Build" / "CMakeCache.txt", "CMAKE_PROJECT_NAME:STATIC=Isla\r\nAE_ENGINE_DIR:PATH=" + AeProject::Text::PathToUtf8(ENGINE) + "\r\n");
    EXPECT_TRUE(AeEditor::InspectRoot(catalog, options, valid, ENGINE).state == AeEditor::RootState::NotBuilt);
#ifdef _WIN32
    WriteBytes(valid / "Build" / "Isla.exe", "MZ");
#else
    WriteBytes(valid / "Build" / "Isla", "\x7f" "ELF");
#endif
    const AeEditor::RootReport ready = AeEditor::InspectRoot(catalog, options, valid, ENGINE);
    EXPECT_TRUE(ready.state == AeEditor::RootState::Ready && AeEditor::CanOpen(ready.state));
    EXPECT_FALSE(AeEditor::CanOpen(AeEditor::RootState::Errors) || AeEditor::CanOpen(AeEditor::RootState::Missing));
    fs::remove_all(valid / "Build");
  }

  // 5. Añadir una raíz existente: se valida y se registra sin modificarla. La inválida se lista con su primer diagnóstico.
  {
    const std::map<std::string, std::string> validBefore = Tree(valid), invalidBefore = Tree(invalid);
    AeEditor::ProjectManager manager(home, Engine());
    EXPECT_TRUE(manager.Ready());
    EXPECT_TRUE(manager.Refresh().status == AeEditor::DocumentStatus::Missing && manager.Roots().empty());
    const AeEditor::AddResult good = manager.AddExisting(valid);
    EXPECT_TRUE(good.outcome == AeEditor::AddOutcome::Added && good.Listed());
    const AeEditor::AddResult bad = manager.AddExisting(invalid);
    EXPECT_TRUE(bad.outcome == AeEditor::AddOutcome::AddedWithErrors && bad.detail.find("menu.visible") != std::string::npos);
    EXPECT_TRUE(manager.AddExisting(valid / ".").outcome == AeEditor::AddOutcome::AlreadyListed);
    EXPECT_TRUE(manager.AddExisting(empty).outcome == AeEditor::AddOutcome::NotARoot);
    EXPECT_TRUE(manager.AddExisting(workspace.Root() / "no-existe").outcome == AeEditor::AddOutcome::Missing);
    EXPECT_TRUE(manager.AddExisting(fs::path()).outcome == AeEditor::AddOutcome::Empty);
    EXPECT_TRUE(manager.Roots().size() == 2);
    const AeEditor::ManagedRoot *listedGood = manager.Find(valid), *listedBad = manager.Find(invalid);
    EXPECT_TRUE(listedGood != nullptr && listedGood->report.state == AeEditor::RootState::NotBuilt && listedGood->entry.name == "Valida");
    EXPECT_TRUE(listedBad != nullptr && listedBad->report.state == AeEditor::RootState::Errors && !AeEditor::CanOpen(listedBad->report.state));
    // Ni la raíz válida ni la inválida cambiaron: el gestor solo escribió en su carpeta.
    EXPECT_TRUE(Tree(valid) == validBefore && Tree(invalid) == invalidBefore);

    // Abrir anota la fecha y la pone primera; otra instancia del gestor ve lo mismo.
    EXPECT_TRUE(static_cast<bool>(manager.MarkOpened(invalid)));
    EXPECT_TRUE(static_cast<bool>(manager.MarkOpened(valid)));
    AeEditor::ProjectManager again(home, Engine());
    (void)again.Refresh();
    EXPECT_TRUE(again.Roots().size() == 2 && AeEditor::SameRoot(again.Roots()[0].entry.path, valid) && !again.Roots()[0].entry.lastOpened.empty());

    // Una carpeta que desaparece se lista como ausente.
    fs::rename(valid, workspace.Root() / "raices" / "Movida");
    (void)again.Refresh();
    EXPECT_TRUE(again.Find(valid) != nullptr && again.Find(valid)->report.state == AeEditor::RootState::Missing);
    fs::rename(workspace.Root() / "raices" / "Movida", valid);
  }

  // 6. Sin catálogo (editor compilado sin el motor) no se puede validar ni crear, y se dice por qué.
  {
    AeEditor::ProjectManager lost(home, AeEditor::EngineInfo{ENGINE, workspace.Root() / "sin-catalogo", {}});
    EXPECT_FALSE(lost.Ready());
    EXPECT_FALSE(lost.CatalogError().empty());
    EXPECT_TRUE(lost.StartWizard() == nullptr);
  }
  return TestSupport::Result();
}
