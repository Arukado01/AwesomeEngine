// Retirar un juego de una raíz y devolverlo (ED-04, 4C.3): ae-project remove y restore, con diario y bajo el bloqueo de
// autoría. Nada se borra: los archivos van a Games/Projects/.ae-trash/ y un corte se completa o se deshace al repetir.
// También mover y borrar carpetas con un archivo que otro proceso tiene abierto un instante (H-58).
#include "GeneratorSupport.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Trash.h"
#include "TempWorkspace.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <thread>

using namespace AeProject;
using namespace GeneratorSupport;

namespace {
  const Options OFF = {{"AE_ENABLE_LAN", false}};

  bool Exists(const fs::path &path) { return fs::exists(path); }

  // Raíz con dos juegos: IslaDemo (el par Rules) y Faro (el par Luz, un archivo propio en su carpeta y un asset en la suya).
  fs::path TwoGames(const fs::path &base, const Catalog &catalog) {
    const fs::path root = base / "archipielago";
    Create(catalog, IslaRequest(root, catalog));
    Descriptor faro = IslaDescriptor(catalog);
    faro.id = "Faro";
    faro.file = DescriptorPath(faro.id);
    faro.parts = {"Luz"};
    faro.menu.title = "Faro";
    Create(catalog, {root, faro, OFF});
    WriteText(root / "Games/Source/Faro/Ayuda.cpp", "// archivo del autor dentro de la carpeta de Faro\n");
    WriteText(root / "Content/Textures/Faro/Haz.png", "png");
    AppendText(root / "Games/Source/Faro.cpp", "// editado por el autor\n");
    return root;
  }

  // Lo que hay fuera de .ae-trash y, aparte, dentro de cada carpeta de .ae-trash con rutas relativas a ella (sin su marca).
  struct State {
    std::map<std::string, std::string> outside;
    std::map<std::string, std::string> trash;
    bool operator==(const State &) const = default;
  };

  State Look(const fs::path &root) {
    State state;
    for (const auto &[path, sha] : Snapshot(root)) {
      if (path.rfind("Games/Projects/.ae-trash/", 0) == 0) {
        const std::string inside = path.substr(std::string("Games/Projects/.ae-trash/").size());
        state.trash[inside.substr(inside.find('/') + 1)] = sha;
      } else {
        state.outside[path] = sha;
      }
    }
    return state;
  }

  std::size_t Valid(const Catalog &catalog, const fs::path &root) {
    std::vector<Problem> problems;
    const ProjectSet set = LoadProjects(catalog, root, OFF, ResolveMode::Strict, problems);
    for (const Problem &problem : problems) {
      std::fprintf(stderr, "  validate: %s\n", Format(problem).c_str());
    }
    return problems.empty() ? set.projects.size() : 0;
  }

  void TestRemoveAndRestore() {
    TestSupport::TempWorkspace workspace("ae_project_remove");
    const Catalog catalog = LoadCatalog(CATALOG);
    const fs::path root = TwoGames(workspace.Root(), catalog);
    const State before = Look(root);
    EXPECT_TRUE(Valid(catalog, root) == 2);

    // El plan: el descriptor primero, las cuatro fuentes, el par y el archivo propio. Los assets no son del juego.
    const RemovePlan plan = PlanRemove(root, "Faro");
    EXPECT_TRUE(!plan.recovering && plan.trash.rfind("Faro-", 0) == 0);
    EXPECT_TRUE(plan.files == (std::vector<std::string>{"Games/Projects/Faro.json", "Games/Include/Config/FaroConfig.h", "Games/Include/Types/FaroTypes.h",
                                                        "Games/Include/Faro.h", "Games/Source/Faro.cpp", "Games/Include/Faro/Luz.h",
                                                        "Games/Source/Faro/Ayuda.cpp", "Games/Source/Faro/Luz.cpp"}));
    EXPECT_TRUE(Look(root) == before); // planificar no escribe

    const PublishReport removed = Remove(root, "Faro");
    EXPECT_TRUE(removed.outcome == Outcome::Created && removed.published == plan.files && removed.trash.rfind("Faro-", 0) == 0);
    const fs::path box = TrashFolder(root) / removed.trash;
    for (const std::string &file : plan.files) {
      EXPECT_TRUE(!Exists(root / file) && Exists(box / file));
    }
    const State after = Look(root);
    for (const std::string &file : plan.files) {
      EXPECT_TRUE(after.trash.at(file) == before.outside.at(file)); // los mismos bytes, en la misma ruta dentro de su carpeta
      EXPECT_FALSE(after.outside.contains(file));
    }
    EXPECT_TRUE(after.outside.contains("Content/Textures/Faro/Haz.png") && after.outside.contains("Games/Source/IslaDemo.cpp"));
    EXPECT_FALSE(Exists(root / "Games/Include/Faro") || Exists(root / "Games/Source/Faro")); // sus carpetas vacías desaparecen
    EXPECT_FALSE(Exists(root / "Games/Projects/.ae-journal"));
    EXPECT_TRUE(Valid(catalog, root) == 1); // el otro juego sigue siendo válido

    const std::vector<TrashEntry> trash = ListTrash(root);
    EXPECT_TRUE(trash.size() == 1 && trash[0].id == "Faro" && trash[0].name == removed.trash && !trash[0].interrupted && trash[0].files.size() == plan.files.size());

    // Quitar otra vez lo que ya no está: el juego no existe.
    FailureKind kind = FailureKind::Conflict;
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Remove(root, "Faro"); }, &kind), {"Games/Projects/Faro.json", "does not exist"}));
    EXPECT_TRUE(kind == FailureKind::Invalid);

    // Restaurar: todo vuelve con los mismos bytes, el descriptor el último, y .ae-trash desaparece al quedar vacía.
    std::vector<std::string> order;
    const PublishReport restored = Restore(root, "Faro", {}, [&order](int, std::string_view what) { order.emplace_back(what); });
    EXPECT_TRUE(restored.outcome == Outcome::Created && restored.trash == removed.trash);
    EXPECT_TRUE(order.size() == plan.files.size() + 2 && order[order.size() - 2] == "Games/Projects/Faro.json");
    EXPECT_TRUE(Look(root) == before && !Exists(TrashFolder(root)) && Valid(catalog, root) == 2);
  }

  // Cortes después de cada paso: repetir remove completa la retirada y restore la deshace; nunca queda un estado intermedio.
  void TestInterruptions() {
    const Catalog catalog = LoadCatalog(CATALOG);
    State complete;
    std::size_t steps = 0;
    {
      TestSupport::TempWorkspace workspace("ae_project_remove_reference");
      const fs::path root = TwoGames(workspace.Root(), catalog);
      steps = PlanRemove(root, "Faro").files.size() + 1; // el diario, cada archivo y la limpieza
      Remove(root, "Faro");
      complete = Look(root);
    }
    for (std::size_t step = 0; step < steps; ++step) { // tras el último paso la retirada ya está completa: solo queda avisar
      for (const bool undo : {false, true}) {
        TestSupport::TempWorkspace workspace("ae_project_remove_cut");
        const fs::path root = TwoGames(workspace.Root(), catalog);
        const State before = Look(root);
        bool cut = false;
        try {
          Remove(root, "Faro", InterruptAfter(static_cast<int>(step)));
        } catch (const Interrupted &) {
          cut = true;
        }
        EXPECT_TRUE(cut);
        EXPECT_TRUE(ListTrash(root).size() == 1 && ListTrash(root)[0].interrupted); // el editor la enseña como interrumpida
        // Mientras tanto nadie crea otro Faro encima: create pide terminar o deshacer antes.
        FailureKind kind = FailureKind::Invalid;
        Descriptor again = IslaDescriptor(catalog);
        again.id = "Faro";
        again.file = DescriptorPath("Faro");
        EXPECT_TRUE(HasProblem(ProblemsOf([&] { Create(catalog, {root, again, OFF}); }, &kind), {"interrupted remove of 'Faro'"}));
        if (undo) {
          EXPECT_TRUE(Restore(root, "Faro").outcome == Outcome::Recovered);
          EXPECT_TRUE(Look(root) == before && Valid(catalog, root) == 2);
        } else {
          const PublishReport finished = Remove(root, "Faro");
          EXPECT_TRUE(finished.outcome == Outcome::Recovered && Look(root) == complete && Valid(catalog, root) == 1);
        }
        EXPECT_FALSE(Exists(root / "Games/Projects/.ae-journal"));
      }
    }
  }

  // Lo que no se hace: mover a través de un enlace, pisar un juego nuevo con el mismo ID o seguir un diario manipulado.
  void TestRefusals() {
    TestSupport::TempWorkspace workspace("ae_project_remove_refusals");
    const Catalog catalog = LoadCatalog(CATALOG);
    const fs::path root = TwoGames(workspace.Root(), catalog);
    FailureKind kind = FailureKind::Conflict;

    // Un punto de montaje dentro de la carpeta del juego: no se sigue ni se mueve, y nada cambia.
    const fs::path outside = workspace.Root() / "fuera";
    WriteText(outside / "secreto.txt", "de otra carpeta\n");
    const std::string junction = "cmd /c mklink /J \"" + (root / "Games/Source/Faro/Enlace").string() + "\" \"" + outside.string() + "\" >nul 2>nul";
    EXPECT_TRUE(std::system(junction.c_str()) == 0 && Files::IsLink(root / "Games/Source/Faro/Enlace"));
    const std::string descriptorBefore = ReadText(root / "Games/Projects/Faro.json");
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Remove(root, "Faro"); }, &kind), {"Games/Source/Faro/Enlace", "link"}));
    EXPECT_TRUE(kind == FailureKind::Invalid && ReadText(root / "Games/Projects/Faro.json") == descriptorBefore && !Exists(TrashFolder(root)));
    EXPECT_TRUE(ReadText(outside / "secreto.txt") == "de otra carpeta\n");
    const std::string unlink = "cmd /c rmdir \"" + (root / "Games/Source/Faro/Enlace").string() + "\" >nul 2>nul";
    EXPECT_TRUE(std::system(unlink.c_str()) == 0 && !Exists(root / "Games/Source/Faro/Enlace")); // quita la unión, no lo de detrás
    EXPECT_TRUE(ReadText(outside / "secreto.txt") == "de otra carpeta\n");

    // Un ID inventado o con otra capitalización.
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { PlanRemove(root, "Nadie"); }, &kind), {"Games/Projects/Nadie.json", "does not exist"}));
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Remove(root, "faro"); }, &kind), {"does not exist"}));

    // Retirado Faro, alguien crea otro Faro: restaurar se niega antes de mover nada y la copia sigue en .ae-trash.
    const PublishReport removed = Remove(root, "Faro");
    Descriptor newer = IslaDescriptor(catalog);
    newer.id = "Faro";
    newer.file = DescriptorPath("Faro");
    newer.parts.clear();
    Create(catalog, {root, newer, OFF});
    const State withNewer = Look(root);
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Restore(root, "Faro"); }, &kind), {"Games/Projects/Faro.json", "already exists in the project"}));
    EXPECT_TRUE(kind == FailureKind::Conflict && Look(root) == withNewer);
    // Una copia que no es de ese juego, o que no existe.
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Restore(root, "IslaDemo", removed.trash); }, &kind), {"no removed copy of 'IslaDemo'"}));
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Restore(root, "Faro", "Faro-19990101T000000Z"); }, &kind), {"no removed copy of 'Faro'"}));
    EXPECT_TRUE(Look(root) == withNewer);

    // Se retira el Faro nuevo y vuelve el viejo, nombrado: dos copias en .ae-trash, cada una restaurable.
    const PublishReport second = Remove(root, "Faro");
    EXPECT_TRUE(second.trash != removed.trash && ListTrash(root).size() == 2);
    EXPECT_TRUE(Restore(root, "Faro", removed.trash).outcome == Outcome::Created);
    EXPECT_TRUE(ReadText(root / "Games/Source/Faro.cpp").find("editado por el autor") != std::string::npos && ListTrash(root).size() == 1);

    // Un diario manipulado que saca archivos de la raíz no se sigue.
    WriteText(root / "Games/Projects/.ae-journal/Faro.remove.json",
              R"({"operation": "remove", "id": "Faro", "trash": "Faro-x", "files": [{"path": "../fuera/secreto.txt", "sha256": "0"}]})");
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Remove(root, "Faro"); }, &kind), {"Faro.remove.json", "not a readable progress journal"}));
    EXPECT_TRUE(kind == FailureKind::Conflict && ReadText(outside / "secreto.txt") == "de otra carpeta\n");
    fs::remove(root / "Games/Projects/.ae-journal/Faro.remove.json");

    // El autor cambia una fuente después de un corte: se conserva en su sitio y el conflicto lo dice.
    try {
      Remove(root, "Faro", InterruptAfter(2));
    } catch (const Interrupted &) {
    }
    AppendText(root / "Games/Source/Faro.cpp", "// otra línea tras el corte\n");
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Remove(root, "Faro"); }, &kind), {"Games/Source/Faro.cpp", "changed after the interrupted remove"}));
    EXPECT_TRUE(kind == FailureKind::Conflict && Exists(root / "Games/Source/Faro.cpp"));
    // Deshacer la retirada devuelve lo movido y respeta lo cambiado.
    EXPECT_TRUE(Restore(root, "Faro").outcome == Outcome::Recovered);
    EXPECT_TRUE(Valid(catalog, root) == 2 && ReadText(root / "Games/Source/Faro.cpp").find("otra línea tras el corte") != std::string::npos);
  }

  // Un archivo abierto ya al volver, como lo abre un antivirus para analizarlo, que se cierra solo pasado ese tiempo.
  std::thread HoldFor(const fs::path &file, std::chrono::milliseconds time) {
    auto stream = std::make_shared<std::ifstream>(file, std::ios::binary);
    return std::thread([stream, time] {
      std::this_thread::sleep_for(time);
      stream->close();
    });
  }

  // H-58: mientras otro proceso tiene abierto un archivo, Windows no deja renombrar su carpeta ni borrarlo del todo; mover y borrar
  // carpetas esperan a que lo suelte en vez de fallar. Un destino que ya existe sigue sin pisarse.
  void TestBriefLocks() {
    using namespace std::chrono_literals;
    TestSupport::TempWorkspace workspace("ae_project_brief_locks");
    const fs::path base = workspace.Root();
    const fs::path version = base / "Content/Characters/Atlas/1.1.0";
    WriteText(base / "staged/catalog.json", "{}\n");
    WriteText(base / "staged/parts/linen01.json", "{}\n");
    std::thread holder = HoldFor(base / "staged/parts/linen01.json", 150ms);
    bool moved = true;
    try {
      Files::MoveFolder(base / "staged", version);
    } catch (const Failure &) {
      moved = false;
    }
    holder.join();
    EXPECT_TRUE(moved && !Exists(base / "staged") && ReadText(version / "parts/linen01.json") == "{}\n");
    WriteText(base / "other/catalog.json", "[]\n");
    bool refused = false;
    try {
      Files::MoveFolder(base / "other", version);
    } catch (const Failure &) {
      refused = true;
    }
    EXPECT_TRUE(refused && ReadText(base / "other/catalog.json") == "[]\n" && ReadText(version / "catalog.json") == "{}\n");
    // Borrar la preparación de una publicación con uno de sus archivos abierto un instante: se borra entera al soltarlo.
    WriteText(base / "publish/Content/catalog.json", "{}\n");
    holder = HoldFor(base / "publish/Content/catalog.json", 150ms);
    const bool removed = Files::RemoveTree(base / "publish");
    holder.join();
    EXPECT_TRUE(removed && !Exists(base / "publish"));
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  TestRemoveAndRestore();
  TestInterruptions();
  TestRefusals();
  TestBriefLocks();
  return TestSupport::Result();
}
