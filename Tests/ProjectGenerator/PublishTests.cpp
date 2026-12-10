#include "GeneratorSupport.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Registry.h"
#include "TempWorkspace.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <iterator>
#include <latch>
#include <optional>
#include <thread>

using namespace AeProject;
using namespace GeneratorSupport;

namespace {
  const Options OFF = {{"AE_ENABLE_LAN", false}}; // configuración por defecto del motor

  // Rutas que create publica para IslaDemo, en su orden; el descriptor es el último (paso 9).
  constexpr int DESCRIPTOR_STEP = 9;
  constexpr int LAST_CREATE_STEP = 10;

  bool Exists(const fs::path &path) { return fs::exists(path); }

  // Sin restos de trabajo: ni diario ni preparación tras una publicación completa.
  bool Clean(const fs::path &root) {
    return !Exists(root / "Games/Projects/.ae-journal") && !Exists(root / "Games/Projects/.ae-staging");
  }

  // Otro escritor puede tomar el bloqueo sin esperar: nadie se lo quedó tras un corte.
  bool LockIsFree(const fs::path &root) {
    try {
      Files::ExclusiveLock lock(root / "Games/Projects/.ae-authoring.lock", "authoring", std::chrono::milliseconds(0));
      return true;
    } catch (const Failure &) {
      return false;
    }
  }

  std::size_t CompleteProjects(const Catalog &catalog, const fs::path &root) {
    std::vector<Problem> problems;
    const ProjectSet set = LoadProjects(catalog, root, OFF, ResolveMode::Strict, problems);
    EXPECT_TRUE(problems.empty());
    return set.projects.size();
  }

  // Las seis fuentes del autor de IslaDemo: las cuatro entradas y el par Rules.
  std::map<std::string, std::string> AuthorHashes(const fs::path &root) {
    std::map<std::string, std::string> hashes;
    const SourcePaths paths = PathsFor("IslaDemo");
    const auto [header, source] = PartPaths("IslaDemo", "Rules");
    for (const std::string &path : {paths.config, paths.types, paths.header, paths.source, header, source}) {
      hashes[path] = Sha256Hex(ReadText(root / path));
    }
    return hashes;
  }

  void EditAuthorFiles(const fs::path &root) {
    for (const auto &[path, hash] : AuthorHashes(root)) {
      AppendText(root / path, "// cambio del autor\n");
    }
  }

  // Crear, editar el CPP, repetir: las fuentes conservan el estado anterior al segundo intento.
  void TestCreateIdempotence() {
    TestSupport::TempWorkspace workspace("ae_publish_create");
    const Catalog catalog = LoadCatalog(CATALOG);
    const fs::path root = workspace.Root() / "isla";

    const PublishReport created = Create(catalog, IslaRequest(root, catalog));
    EXPECT_TRUE(created.outcome == Outcome::Created && created.published.size() == 9);
    EXPECT_TRUE(ReadText(root / "Games/Projects/IslaDemo.json") == ISLA_DESCRIPTOR); // bytes del ejemplo de 05 §4
    EXPECT_TRUE(Clean(root) && LockIsFree(root));
    EXPECT_TRUE(CompleteProjects(catalog, root) == 1);

    AppendText(root / "Games/Source/IslaDemo.cpp", "// el autor sigue trabajando\n");
    const auto before = Snapshot(root);
    const PublishReport again = Create(catalog, IslaRequest(root, catalog));
    EXPECT_TRUE(again.outcome == Outcome::Unchanged && again.published.empty());
    EXPECT_TRUE(Snapshot(root) == before);

    // Mismo ID con otras opciones: conflicto explicado y nada cambia.
    CreateRequest retitled = IslaRequest(root, catalog);
    retitled.descriptor.menu.title = "Otra isla";
    FailureKind kind = FailureKind::Invalid;
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Create(catalog, retitled); }, &kind),
                           {"Games/Projects/IslaDemo.json", "already exists", "menu"}));
    EXPECT_TRUE(kind == FailureKind::Conflict && Snapshot(root) == before);

    // Un archivo ajeno en una ruta reclamada: conflicto sin escribir nada.
    const fs::path foreign = workspace.Root() / "ajeno";
    WriteText(foreign / "Games/Source/IslaDemo.cpp", "// de otro proyecto\n");
    const auto foreignBefore = Snapshot(foreign);
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Create(catalog, IslaRequest(foreign, catalog)); }, &kind),
                           {"Games/Source/IslaDemo.cpp", "does not belong to project 'IslaDemo'"}));
    EXPECT_TRUE(kind == FailureKind::Conflict && Snapshot(foreign) == foreignBefore);

    // Una raíz con CMakeLists.txt propio lo conserva: solo se añaden las rutas del proyecto.
    const fs::path existing = workspace.Root() / "raiz";
    WriteText(existing / "CMakeLists.txt", "# del autor\n");
    const PublishReport kept = Create(catalog, IslaRequest(existing, catalog));
    EXPECT_TRUE(kept.outcome == Outcome::Created && ReadText(existing / "CMakeLists.txt") == "# del autor\n");
    EXPECT_TRUE(std::ranges::find(kept.kept, "CMakeLists.txt") != kept.kept.end());
  }

  // --project nombra el proyecto CMake de una raíz nueva; --order fija posiciones de menú sin repetirlas.
  void TestProjectNameAndOrder() {
    TestSupport::TempWorkspace workspace("ae_publish_project");
    const Catalog catalog = LoadCatalog(CATALOG);
    const fs::path root = workspace.Root() / "demos";
    const auto request = [&](const std::string &id, std::optional<int> order) {
      CreateRequest created = IslaRequest(root, catalog);
      created.descriptor.id = id;
      created.descriptor.file = DescriptorPath(id);
      created.descriptor.parts.clear();
      created.descriptor.menu = {true, id, "", order};
      created.projectName = "demos";
      return created;
    };

    Create(catalog, request("Alfa", 1));
    const std::string cmake = ReadText(root / "CMakeLists.txt");
    EXPECT_TRUE(cmake.find("project(demos CXX)") != std::string::npos && cmake.find("ae_add_project(demos)") != std::string::npos);
    EXPECT_TRUE(ReadText(root / "Content/Config.json").find("\"windowTitle\": \"demos\"") != std::string::npos);
    EXPECT_TRUE(ReadText(root / "Games/Projects/Alfa.json").find("\"order\": 1") != std::string::npos);

    // Posición repetida: conflicto explicado antes de escribir; otra posición entra sin problema.
    const auto before = Snapshot(root);
    FailureKind kind = FailureKind::Invalid;
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Create(catalog, request("Beta", 1)); }, &kind),
                           {"Games/Projects/Alfa.json", "menu.order", "already uses position 1"}));
    EXPECT_TRUE(kind == FailureKind::Conflict && Snapshot(root) == before);
    EXPECT_TRUE(Create(catalog, request("Beta", 2)).outcome == Outcome::Created);

    // Un descriptor editado a mano con la misma posición lo detectan validate y registry.
    std::string beta = ReadText(root / "Games/Projects/Beta.json");
    beta.replace(beta.find("\"order\": 2"), 10, "\"order\": 1");
    WriteText(root / "Games/Projects/Beta.json", beta);
    std::vector<Problem> problems;
    LoadProjects(catalog, root, OFF, ResolveMode::Strict, problems);
    EXPECT_TRUE(HasProblem(problems, {"Games/Projects/Beta.json", "menu.order", "position 1 is already used by Games/Projects/Alfa.json"}));

    // Nombres de proyecto que CMake, el motor o Windows no admiten.
    for (const char *name : {"all", "AE-PROJECT", "awesome_engine", "Con", "2demos", "de mos"}) {
      CreateRequest invalid = request("Gamma", std::nullopt);
      invalid.projectName = name;
      EXPECT_TRUE(HasProblem(ProblemsOf([&] { Create(catalog, invalid); }, &kind), {"--project"}));
      EXPECT_TRUE(kind == FailureKind::Invalid);
    }
  }

  // Otro perfil para el mismo ID devuelve conflicto (catálogo de prueba con un segundo perfil disponible).
  void TestProfileConflict() {
    TestSupport::TempWorkspace workspace("ae_publish_profile");
    const fs::path catalogRoot = CopyCatalog(workspace.Root() / "catalog");
    WriteText(catalogRoot / "Catalog/Profiles/minimal-alt@1.json",
              ProfileJson("minimal-alt", 1, {"scene", "input", "render-2d"}));
    const Catalog catalog = LoadCatalog(catalogRoot);
    const fs::path root = workspace.Root() / "isla";
    Create(catalog, IslaRequest(root, catalog));
    const auto before = Snapshot(root);

    CreateRequest other = IslaRequest(root, catalog);
    other.descriptor.profile = "minimal-alt@1";
    FailureKind kind = FailureKind::Invalid;
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Create(catalog, other); }, &kind),
                           {"already exists", "profile \"minimal@1\" -> \"minimal-alt@1\""}));
    EXPECT_TRUE(kind == FailureKind::Conflict && Snapshot(root) == before);
  }

  // Interrupción tras cada paso de publicación y reintento: siempre un único proyecto completo.
  void TestInterruptionAtEachStep() {
    TestSupport::TempWorkspace workspace("ae_publish_steps");
    const Catalog catalog = LoadCatalog(CATALOG);
    const fs::path reference = workspace.Root() / "referencia";
    Create(catalog, IslaRequest(reference, catalog));
    const auto expected = Snapshot(reference);

    for (int step = 0; step <= LAST_CREATE_STEP; ++step) {
      const fs::path root = workspace.Root() / ("paso" + std::to_string(step));
      bool interrupted = false;
      try {
        Create(catalog, IslaRequest(root, catalog), InterruptAfter(step));
      } catch (const Interrupted &) {
        interrupted = true;
      }
      EXPECT_TRUE(interrupted);
      const bool marked = Exists(root / "Games/Projects/IslaDemo.json");
      EXPECT_TRUE(marked == (step >= DESCRIPTOR_STEP));
      // Antes de la marca ningún CPP parcial entra en el build: el conjunto publicado sigue vacío.
      EXPECT_TRUE(CompleteProjects(catalog, root) == (marked ? 1u : 0u));
      EXPECT_TRUE(LockIsFree(root));

      const PublishReport retry = Create(catalog, IslaRequest(root, catalog));
      EXPECT_TRUE(retry.outcome == (step >= DESCRIPTOR_STEP ? Outcome::Unchanged : Outcome::Recovered));
      EXPECT_TRUE(Snapshot(root) == expected && Clean(root));
      if (Snapshot(root) != expected) {
        std::fprintf(stderr, "  paso %d: el reintento no reproduce la publicación de referencia\n", step);
      }
    }

    // El autor edita un archivo ya publicado por el intento cortado: el reintento conserva sus bytes.
    const fs::path edited = workspace.Root() / "editado";
    try {
      Create(catalog, IslaRequest(edited, catalog), InterruptAfter(5));
    } catch (const Interrupted &) {
    }
    AppendText(edited / "Games/Include/IslaDemo.h", "// el autor ya empezó\n");
    const auto before = Snapshot(edited);
    FailureKind kind = FailureKind::Invalid;
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Create(catalog, IslaRequest(edited, catalog)); }, &kind),
                           {"Games/Include/IslaDemo.h", "changed after the interrupted create"}));
    EXPECT_TRUE(kind == FailureKind::Conflict && Snapshot(edited) == before);

    // Reintentar con otras opciones mientras hay un diario pendiente: conflicto que explica cómo seguir.
    const fs::path changed = workspace.Root() / "opciones";
    try {
      Create(catalog, IslaRequest(changed, catalog), InterruptAfter(3));
    } catch (const Interrupted &) {
    }
    CreateRequest other = IslaRequest(changed, catalog);
    other.descriptor.menu.title = "Otra isla";
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { Create(catalog, other); }), {".ae-journal", "with different options"}));
  }

  // 4D.2 (05 §4): scene-doc@1 publica además el nivel inicial, que va en el diario y nunca sobrescribe uno que ya esté.
  void TestTemplateContent() {
    TestSupport::TempWorkspace workspace("ae_publish_content");
    const Catalog catalog = LoadCatalog(CATALOG);
    const auto request = [&](const fs::path &root) {
      Descriptor descriptor;
      descriptor.catalogVersion = catalog.catalogVersion;
      descriptor.id = "IslaNiveles";
      descriptor.profile = "level-2d@1";
      descriptor.menu = {true, "Isla de niveles", "Llega a la meta"};
      descriptor.file = DescriptorPath(descriptor.id);
      return CreateRequest{root, descriptor, OFF};
    };
    const std::string level = "Content/Scenes/IslaNiveles/Main.json";
    const std::string expected = Text::NormalizeNewlines(ReadText(CATALOG / "Templates" / "scene-doc@1" / "Main.json.in"));

    // El plan lo enseña como nuevo, después de las fuentes y justo antes del descriptor.
    const fs::path root = workspace.Root() / "niveles";
    const CreatePlan plan = PlanCreate(catalog, request(root));
    const auto at = std::ranges::find(plan.files, level, [](const FilePlan &entry) { return entry.file.path; });
    EXPECT_TRUE(at != plan.files.end() && at->status == FileStatus::New && at->file.role == FileRole::Content);
    EXPECT_TRUE(at != plan.files.end() && std::next(at) != plan.files.end() && std::next(at)->file.role == FileRole::Descriptor);

    const PublishReport created = Create(catalog, request(root));
    EXPECT_TRUE(created.outcome == Outcome::Created && ReadText(root / level) == expected);
    EXPECT_TRUE(std::ranges::find(created.published, level) != created.published.end());
    EXPECT_TRUE(Clean(root) && LockIsFree(root) && CompleteProjects(catalog, root) == 1);
    const auto reference = Snapshot(root);

    // Un corte en cualquier paso, también el del nivel, se termina al repetir create.
    int steps = 0;
    for (int step = 0; step < 32; ++step) {
      const fs::path cut = workspace.Root() / ("corte" + std::to_string(step));
      bool interrupted = false;
      try {
        Create(catalog, request(cut), InterruptAfter(step));
      } catch (const Interrupted &) {
        interrupted = true;
      }
      if (!interrupted) {
        break;
      }
      ++steps;
      Create(catalog, request(cut));
      EXPECT_TRUE(Snapshot(cut) == reference && Clean(cut));
    }
    EXPECT_TRUE(steps >= 9); // diario, ocho archivos y el descriptor como marca final

    // Un nivel que ya estaba (el que deja una retirada, por ejemplo) se respeta byte a byte.
    const fs::path kept = workspace.Root() / "conservado";
    WriteText(kept / level, "{\"mio\": true}\n");
    std::optional<PublishReport> respected;
    const std::vector<Problem> conflicts = ProblemsOf([&] { respected = Create(catalog, request(kept)); });
    EXPECT_TRUE(conflicts.empty() && respected && respected->outcome == Outcome::Created);
    EXPECT_TRUE(ReadText(kept / level) == "{\"mio\": true}\n");
    EXPECT_TRUE(respected && std::ranges::find(respected->kept, level) != respected->kept.end());
    for (const Problem &problem : conflicts) {
      std::fprintf(stderr, "  %s\n", Format(problem).c_str());
    }
  }

  // Dos autores crean el mismo ID a la vez: un proyecto completo, o un conflicto explicado si piden otra cosa.
  void TestConcurrentCreate() {
    TestSupport::TempWorkspace workspace("ae_publish_concurrent");
    const Catalog catalog = LoadCatalog(CATALOG);
    const fs::path reference = workspace.Root() / "referencia";
    Create(catalog, IslaRequest(reference, catalog));
    const auto expected = Snapshot(reference);

    for (int round = 0; round < 4; ++round) {
      const fs::path root = workspace.Root() / ("igual" + std::to_string(round));
      const bool different = round % 2 == 1; // las rondas impares piden otro título
      std::latch start(2);
      std::array<std::optional<Outcome>, 2> outcomes;
      std::array<std::optional<FailureKind>, 2> failures;
      const auto author = [&](int index) {
        CreateRequest request = IslaRequest(root, catalog);
        if (different && index == 1) {
          request.descriptor.menu.title = "Isla rival";
        }
        start.arrive_and_wait();
        try {
          outcomes[index] = Create(catalog, request).outcome;
        } catch (const Failure &failure) {
          failures[index] = failure.Kind();
        }
      };
      std::thread first(author, 0);
      std::thread second(author, 1);
      first.join();
      second.join();

      const int created = (outcomes[0] == Outcome::Created) + (outcomes[1] == Outcome::Created);
      EXPECT_TRUE(created == 1); // exactamente uno publica
      if (different) {
        const int conflicts = (failures[0] == FailureKind::Conflict) + (failures[1] == FailureKind::Conflict);
        EXPECT_TRUE(conflicts == 1);
      } else {
        const int unchanged = (outcomes[0] == Outcome::Unchanged) + (outcomes[1] == Outcome::Unchanged);
        EXPECT_TRUE(unchanged == 1 && !failures[0] && !failures[1]);
        EXPECT_TRUE(Snapshot(root) == expected);
      }
      EXPECT_TRUE(Clean(root) && CompleteProjects(catalog, root) == 1);
    }
  }

  // add-part: solo añade el nombre a parts, conserva las ediciones y detecta escritores concurrentes.
  void TestAddPart() {
    TestSupport::TempWorkspace workspace("ae_publish_parts");
    const Catalog catalog = LoadCatalog(CATALOG);
    const fs::path root = workspace.Root() / "isla";
    Create(catalog, IslaRequest(root, catalog));
    EditAuthorFiles(root);
    const auto authored = AuthorHashes(root);
    const auto readDescriptor = [&] { return nlohmann::ordered_json::parse(ReadText(root / "Games/Projects/IslaDemo.json")); };
    const nlohmann::ordered_json original = readDescriptor();

    const PublishReport added = AddPart(catalog, root, "IslaDemo", "Extra");
    EXPECT_TRUE(added.outcome == Outcome::Created && added.published.size() == 3);
    EXPECT_TRUE(Exists(root / "Games/Include/IslaDemo/Extra.h") && Exists(root / "Games/Source/IslaDemo/Extra.cpp"));
    nlohmann::ordered_json withExtra = readDescriptor();
    EXPECT_TRUE(withExtra["parts"] == nlohmann::ordered_json({"Rules", "Extra"}));
    withExtra["parts"] = original["parts"];
    EXPECT_TRUE(withExtra.dump() == original.dump()); // el resto de campos y su orden, intactos
    EXPECT_TRUE(AuthorHashes(root) == authored && Clean(root));

    const auto before = Snapshot(root);
    EXPECT_TRUE(AddPart(catalog, root, "IslaDemo", "Extra").outcome == Outcome::Unchanged && Snapshot(root) == before);

    // Archivo ajeno en una ruta reclamada por un par nuevo.
    WriteText(root / "Games/Include/IslaDemo/Ajeno.h", "// de otra persona\n");
    const auto withForeign = Snapshot(root);
    FailureKind kind = FailureKind::Invalid;
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { AddPart(catalog, root, "IslaDemo", "Ajeno"); }, &kind),
                           {"Games/Include/IslaDemo/Ajeno.h", "already exists"}));
    EXPECT_TRUE(kind == FailureKind::Conflict && Snapshot(root) == withForeign);
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { AddPart(catalog, root, "IslaDemo", "RULES"); }, &kind), {"same file on Windows"}));
    EXPECT_TRUE(kind == FailureKind::Invalid);

    // Dos escritores desde la misma huella, en ambos órdenes: el segundo recibe conflicto y reintenta.
    for (const bool reversed : {false, true}) {
      const std::string a = reversed ? "Delta" : "Alpha";
      const std::string b = reversed ? "Gamma" : "Beta";
      const PreparedPart first = PrepareAddPart(catalog, root, "IslaDemo", a);
      const PreparedPart second = PrepareAddPart(catalog, root, "IslaDemo", b);
      const PreparedPart &winner = reversed ? second : first;
      const PreparedPart &loser = reversed ? first : second;
      EXPECT_TRUE(CommitAddPart(winner).outcome == Outcome::Created);
      EXPECT_TRUE(HasProblem(ProblemsOf([&] { CommitAddPart(loser); }, &kind), {"Games/Projects/IslaDemo.json", "changed since add-part read it"}));
      EXPECT_TRUE(kind == FailureKind::Conflict && !Exists(root / ("Games/Include/IslaDemo/" + loser.part + ".h")));
      EXPECT_TRUE(CommitAddPart(PrepareAddPart(catalog, root, "IslaDemo", loser.part)).outcome == Outcome::Created);
    }
    EXPECT_TRUE(readDescriptor()["parts"] == nlohmann::ordered_json({"Rules", "Extra", "Alpha", "Beta", "Gamma", "Delta"}));
    EXPECT_TRUE(AuthorHashes(root) == authored && CompleteProjects(catalog, root) == 1);
  }

  // Editar un campo del descriptor (05 §6; lo usa el editor desde 4C.2B): solo cambia ese campo, no deja la raíz con un
  // problema nuevo y no pisa a otro escritor.
  void TestDescriptorEdit() {
    TestSupport::TempWorkspace workspace("ae_publish_edit");
    const Catalog catalog = LoadCatalog(CATALOG);
    const fs::path root = workspace.Root() / "isla";
    Create(catalog, IslaRequest(root, catalog));
    Descriptor faro = IslaDescriptor(catalog);
    faro.id = "FaroDemo";
    faro.file = DescriptorPath(faro.id);
    faro.parts.clear();
    faro.menu.order = 5;
    Create(catalog, {root, faro, OFF});
    const fs::path file = root / "Games/Projects/IslaDemo.json";
    const auto readDescriptor = [&] { return nlohmann::ordered_json::parse(ReadText(file)); };
    const nlohmann::ordered_json original = readDescriptor();
    WriteText(root / "Content/Textures/Isla/Palmera.png", "png");
    const auto setAssets = [](std::vector<std::string> assets) {
      return [assets](std::string_view bytes) { return SetAssetsInDescriptor(bytes, assets); };
    };

    // assets entra antes de menu, como lo escribiría create, y el resto queda igual y en su orden.
    EXPECT_TRUE(CommitDescriptorEdit(PrepareDescriptorEdit(catalog, root, "IslaDemo", setAssets({"Textures/Isla/Palmera.png"}))).outcome == Outcome::Created);
    nlohmann::ordered_json edited = readDescriptor();
    EXPECT_TRUE(edited["assets"] == nlohmann::ordered_json({"Textures/Isla/Palmera.png"}));
    std::vector<std::string> keys;
    for (auto it = edited.begin(); it != edited.end(); ++it) {
      keys.push_back(it.key());
    }
    EXPECT_TRUE(keys == (std::vector<std::string>{"schemaVersion", "catalogVersion", "id", "profile", "enable", "disable", "parts", "assets", "menu"}));
    edited.erase("assets");
    EXPECT_TRUE(edited.dump() == original.dump() && Clean(root));
    const auto withAsset = Snapshot(root);
    const PreparedEdit same = PrepareDescriptorEdit(catalog, root, "IslaDemo", setAssets({"Textures/Isla/Palmera.png"}));
    EXPECT_TRUE(!same.changed && CommitDescriptorEdit(same).outcome == Outcome::Unchanged && Snapshot(root) == withAsset);

    // Un resultado que validate rechazaría no se escribe: un asset que no existe, otra posición ya ocupada, otro ID.
    FailureKind kind = FailureKind::Conflict;
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { PrepareDescriptorEdit(catalog, root, "IslaDemo", setAssets({"Textures/Falta.png"})); }, &kind),
                           {"Games/Projects/IslaDemo.json", "assets[0]", "does not exist under Content/"}));
    EXPECT_TRUE(kind == FailureKind::Invalid && Snapshot(root) == withAsset);
    MenuEntry menu = IslaDescriptor(catalog).menu;
    menu.order = 5;
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { PrepareDescriptorEdit(catalog, root, "IslaDemo", [&menu](std::string_view bytes) { return SetMenuInDescriptor(bytes, menu); }); }, &kind),
                           {"position 5 is already used"}));
    EXPECT_TRUE(kind == FailureKind::Invalid && Snapshot(root) == withAsset);
    EXPECT_TRUE(HasProblem(ProblemsOf([&] {
                             PrepareDescriptorEdit(catalog, root, "IslaDemo", [](std::string_view bytes) {
                               nlohmann::ordered_json json = nlohmann::ordered_json::parse(bytes);
                               json["id"] = "OtraIsla";
                               return json.dump(2) + "\n";
                             });
                           }, &kind),
                           {"cannot change the ID"}));
    EXPECT_TRUE(Snapshot(root) == withAsset);

    // Solo cambia menu; un problema que ya tenía otro juego de la raíz no impide editar este.
    WriteText(root / "Games/Projects/FaroDemo.json", SetAssetsInDescriptor(ReadText(root / "Games/Projects/FaroDemo.json"), {"Textures/Borrado.png"}));
    menu.order = 2;
    menu.title = "Isla de prueba II";
    EXPECT_TRUE(CommitDescriptorEdit(PrepareDescriptorEdit(catalog, root, "IslaDemo", [&menu](std::string_view bytes) { return SetMenuInDescriptor(bytes, menu); })).outcome ==
                Outcome::Created);
    nlohmann::ordered_json renamed = readDescriptor();
    EXPECT_TRUE(renamed["menu"]["title"] == "Isla de prueba II" && renamed["menu"]["order"] == 2);
    renamed["menu"] = original["menu"];
    renamed.erase("assets");
    EXPECT_TRUE(renamed.dump() == original.dump());

    // Otro escritor cambia el descriptor entre la preparación y la publicación: conflicto, y sus bytes se conservan.
    const PreparedEdit late = PrepareDescriptorEdit(catalog, root, "IslaDemo", setAssets({}));
    const std::string other = ReadText(file) + "\n";
    WriteText(file, other);
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { CommitDescriptorEdit(late); }, &kind), {"Games/Projects/IslaDemo.json", "changed since the editor read it"}));
    EXPECT_TRUE(kind == FailureKind::Conflict && ReadText(file) == other && Clean(root));
    // Preparada de nuevo sobre lo vigente, entra: assets vacío desaparece del archivo, como en create.
    EXPECT_TRUE(CommitDescriptorEdit(PrepareDescriptorEdit(catalog, root, "IslaDemo", setAssets({}))).outcome == Outcome::Created);
    EXPECT_TRUE(!readDescriptor().contains("assets"));

    // characterCatalog (CharacterLab al publicar, 5B.4): sin él entra el último, como en create; con él conserva su sitio. Nada más cambia.
    const std::string plain = ReadText(file);
    const std::string first = SetCharacterCatalogInDescriptor(plain, {"tiles", "1.0.0", "Characters/Tiles/1.0.0/catalog.json"});
    nlohmann::ordered_json withCatalog = nlohmann::ordered_json::parse(first);
    std::vector<std::string> order;
    for (auto it = withCatalog.begin(); it != withCatalog.end(); ++it) {
      order.push_back(it.key());
    }
    EXPECT_TRUE(!order.empty() && order.back() == "characterCatalog");
    EXPECT_TRUE(withCatalog["characterCatalog"].dump() == R"({"catalogId":"tiles","catalogVersion":"1.0.0","manifest":"Characters/Tiles/1.0.0/catalog.json"})");
    withCatalog.erase("characterCatalog");
    EXPECT_TRUE(withCatalog.dump() == nlohmann::ordered_json::parse(plain).dump());
    const std::string second = SetCharacterCatalogInDescriptor(first, {"tiles", "1.1.0", "Characters/Tiles/1.1.0/catalog.json"});
    nlohmann::ordered_json moved = nlohmann::ordered_json::parse(second);
    std::vector<std::string> movedOrder;
    for (auto it = moved.begin(); it != moved.end(); ++it) {
      movedOrder.push_back(it.key());
    }
    EXPECT_TRUE(movedOrder == order && moved["characterCatalog"]["catalogVersion"] == "1.1.0" && moved["characterCatalog"]["manifest"] == "Characters/Tiles/1.1.0/catalog.json");
    EXPECT_TRUE(SetCharacterCatalogInDescriptor(second, {"tiles", "1.1.0", "Characters/Tiles/1.1.0/catalog.json"}) == second);
  }

  // add-part interrumpido antes y después de publicar el par y durante el cambio del descriptor.
  void TestAddPartInterruption() {
    TestSupport::TempWorkspace workspace("ae_publish_part_steps");
    const Catalog catalog = LoadCatalog(CATALOG);
    const fs::path reference = workspace.Root() / "referencia";
    Create(catalog, IslaRequest(reference, catalog));
    AddPart(catalog, reference, "IslaDemo", "Extra");
    const auto expected = Snapshot(reference);

    for (int step = 0; step <= 4; ++step) { // 0 diario, 1 cabecera, 2 fuente, 3 descriptor, 4 limpieza
      const fs::path root = workspace.Root() / ("paso" + std::to_string(step));
      Create(catalog, IslaRequest(root, catalog));
      bool interrupted = false;
      try {
        AddPart(catalog, root, "IslaDemo", "Extra", InterruptAfter(step));
      } catch (const Interrupted &) {
        interrupted = true;
      }
      EXPECT_TRUE(interrupted && LockIsFree(root));
      const std::string descriptor = ReadText(root / "Games/Projects/IslaDemo.json");
      EXPECT_TRUE((descriptor.find("\"Extra\"") != std::string::npos) == (step >= 3));
      EXPECT_TRUE(CompleteProjects(catalog, root) == 1); // antes de la marca el build anterior sigue compilando

      AddPart(catalog, root, "IslaDemo", "Extra");
      EXPECT_TRUE(Snapshot(root) == expected && Clean(root));
      const nlohmann::ordered_json parts = nlohmann::ordered_json::parse(ReadText(root / "Games/Projects/IslaDemo.json"))["parts"];
      EXPECT_TRUE(parts == nlohmann::ordered_json({"Rules", "Extra"})); // una sola entrada
    }
  }

  // registry: bytes estables, visibilidad desde el descriptor y fallo antes de publicar un conjunto inválido.
  void TestRegistry() {
    TestSupport::TempWorkspace workspace("ae_publish_registry");
    const Catalog catalog = LoadCatalog(CATALOG);
    const fs::path root = workspace.Root() / "isla";
    const fs::path out = workspace.Root() / "build/Generated";
    Create(catalog, IslaRequest(root, catalog));
    CreateRequest hidden = IslaRequest(root, catalog);
    hidden.descriptor.id = "IslaOculta";
    hidden.descriptor.file = DescriptorPath("IslaOculta");
    hidden.descriptor.enable.clear();
    hidden.descriptor.parts.clear();
    hidden.descriptor.menu = {false, "Isla oculta", "Solo por nombre"};
    Create(catalog, hidden);

    const RegistryReport first = WriteRegistry(catalog, {root, out, OFF});
    EXPECT_TRUE(first.projects == 2 && first.written.size() == 4 && Exists(out / "registry.stamp"));
    const auto generated = Snapshot(out);
    const RegistryReport second = WriteRegistry(catalog, {root, out, OFF});
    EXPECT_TRUE(second.written.empty() && second.unchanged.size() == 4 && Snapshot(out) == generated);
    const std::string source = ReadText(out / "ProjectRegistry.cpp");
    EXPECT_TRUE(source.find("AddScene(scenes, \"IslaOculta\"") != std::string::npos);
    EXPECT_TRUE(source.find("games.push_back({\"IslaDemo\"") != std::string::npos);
    EXPECT_TRUE(source.find("games.push_back({\"IslaOculta\"") == std::string::npos);

    // El autor oculta IslaDemo en su descriptor: desaparece el botón, la escena sigue y sus fuentes no se tocan.
    const auto authored = AuthorHashes(root);
    const fs::path descriptor = root / "Games/Projects/IslaDemo.json";
    std::string text = ReadText(descriptor);
    text.replace(text.find("\"visible\": true"), 15, "\"visible\": false");
    WriteText(descriptor, text);
    const RegistryReport hiddenNow = WriteRegistry(catalog, {root, out, OFF});
    EXPECT_TRUE(std::ranges::find(hiddenNow.written, "ProjectRegistry.cpp") != hiddenNow.written.end());
    const std::string updated = ReadText(out / "ProjectRegistry.cpp");
    EXPECT_TRUE(updated.find("void AppendMenuEntries(std::vector<GameEntry> &) {}") != std::string::npos);
    EXPECT_TRUE(updated.find("AddScene(scenes, \"IslaDemo\"") != std::string::npos);
    const auto regenerated = Snapshot(out);
    EXPECT_TRUE(WriteRegistry(catalog, {root, out, OFF}).written.empty() && Snapshot(out) == regenerated);
    EXPECT_TRUE(AuthorHashes(root) == authored);

    // Un módulo que exige una opción apagada (la LAN de 7B en este build OFF) o un descriptor duplicado: falla antes de publicar; los derivados anteriores quedan y la marca se invalida.
    const fs::path secret = root / "Games/Projects/IslaOculta.json";
    const std::string secretText = ReadText(secret);
    std::string broken = secretText;
    broken.replace(broken.find("\"enable\": []"), 12, "\"enable\": [\"lan\"]");
    WriteText(secret, broken);
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { WriteRegistry(catalog, {root, out, OFF}); }), {"Games/Projects/IslaOculta.json", "enable[0]", "requires AE_ENABLE_LAN=ON"}));
    auto withoutStamp = regenerated;
    withoutStamp.erase("registry.stamp");
    EXPECT_TRUE(Snapshot(out) == withoutStamp);
    WriteText(secret, secretText);
    WriteText(root / "Games/Projects/IslaCopia.json", ReadText(descriptor)); // otro archivo con el id IslaDemo
    EXPECT_TRUE(HasProblem(ProblemsOf([&] { WriteRegistry(catalog, {root, out, OFF}); }), {"Games/Projects/IslaCopia.json", "id"}));
    fs::remove(root / "Games/Projects/IslaCopia.json");

    // Retirar un descriptor elimina su cabecera de capacidades derivada.
    fs::remove(secret);
    const RegistryReport removed = WriteRegistry(catalog, {root, out, OFF});
    EXPECT_TRUE(removed.projects == 1 && removed.removed == std::vector<std::string>({"IslaOcultaCapabilities.h"}));
    EXPECT_TRUE(!Exists(out / "IslaOcultaCapabilities.h") && Exists(out / "registry.stamp"));

    // Interrupción dentro de registry: la marca solo aparece al final y el reintento la repone.
    std::string visible = ReadText(descriptor);
    visible.replace(visible.find("\"visible\": false"), 16, "\"visible\": true");
    WriteText(descriptor, visible);
    for (int step = 0; step <= 1; ++step) { // 0 tras preparar, 1 tras sustituir ProjectRegistry.cpp
      try {
        WriteRegistry(catalog, {root, out, OFF}, InterruptAfter(step));
      } catch (const Interrupted &) {
      }
      EXPECT_TRUE(!Exists(out / "registry.stamp"));
    }
    WriteRegistry(catalog, {root, out, OFF});
    EXPECT_TRUE(Exists(out / "registry.stamp"));
    EXPECT_TRUE(ReadText(out / "ProjectRegistry.cpp").find("games.push_back({\"IslaDemo\"") != std::string::npos);
  }

  // Un proyecto ajeno a ambos juegos elige perfil, añade Rules y después declara su catálogo de personajes (F5A: character-2d publicada).
  void TestCharacterCatalogRule() {
    TestSupport::TempWorkspace workspace("ae_publish_characters");
    const Catalog catalog = LoadCatalog(CATALOG);
    const fs::path root = workspace.Root() / "atlas";

    CreateRequest atlas = IslaRequest(root, catalog);
    atlas.descriptor.id = "Atlas";
    atlas.descriptor.file = DescriptorPath("Atlas");
    atlas.descriptor.enable = {"character-2d"};
    atlas.descriptor.parts = {};
    atlas.descriptor.menu = {true, "Atlas", ""};
    Create(catalog, atlas);
    AddPart(catalog, root, "Atlas", "Rules");
    CreateRequest compass = atlas;
    compass.descriptor.id = "Brujula";
    compass.descriptor.file = DescriptorPath("Brujula");
    compass.descriptor.enable = {};
    Create(catalog, compass);

    const auto declare = [&](const std::string &id, const std::string &catalogId, const std::string &manifest) {
      nlohmann::ordered_json json = nlohmann::ordered_json::parse(ReadText(root / DescriptorPath(id)));
      json["characterCatalog"] = {{"catalogId", catalogId}, {"catalogVersion", "1.0.0"}, {"manifest", manifest}};
      WriteText(root / DescriptorPath(id), json.dump(2) + "\n");
    };
    // El manifiesto que lee el host: la cabecera y lo que cita; el resto es del Character System.
    const fs::path manifestPath = root / "Content/Characters/Atlas/1.0.0/catalog.json";
    const auto manifest = [&](const nlohmann::json &changes) {
      nlohmann::json json = {{"schemaVersion", 1}, {"catalogId", "atlas"}, {"catalogVersion", "1.0.0"}, {"imports", nlohmann::json::array()},
                             {"definitions", nlohmann::json::array()}, {"parts", nlohmann::json::array()}, {"rigs2d", nlohmann::json::array()},
                             {"clips2d", nlohmann::json::array()}, {"pages", nlohmann::json::array()}};
      json.update(changes);
      WriteText(manifestPath, json.dump(2) + "\n");
    };
    const auto load = [&] {
      std::vector<Problem> found;
      const ProjectSet set = LoadProjects(catalog, root, OFF, ResolveMode::Strict, found);
      return std::pair{set, found};
    };
    declare("Atlas", "atlas", "Characters/Atlas/1.0.0/catalog.json");
    WriteText(root / "Content/Characters/Atlas/1.0.0/parts/hero.json", "{}\n");
    WriteText(root / "Content/Textures/Atlas/1.0.0/body.png", "png");
    manifest({{"parts", {"parts/hero.json"}}, {"pages", {{{"pageId", "body"}, {"texture", "Atlas/1.0.0/body.png"}}}}});
    // Con el catálogo real, character-2d está disponible: validate y registry aceptan el manifiesto y emiten la fila (05 §4).
    auto [set, problems] = load();
    EXPECT_TRUE(problems.empty() && set.projects.size() == 2);
    const std::vector<RegistryFile> files = RenderRegistry(catalog, set.projects);
    bool row = false;
    bool capability = false;
    for (const RegistryFile &generated : files) {
      // Una sola fila: Brujula no declara catálogo.
      if (generated.bytes.find("CATALOG_REFERENCES") != std::string::npos) {
        row = generated.bytes.find("{\"Atlas\", \"atlas\", \"1.0.0\", \"Characters/Atlas/1.0.0/catalog.json\"},") != std::string::npos &&
              generated.bytes.find("std::array<CatalogReference, 1>") != std::string::npos;
      }
      // Las capacidades de Atlas incluyen la cabecera del compositor: el compilador comprueba que puede usarla.
      capability = capability || (generated.name.find("Atlas") != std::string::npos &&
                                  generated.bytes.find("#include \"Graphics/Characters/CharacterSprite2D.h\"") != std::string::npos);
    }
    EXPECT_TRUE(row && capability);

    // El host rechaza, con proyecto y campo, lo que el motor no podría abrir; cada caso parte del manifiesto bueno.
    const auto rejects = [&](const std::function<void()> &breakIt, std::initializer_list<std::string_view> expected) {
      breakIt();
      const bool found = HasProblem(load().second, expected);
      manifest({{"parts", {"parts/hero.json"}}, {"pages", {{{"pageId", "body"}, {"texture", "Atlas/1.0.0/body.png"}}}}});
      declare("Atlas", "atlas", "Characters/Atlas/1.0.0/catalog.json");
      return found;
    };
    EXPECT_TRUE(rejects([&] { fs::remove(manifestPath); }, {"Games/Projects/Atlas.json", "characterCatalog.manifest", "does not exist under Content/"}));
    EXPECT_TRUE(rejects([&] { manifest({{"catalogVersion", "1.0.1"}}); }, {"Games/Projects/Atlas.json", "characterCatalog", "atlas@1.0.1", "atlas@1.0.0"}));
    EXPECT_TRUE(rejects([&] { manifest({{"catalogId", "brujula"}}); }, {"characterCatalog", "brujula@1.0.0, not the declared atlas@1.0.0"}));
    EXPECT_TRUE(rejects([&] { manifest({{"schemaVersion", 2}}); }, {"characterCatalog.manifest", "schemaVersion 1"}));
    EXPECT_TRUE(rejects([&] { WriteText(manifestPath, "{ not json"); }, {"characterCatalog.manifest", "not a readable JSON object"}));
    EXPECT_TRUE(rejects([&] { manifest({{"parts", {"parts/missing.json"}}}); }, {"characterCatalog.manifest", "Characters/Atlas/1.0.0/parts/missing.json"}));
    // Las plantillas de rig (5D.1) se citan igual que los rigs: una que falta se diagnostica antes de compilar.
    EXPECT_TRUE(rejects([&] { manifest({{"rigTemplates", {"rigs/missing.template.json"}}}); },
                        {"characterCatalog.manifest", "Characters/Atlas/1.0.0/rigs/missing.template.json"}));
    // Y las plantillas de clip (5E.1).
    EXPECT_TRUE(rejects([&] { manifest({{"clipTemplates", {"clips/missing.template.json"}}}); },
                        {"characterCatalog.manifest", "Characters/Atlas/1.0.0/clips/missing.template.json"}));
    EXPECT_TRUE(rejects([&] { manifest({{"pages", {{{"texture", "Atlas/1.0.0/missing.png"}}}}}); }, {"characterCatalog.manifest", "Textures/Atlas/1.0.0/missing.png"}));
    EXPECT_TRUE(rejects([&] { manifest({{"imports", {{{"manifest", "Characters/Common/1.0.0/catalog.json"}}}}}); },
                        {"characterCatalog.manifest", "Characters/Common/1.0.0/catalog.json"}));
    EXPECT_TRUE(rejects([&] { manifest({{"parts", {"Parts/hero.json"}}}); }, {"characterCatalog.manifest", "exact capitalization"}));
    // La carpeta del manifiesto lleva su versión, como la lee el Character System.
    EXPECT_TRUE(rejects([&] {
      WriteText(root / "Content/Characters/Atlas/catalog.json", ReadText(manifestPath));
      declare("Atlas", "atlas", "Characters/Atlas/catalog.json");
    }, {"characterCatalog.manifest", "Characters/<owner>/1.0.0/"}));
    EXPECT_TRUE(load().second.empty());

    // characterCatalog no activa módulos: sin character-2d en el conjunto resuelto se rechaza.
    declare("Brujula", "brujula", "Characters/Brujula/1.0.0/catalog.json");
    EXPECT_TRUE(HasProblem(load().second, {"Games/Projects/Brujula.json", "characterCatalog", "resolved set"}));

    // Un catálogo de módulos en el que character-2d siguiera planificada no deja publicar la referencia.
    const fs::path catalogRoot = CopyCatalog(workspace.Root() / "catalog");
    WriteText(catalogRoot / "Catalog/Modules/character-2d.json", ModuleJson("character-2d", "planned", {"render-2d", "animation", "resources"}, {}, {}, "Graphics/Characters"));
    std::vector<Problem> planned;
    LoadProjects(LoadCatalog(catalogRoot), root, OFF, ResolveMode::Strict, planned);
    EXPECT_TRUE(HasProblem(planned, {"Games/Projects/Atlas.json", "characterCatalog", "planned for phase"}));
  }} // namespace

int main() {
  TestCreateIdempotence();
  TestProjectNameAndOrder();
  TestProfileConflict();
  TestInterruptionAtEachStep();
  TestTemplateContent();
  TestConcurrentCreate();
  TestAddPart();
  TestDescriptorEdit();
  TestAddPartInterruption();
  TestRegistry();
  TestCharacterCatalogRule();
  return TestSupport::Result();
}
