// Eliminar sin perder nada (ED-04, 4C.3), sin ventana: las siete guardas de «Eliminar del disco», «Limpiar la compilación»
// con los archivos del jugador, «Quitar de la lista» y el bloqueo de una raíz abierta en un editor. Con AE_TEST_RECYCLE_BIN=1
// envía además una raíz de prueba a la papelera de Windows y la restaura desde ella.
#include "Editor/ProjectManager.h"
#include "Editor/ProjectStore.h"
#include "Editor/RootActions.h"
#include "Platform.h"
#include "ProjectGenerator/Cli.h"
#include "ProjectGenerator/Text.h"
#include "RecycleBin.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/FileLock.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>

namespace {
  namespace fs = std::filesystem;
  using AeEditor::Guard;

  const fs::path CATALOG = AeProject::Text::PathFromUtf8(AE_TEST_CATALOG_DIR);

  std::string Read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  void Write(const fs::path &file, const std::string &bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary | std::ios::trunc) << bytes;
  }

  // Todo lo que hay bajo una carpeta, sin entrar en enlaces: ruta relativa y bytes.
  std::map<std::string, std::string> Snapshot(const fs::path &root) {
    std::map<std::string, std::string> files;
    std::vector<fs::path> pending{root};
    while (!pending.empty()) {
      const fs::path folder = pending.back();
      pending.pop_back();
      std::error_code ec;
      for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (AeEditor::Platform::IsLink(it->path())) {
          files[AeProject::Text::PathToUtf8(it->path().lexically_relative(root))] = "<enlace>";
        } else if (it->is_directory()) {
          pending.push_back(it->path());
        } else {
          files[AeProject::Text::PathToUtf8(it->path().lexically_relative(root))] = Read(it->path());
        }
      }
    }
    return files;
  }

  // Una raíz de verdad: ae-project create con el catálogo del motor.
  void CreateRoot(const fs::path &root, const std::string &id) {
    std::ostringstream out, err;
    const int code = AeProject::RunCli({"create", "--catalog", AeProject::Text::PathToUtf8(CATALOG), "--root", AeProject::Text::PathToUtf8(root), "--id", id,
                                        "--profile", "minimal@1"},
                                       AeProject::CliDefaults{CATALOG, {"AE_ENABLE_LAN=OFF"}}, out, err);
    if (code != 0) {
      std::fprintf(stderr, "create %s: %s%s\n", id.c_str(), out.str().c_str(), err.str().c_str());
    }
  }

  bool Junction(const fs::path &link, const fs::path &target) {
    fs::create_directories(link.parent_path());
    const std::string command = "cmd /c mklink /J \"" + link.string() + "\" \"" + target.string() + "\" >nul 2>nul";
    return std::system(command.c_str()) == 0 && AeEditor::Platform::IsLink(link);
  }

  // git deja sus objetos de solo lectura: se les quita antes de borrar su carpeta.
  void RemoveReadOnlyTree(const fs::path &folder) {
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(folder, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
      fs::permissions(it->path(), fs::perms::owner_write, fs::perm_options::add, ec);
    }
    fs::remove_all(folder, ec);
  }

  bool Has(const AeEditor::DeleteCheck &check, Guard guard) {
    return std::ranges::any_of(check.problems, [guard](const AeEditor::GuardProblem &problem) { return problem.guard == guard; });
  }

} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_editor_delete_guards");
  const fs::path base = workspace.Root();
  const fs::path user = base / "usuario"; // hace de carpeta del usuario
  const fs::path projects = user / "proyectos";
  const fs::path home = base / "editor-home";
  const fs::path engine = base / "motor";
  const fs::path good = projects / "Bueno";
  CreateRoot(good, "Isla");
  CreateRoot(engine, "Motor");
  CreateRoot(home, "Casa");
  CreateRoot(user, "Usuario");
  CreateRoot(projects / "Anidada" / "Dentro", "Dentro");
  CreateRoot(projects / "Anidada", "Anidada");
  Write(projects / "SinDescriptores" / "CMakeLists.txt", "project(Vacio)\n");
  const fs::path outside = base / "fuera";
  Write(outside / "secreto.txt", "de otra carpeta\n");
  EXPECT_TRUE(Junction(projects / "Enlace", good));

  AeEditor::DeleteContext context;
  context.registered = {good, engine, home, user, projects / "Anidada", projects / "Anidada" / "Dentro", projects / "SinDescriptores", projects / "Enlace", projects};
  context.engine = engine;
  context.editorHome = home;
  context.projectsFolder = projects;
  context.userFolder = user;
  context.isOpen = [&home](const fs::path &root) { return AeEditor::OpenInSomeEditor(home, root); };
  context.hasRecycleBin = [](const fs::path &) { return true; };
  const auto before = Snapshot(base);

  // 1. Una raíz normal pasa todas las guardas.
  EXPECT_TRUE(AeEditor::CheckDelete(good, context).Allowed());

  // 2. Los siete intentos prohibidos de ED-04, cada uno con su causa.
  EXPECT_TRUE(Has(AeEditor::CheckDelete(engine, context), Guard::Engine)); // la raíz del motor
  EXPECT_TRUE(Has(AeEditor::CheckDelete(engine / "Games", context), Guard::Engine)); // y lo que hay dentro
  EXPECT_TRUE(Has(AeEditor::CheckDelete(home, context), Guard::EditorHome)); // la carpeta del editor
  EXPECT_TRUE(Has(AeEditor::CheckDelete(user, context), Guard::UserFolder)); // la carpeta del usuario
  const fs::path drive = base.root_path();
  AeEditor::DeleteContext withDrive = context;
  withDrive.registered.push_back(drive);
  EXPECT_TRUE(Has(AeEditor::CheckDelete(drive, withDrive), Guard::DriveRoot)); // una raíz de unidad: no se recorre
  EXPECT_TRUE(Has(AeEditor::CheckDelete(projects / "SinDescriptores", context), Guard::NotRoot)); // sin descriptores
  EXPECT_TRUE(Has(AeEditor::CheckDelete(projects / "Enlace", context), Guard::Link)); // una ruta que es un enlace
  {
    const AeEditor::RootLock open(home, good); // un editor la tiene abierta
    EXPECT_TRUE(open.Held() && Has(AeEditor::CheckDelete(good, context), Guard::Open));
    const AeEditor::RootLock second(home, good);
    EXPECT_FALSE(second.Held()); // el mismo proceso no la bloquea dos veces
  }
  EXPECT_FALSE(Has(AeEditor::CheckDelete(good, context), Guard::Open)); // al cerrarla, el bloqueo se suelta
  {
    // Cada proceso tiene su bloqueo: el gestor la abrió al compilar y su editor de raíz, en otro proceso, también.
    // 4242 no es un identificador de proceso de Windows, que siempre es múltiplo de 4: no puede ser el de esta prueba.
    const FileLock other(home / "locks" / (AeEditor::RootFileStem(good) + ".4242.lock"));
    EXPECT_TRUE(other.Held() && Has(AeEditor::CheckDelete(good, context), Guard::Open));
    {
      const AeEditor::RootLock mine(home, good);
      EXPECT_TRUE(mine.Held()); // otro proceso la tiene, y aun así este deja constancia de que también la abrió
    }
    EXPECT_TRUE(Has(AeEditor::CheckDelete(good, context), Guard::Open)); // al cerrarla aquí, el otro la sigue teniendo
  }
  EXPECT_FALSE(Has(AeEditor::CheckDelete(good, context), Guard::Open));
  {
    const FileLock unrelated(home / "locks" / (AeEditor::RootFileStem(engine) + ".4242.lock")); // el de otra raíz no cuenta
    const FileLock foreign(home / "locks" / (AeEditor::RootFileStem(good) + ".tmp.lock")); // ni un nombre que no lleva un proceso
    EXPECT_TRUE(unrelated.Held() && foreign.Held() && !Has(AeEditor::CheckDelete(good, context), Guard::Open));
  }
  {
    const FileLock legacy(home / "locks" / (AeEditor::RootFileStem(good) + ".lock")); // el de un editor anterior a 4C.9
    EXPECT_TRUE(legacy.Held() && Has(AeEditor::CheckDelete(good, context), Guard::Open));
    const AeEditor::RootLock mine(home, good);
    EXPECT_TRUE(mine.Held()); // otro editor la tiene con el nombre de siempre, y este también deja constancia con el suyo
  }
  EXPECT_FALSE(Has(AeEditor::CheckDelete(good, context), Guard::Open));

  // 3. Las demás guardas.
  EXPECT_TRUE(Has(AeEditor::CheckDelete(projects, context), Guard::ProjectsFolder));
  EXPECT_TRUE(Has(AeEditor::CheckDelete(projects / "Anidada", context), Guard::OtherRoot)); // contiene otra raíz de la lista
  EXPECT_TRUE(Has(AeEditor::CheckDelete(base / "noexiste", context), Guard::Missing));
  AeEditor::DeleteContext unlisted = context;
  unlisted.registered = {engine};
  EXPECT_TRUE(Has(AeEditor::CheckDelete(good, unlisted), Guard::NotListed));
  AeEditor::DeleteContext noBin = context;
  noBin.hasRecycleBin = [](const fs::path &) { return false; };
  EXPECT_TRUE(Has(AeEditor::CheckDelete(good, noBin), Guard::NoRecycleBin));
  EXPECT_TRUE(Junction(good / "Content" / "Externa", outside));
  const AeEditor::DeleteCheck linked = AeEditor::CheckDelete(good, context);
  EXPECT_TRUE(Has(linked, Guard::LinkInside) && !linked.problems.empty() && linked.problems.front().detail.filename() == "Externa");
  EXPECT_TRUE(std::system(("cmd /c rmdir \"" + (good / "Content" / "Externa").string() + "\" >nul 2>nul").c_str()) == 0);

  // 4. Con una guarda fallida o un nombre mal escrito no se envía nada a la papelera: cero archivos tocados.
  EXPECT_FALSE(AeEditor::DeleteRoot(engine, "motor", "motor", context).empty());
  EXPECT_FALSE(AeEditor::DeleteRoot(good, "Bueno", "bueno", context).empty());
  EXPECT_FALSE(AeEditor::DeleteRoot(good, "Bueno", "", context).empty());
  auto after = Snapshot(base);
  std::erase_if(after, [](const auto &entry) { return entry.first.rfind("editor-home/locks/", 0) == 0; }); // los bloqueos que tomó la prueba
  EXPECT_TRUE(after == before && fs::exists(good / "CMakeLists.txt") && Read(outside / "secreto.txt") == "de otra carpeta\n");

  // 5. Git avisa sin impedir: cambios sin confirmar y sin remoto; con todo confirmado y un remoto, nada que decir.
  {
    const std::string git = "git -C \"" + good.string() + "\" ";
    EXPECT_TRUE(std::system((git + "init -q").c_str()) == 0);
    const std::optional<AeEditor::GitState> dirty = AeEditor::ReadGitState(good);
    EXPECT_TRUE(dirty && dirty->changes > 0 && !dirty->remote);
    context.git = AeEditor::ReadGitState;
    const AeEditor::DeleteCheck warned = AeEditor::CheckDelete(good, context);
    EXPECT_TRUE(warned.Allowed() && warned.GitWarning());
    EXPECT_TRUE(std::system((git + "add -A && " + git + "-c user.name=prueba -c user.email=prueba@example.invalid commit -q -m inicial").c_str()) == 0);
    EXPECT_TRUE(std::system((git + "remote add origin https://example.invalid/bueno.git").c_str()) == 0);
    const std::optional<AeEditor::GitState> clean = AeEditor::ReadGitState(good);
    EXPECT_TRUE(clean && clean->changes == 0 && clean->remote && !AeEditor::CheckDelete(good, context).GitWarning());
    EXPECT_FALSE(AeEditor::ReadGitState(engine).has_value()); // no es un repositorio
    context.git = {};
    RemoveReadOnlyTree(good / ".git");
    EXPECT_FALSE(fs::exists(good / ".git"));
  }

  // 6. Limpiar la compilación: se borra Build y vuelven Save.json, los slots y las capturas con los mismos bytes.
  // Son los del juego (Build/Content) y los de lo que se jugó en el editor de la raíz (Build/Editor/Content).
  {
    const fs::path build = good / "Build";
    const fs::path editorContent = build / "Editor" / "Content";
    Write(build / "Content" / "Save.json", "{\"puntos\": 42}\n");
    Write(build / "Content" / "Slots" / "partida-1.json", "{\"nivel\": 3}\n");
    Write(build / "Content" / "Screenshots" / "captura.png", std::string("\x89PNG\r\n", 6));
    Write(build / "Content" / "Textures" / "Copia.png", "copiada por configure");
    Write(editorContent / "Save.json", "{\"puntos\": 7}\n");
    Write(editorContent / "Slots" / "editor-1.json", "{\"nivel\": 1}\n");
    Write(editorContent / "Screenshots" / "vista.png", std::string("\x89PNG\r\nE", 7));
    Write(editorContent / "Textures" / "Copia.png", "copiada por configure");
    Write(build / "Editor" / "Bueno_editor.exe", "ejecutable del editor");
    Write(build / "CMakeCache.txt", "CMAKE_PROJECT_NAME:STATIC=Bueno\n");
    Write(build / "obj" / "Isla.cpp.obj", "objeto");
    EXPECT_TRUE(Junction(build / "fuera", outside)); // un enlace en Build se quita, sin borrar lo de detrás
    EXPECT_TRUE(AeEditor::PlayerFiles(good) ==
                (std::vector<std::string>{"Content/Save.json", "Content/Screenshots/captura.png", "Content/Slots/partida-1.json",
                                          "Editor/Content/Save.json", "Editor/Content/Screenshots/vista.png", "Editor/Content/Slots/editor-1.json"}));
    auto outsideBuild = Snapshot(good);
    std::erase_if(outsideBuild, [](const auto &entry) { return entry.first.rfind("Build", 0) == 0; });
    const std::string save = Read(build / "Content" / "Save.json");
    const std::string editorSave = Read(editorContent / "Save.json");

#ifdef _WIN32
    // Un programa tiene un archivo abierto dentro de Build: no se borra nada y lo del jugador sigue en su sitio.
    const HANDLE busy = CreateFileW((build / "obj" / "Isla.cpp.obj").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    EXPECT_TRUE(busy != INVALID_HANDLE_VALUE);
    const AeEditor::CleanResult refused = AeEditor::CleanBuild(good);
    CloseHandle(busy);
    EXPECT_TRUE(refused.outcome == AeEditor::CleanOutcome::InUse);
    EXPECT_TRUE(fs::exists(build / "CMakeCache.txt") && Read(build / "Content" / "Save.json") == save && fs::exists(build / "Content" / "Slots" / "partida-1.json"));
    EXPECT_TRUE(Read(editorContent / "Save.json") == editorSave && fs::exists(editorContent / "Screenshots" / "vista.png"));
    EXPECT_FALSE(fs::exists(good / "Games" / "Projects" / ".ae-staging"));
#endif

    const AeEditor::CleanResult cleaned = AeEditor::CleanBuild(good);
    EXPECT_TRUE(cleaned.outcome == AeEditor::CleanOutcome::Cleaned && cleaned.kept.size() == 6);
    EXPECT_TRUE(Read(build / "Content" / "Save.json") == save && Read(build / "Content" / "Slots" / "partida-1.json") == "{\"nivel\": 3}\n");
    EXPECT_TRUE(Read(build / "Content" / "Screenshots" / "captura.png") == std::string("\x89PNG\r\n", 6));
    EXPECT_TRUE(Read(editorContent / "Save.json") == editorSave && Read(editorContent / "Slots" / "editor-1.json") == "{\"nivel\": 1}\n");
    EXPECT_TRUE(Read(editorContent / "Screenshots" / "vista.png") == std::string("\x89PNG\r\nE", 7));
    EXPECT_FALSE(fs::exists(build / "CMakeCache.txt") || fs::exists(build / "obj") || fs::exists(build / "Content" / "Textures") || fs::exists(build / "fuera"));
    EXPECT_FALSE(fs::exists(editorContent / "Textures") || fs::exists(build / "Editor" / "Bueno_editor.exe"));
    EXPECT_TRUE(Read(outside / "secreto.txt") == "de otra carpeta\n"); // lo de detrás del enlace sigue entero
    auto outsideAfter = Snapshot(good);
    std::erase_if(outsideAfter, [](const auto &entry) { return entry.first.rfind("Build", 0) == 0; });
    EXPECT_TRUE(outsideAfter == outsideBuild && !fs::exists(good / "Games" / "Projects" / ".ae-staging"));

    // Una limpieza cortada después de apartar Build: lo del jugador vuelve y lo viejo se termina de borrar en la siguiente.
    const fs::path holding = good / "Games" / "Projects" / ".ae-staging" / "editor-clean";
    Write(build / "CMakeCache.txt", "otra vez\n");
    for (const std::string &file : AeEditor::PlayerFiles(good)) {
      fs::create_directories((holding / "keep" / file).parent_path());
      fs::rename(build / file, holding / "keep" / file);
    }
    fs::rename(build, holding / "old");
    EXPECT_TRUE(AeEditor::CleanBuild(good).outcome == AeEditor::CleanOutcome::Cleaned);
    EXPECT_TRUE(Read(build / "Content" / "Save.json") == save && fs::exists(build / "Content" / "Slots" / "partida-1.json"));
    EXPECT_TRUE(Read(editorContent / "Save.json") == editorSave && fs::exists(editorContent / "Slots" / "editor-1.json"));
    EXPECT_FALSE(fs::exists(build / "CMakeCache.txt") || fs::exists(holding));
    EXPECT_TRUE(AeEditor::CleanBuild(projects / "Anidada").outcome == AeEditor::CleanOutcome::NothingToClean);

    // Un archivo de 250 caracteres en Build (como las pruebas de harfbuzz en _deps) pasa de 260 al apartarse, y se borra.
    const fs::path deep = build / "_deps" / "harfbuzz-src" / "test" / "subset" / "data" / "expected";
    const std::size_t folderLength = deep.wstring().size() + 1;
    EXPECT_TRUE(folderLength < 200);
    const fs::path longFile = deep / std::string(250 - folderLength, 'x');
    Write(longFile, "datos de una prueba de harfbuzz\n");
    EXPECT_TRUE(longFile.wstring().size() == 250 && Read(longFile) == "datos de una prueba de harfbuzz\n");
    const AeEditor::CleanResult deepClean = AeEditor::CleanBuild(good);
    if (deepClean.outcome != AeEditor::CleanOutcome::Cleaned) {
      std::printf("limpiar con una ruta larga: %d (%s)\n", static_cast<int>(deepClean.outcome), deepClean.detail.c_str());
    }
    EXPECT_TRUE(deepClean.outcome == AeEditor::CleanOutcome::Cleaned && deepClean.kept.size() == 6);
    EXPECT_FALSE(fs::exists(build / "_deps") || fs::exists(holding) || fs::exists(good / "Games" / "Projects" / ".ae-staging"));
    EXPECT_TRUE(Read(build / "Content" / "Save.json") == save && Read(editorContent / "Save.json") == editorSave);

    // Un enlace en lugar de Build/Editor no se sigue: lo de detrás no es del jugador y sigue entero en su sitio.
    fs::remove_all(build / "Editor");
    Write(outside / "Content" / "Save.json", "{\"ajeno\": true}\n");
    EXPECT_TRUE(Junction(build / "Editor", outside));
    const std::vector<std::string> linked = AeEditor::PlayerFiles(good);
    EXPECT_TRUE(std::ranges::none_of(linked, [](const std::string &file) { return file.starts_with("Editor/"); }));
    EXPECT_TRUE(AeEditor::CleanBuild(good).outcome == AeEditor::CleanOutcome::Cleaned);
    EXPECT_TRUE(Read(outside / "Content" / "Save.json") == "{\"ajeno\": true}\n" && Read(outside / "secreto.txt") == "de otra carpeta\n");
    EXPECT_FALSE(fs::exists(build / "Editor"));

    // Una compilación sin nada del jugador, la de un juego que aún no se jugó o que no guarda: también se limpia.
    fs::remove_all(build / "Content");
    fs::remove_all(build / "Editor");
    Write(build / "CMakeCache.txt", "CMAKE_PROJECT_NAME:STATIC=Bueno\n");
    EXPECT_TRUE(AeEditor::PlayerFiles(good).empty());
    const AeEditor::CleanResult bare = AeEditor::CleanBuild(good);
    if (bare.outcome != AeEditor::CleanOutcome::Cleaned) {
      std::printf("limpiar sin archivos del jugador: %d (%s)\n", static_cast<int>(bare.outcome), bare.detail.c_str());
    }
    EXPECT_TRUE(bare.outcome == AeEditor::CleanOutcome::Cleaned && bare.kept.empty());
    EXPECT_FALSE(fs::exists(build) || fs::exists(good / "Games" / "Projects" / ".ae-staging"));
  }

  // 7. Quitar de la lista solo toca projects.json: la raíz conserva cada byte.
  {
    AeEditor::ProjectManager manager(home, AeEditor::EngineInfo{engine, CATALOG, {}});
    EXPECT_TRUE(manager.AddExisting(good).Listed() && manager.Find(good) != nullptr);
    const auto rootBefore = Snapshot(good);
    EXPECT_TRUE(static_cast<bool>(manager.RemoveFromList(good)));
    EXPECT_TRUE(manager.Find(good) == nullptr && Snapshot(good) == rootBefore);
    AeEditor::ProjectManager reopened(home, AeEditor::EngineInfo{engine, CATALOG, {}});
    EXPECT_TRUE(reopened.Find(good) == nullptr);
  }

#ifdef _WIN32
  // 8. Con AE_TEST_RECYCLE_BIN=1, la papelera de verdad: la raíz se va entera y vuelve entera desde ella.
  if (const char *recycle = std::getenv("AE_TEST_RECYCLE_BIN"); recycle != nullptr && std::string(recycle) == "1") {
    const fs::path victim = projects / ("Papelera" + std::to_string(GetCurrentProcessId()));
    CreateRoot(victim, "Papelera");
    Write(victim / "Build" / "Content" / "Save.json", "{\"guardado\": true}\n");
    const auto victimBefore = Snapshot(victim);
    AeEditor::DeleteContext real = context;
    real.registered.push_back(victim);
    real.hasRecycleBin = AeEditor::Platform::HasRecycleBin;
    EXPECT_TRUE(real.hasRecycleBin(victim));
    const std::string name = victim.filename().string();
    const std::string error = AeEditor::DeleteRoot(victim, name, name, real);
    std::printf("papelera: %s\n", error.empty() ? "enviada" : error.c_str());
    EXPECT_TRUE(error.empty() && !fs::exists(victim));
    EXPECT_TRUE(RecycleBin::Restore(victim));
    for (int wait = 0; wait < 100 && !fs::exists(victim / "CMakeLists.txt"); ++wait) {
      Sleep(50); // la restauración la hace el shell
    }
    EXPECT_TRUE(fs::exists(victim) && Snapshot(victim) == victimBefore);
  } else {
    std::printf("sin AE_TEST_RECYCLE_BIN=1: no se usa la papelera de Windows\n");
  }
#endif
  // La unión de la prueba se quita ella sola: así la carpeta temporal se puede borrar entera al salir.
  EXPECT_TRUE(std::system(("cmd /c rmdir \"" + (projects / "Enlace").string() + "\" >nul 2>nul").c_str()) == 0);
  return TestSupport::Result();
}
