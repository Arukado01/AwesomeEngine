#include "GeneratorSupport.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Registry.h"
#include "ProjectGenerator/Resolver.h"
#include "TempWorkspace.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace AeProject;
using namespace GeneratorSupport;

namespace {
  std::vector<std::string> Ids(const Resolution &resolution) {
    std::vector<std::string> ids;
    for (const ResolvedModule &module : resolution.modules) {
      ids.push_back(module.id);
    }
    return ids;
  }

  std::size_t IndexOf(const std::vector<std::string> &ids, const std::string &id) {
    return static_cast<std::size_t>(std::ranges::find(ids, id) - ids.begin());
  }

  const ResolvedModule *Find(const Resolution &resolution, const std::string &id) {
    const auto found = std::ranges::find(resolution.modules, id, &ResolvedModule::id);
    return found == resolution.modules.end() ? nullptr : &*found;
  }

  std::string Describe(const Resolution &resolution) {
    std::string text;
    for (const ResolvedModule &module : resolution.modules) {
      text += module.id + ":" + ReasonText(module) + ";";
    }
    return text;
  }

  Descriptor Fixture(const Catalog &catalog, const std::string &profile = "fixture@1") {
    Descriptor descriptor;
    descriptor.catalogVersion = catalog.catalogVersion;
    descriptor.id = "Fixture";
    descriptor.profile = profile;
    descriptor.menu = {true, "Fixture", ""};
    descriptor.file = DescriptorPath(descriptor.id);
    return descriptor;
  }

  // Vectores oficiales de FIPS 180-4 y el caso de relleno en dos bloques.
  void TestSha256() {
    EXPECT_TRUE(Sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_TRUE(Sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    EXPECT_TRUE(Sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
                "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    EXPECT_TRUE(Sha256Hex(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    Sha256 pieces;
    pieces.Update("ab");
    pieces.Update("c");
    EXPECT_TRUE(pieces.HexDigest() == Sha256Hex("abc")); // por trozos o de una vez, la misma huella
  }

  void TestText() {
    EXPECT_TRUE(Text::IsValidUtf8("men\xC3\xBA"));
    EXPECT_TRUE(Text::IsValidUtf8("\xF0\x9F\x8C\xB4")); // fuera del plano básico
    EXPECT_FALSE(Text::IsValidUtf8("\xC3"));             // cortado
    EXPECT_FALSE(Text::IsValidUtf8("\xC0\xAF"));         // codificación sobrelarga
    EXPECT_FALSE(Text::IsValidUtf8("\xED\xA0\x80"));     // sustituto UTF-16
    EXPECT_FALSE(Text::IsValidUtf8("\xF4\x90\x80\x80")); // más allá de U+10FFFF
    EXPECT_FALSE(Text::IsValidUtf8("\x80"));
    EXPECT_TRUE(Text::CodePoints("men\xC3\xBA") == 4);

    // El literal escapado es ASCII puro y, compilado, reproduce exactamente los bytes originales.
    const std::string tricky = "Comillas \" barra \\ salto\nmen\xC3\xBA tab\t\x01" "fin";
    EXPECT_TRUE(Text::CppLiteral(tricky) == "\"Comillas \\\" barra \\\\ salto\\nmen\\303\\272 tab\\t\\001fin\"");
    EXPECT_TRUE(std::string("Comillas \" barra \\ salto\nmen\303\272 tab\t\001fin") == tricky);

    EXPECT_TRUE(Text::IsIdentifier("IslaDemo"));
    EXPECT_TRUE(Text::IsIdentifier("Isla2"));
    EXPECT_TRUE(Text::IsIdentifier(std::string(48, 'A')));
    EXPECT_FALSE(Text::IsIdentifier(std::string(49, 'A')));
    EXPECT_FALSE(Text::IsIdentifier("islaDemo"));
    EXPECT_FALSE(Text::IsIdentifier("Isla_Demo"));
    EXPECT_FALSE(Text::IsIdentifier("Isla-Demo"));
    EXPECT_FALSE(Text::IsIdentifier("2Isla"));
    EXPECT_FALSE(Text::IsIdentifier(""));
    EXPECT_FALSE(Text::IsIdentifier("Isl\xC3\xA1"));

    EXPECT_TRUE(Text::IsWindowsDeviceName("Con"));
    EXPECT_TRUE(Text::IsWindowsDeviceName("NUL"));
    EXPECT_TRUE(Text::IsWindowsDeviceName("Com1"));
    EXPECT_TRUE(Text::IsWindowsDeviceName("lpt9"));
    EXPECT_FALSE(Text::IsWindowsDeviceName("Console"));
    EXPECT_FALSE(Text::IsWindowsDeviceName("Com10"));

    EXPECT_TRUE(Text::IsModuleId("render-2d"));
    EXPECT_FALSE(Text::IsModuleId("Render"));
    EXPECT_FALSE(Text::IsModuleId("a--b"));
    EXPECT_FALSE(Text::IsModuleId("a-"));
    EXPECT_FALSE(Text::IsModuleId("-a"));
    EXPECT_TRUE(Text::IsTargetName("demos"));
    EXPECT_TRUE(Text::IsTargetName("Awesome-Demos_2"));
    EXPECT_FALSE(Text::IsTargetName("2demos"));
    EXPECT_FALSE(Text::IsTargetName("demos!"));
    EXPECT_FALSE(Text::IsTargetName(""));
    EXPECT_FALSE(Text::IsTargetName(std::string(49, 'd')));
    EXPECT_TRUE(Text::MacroName("render-2d") == "RENDER_2D");
    EXPECT_TRUE(Text::IsCppKeyword("class"));
    EXPECT_FALSE(Text::IsCppKeyword("Class"));

    EXPECT_TRUE(Text::NormalizeNewlines("a\r\nb\rc\n") == "a\nb\nc\n");
    EXPECT_TRUE(Text::RelativePathProblem("Textures/Isla/mapa.png").empty());
    EXPECT_FALSE(Text::RelativePathProblem("../fuera.png").empty());
    EXPECT_FALSE(Text::RelativePathProblem("/raiz.png").empty());
    EXPECT_FALSE(Text::RelativePathProblem("C:/unidad.png").empty());
    EXPECT_FALSE(Text::RelativePathProblem("barra\\invertida.png").empty());
    EXPECT_FALSE(Text::RelativePathProblem("doble//barra.png").empty());
    EXPECT_FALSE(Text::RelativePathProblem("").empty());
  }

  // El catálogo publicado: minimal@1 desde la fase 4, tactical-hex@1 desde 6A y tactical-stealth@1 desde 7A.1.
  void TestPublishedCatalog() {
    const Catalog catalog = LoadCatalog(CATALOG);
    const Profile *minimal = catalog.FindProfile("minimal@1");
    EXPECT_TRUE(minimal && minimal->available && minimal->templateId == "scene-basic@1" && minimal->context == "general");
    if (minimal) {
      EXPECT_TRUE(minimal->required == std::vector<std::string>({"scene", "input", "render-2d"}));
    }
    // 6A publica tactical-hex@1 con su muestra hex-demo@1, y 7A.1, tactical-stealth@1 con stealth-demo@1.
    const Profile *hex = catalog.FindProfile("tactical-hex@1");
    EXPECT_TRUE(hex && hex->available && hex->phase.empty() && hex->templateId == "hex-demo@1");
    if (hex) {
      EXPECT_TRUE(hex->required == std::vector<std::string>({"scene", "input", "render-2d", "hex-grid", "weighted-search", "axono-view"}));
      EXPECT_TRUE(hex->acceptanceTest.starts_with("tools.project_hex_sample"));
    }
    const Profile *stealth = catalog.FindProfile("tactical-stealth@1");
    EXPECT_TRUE(stealth && stealth->available && stealth->phase.empty() && stealth->templateId == "stealth-demo@1");
    if (stealth) {
      EXPECT_TRUE(stealth->required == std::vector<std::string>({"scene", "input", "render-2d", "axono-view"}));
      EXPECT_TRUE(stealth->optional == std::vector<std::string>({"character-2d", "lan"}));
      EXPECT_TRUE(stealth->acceptanceTest.starts_with("tools.project_stealth_sample"));
    }
    // La muestra de sigilo tampoco trae contenido propio y se rellena sin dejar marcadores.
    {
      const Template stealthTemplate = LoadTemplate(catalog.root, "stealth-demo@1");
      EXPECT_TRUE(stealthTemplate.content.empty() && stealthTemplate.defaultControls.find("Obstacle") != std::string::npos);
      Descriptor sample;
      sample.id = "IslaSigilo";
      sample.profile = "tactical-stealth@1";
      const std::vector<PlannedFile> files = RenderProject(stealthTemplate, sample, "Archipielago");
      EXPECT_TRUE(files.size() == 6 && files.back().path == "Games/Source/IslaSigilo.cpp" && files.back().role == FileRole::Source);
      for (const PlannedFile &file : files) {
        EXPECT_TRUE(file.bytes.find("@ID@") == std::string::npos && file.bytes.find("@TEMPLATE@") == std::string::npos);
      }
      EXPECT_TRUE(files.size() == 6 && files.back().bytes.find("using namespace IslaSigilo;") != std::string::npos);
      EXPECT_TRUE(files.size() == 6 && files[4].bytes.find("la plantilla stealth-demo@1") != std::string::npos);
    }
    // La muestra hexagonal no trae contenido propio y se rellena sin dejar marcadores: sus cuatro fuentes llevan el ID del juego.
    {
      const Template hexTemplate = LoadTemplate(catalog.root, "hex-demo@1");
      EXPECT_TRUE(hexTemplate.content.empty() && hexTemplate.defaultControls.find("Zoom") != std::string::npos);
      Descriptor sample;
      sample.id = "IslaHex";
      sample.profile = "tactical-hex@1";
      const std::vector<PlannedFile> files = RenderProject(hexTemplate, sample, "Archipielago");
      EXPECT_TRUE(files.size() == 6 && files.back().path == "Games/Source/IslaHex.cpp" && files.back().role == FileRole::Source);
      for (const PlannedFile &file : files) {
        EXPECT_TRUE(file.bytes.find("@ID@") == std::string::npos && file.bytes.find("@TEMPLATE@") == std::string::npos);
      }
      EXPECT_TRUE(files.size() == 6 && files.back().bytes.find("using namespace IslaHex;") != std::string::npos);
      EXPECT_TRUE(files.size() == 6 && files[4].bytes.find("la plantilla hex-demo@1") != std::string::npos);
    }
    for (const char *key : {"tactical-hex@1", "tactical-stealth@1"}) {
      const Profile *tactical = catalog.FindProfile(key);
      EXPECT_TRUE(tactical && tactical->context == "tactical");
      if (tactical) {
        // character-2d sigue siendo opcional en los dos perfiles tácticos.
        EXPECT_TRUE(std::ranges::find(tactical->optional, "character-2d") != tactical->optional.end());
        EXPECT_TRUE(std::ranges::find(tactical->required, "character-2d") == tactical->required.end());
        EXPECT_TRUE(std::ranges::find(tactical->defaults, "character-2d") == tactical->defaults.end());
      }
    }
    // F5A publica character-2d: disponible, con la cabecera del compositor como integración y su prueba técnica.
    const Module *characters = catalog.FindModule("character-2d");
    EXPECT_TRUE(characters && characters->available && characters->phase.empty() && characters->binding == "Graphics/Characters");
    const Binding *binding = characters ? FindBinding(characters->binding) : nullptr;
    EXPECT_TRUE(binding && binding->available && binding->header == "Graphics/Characters/CharacterSprite2D.h");
    EXPECT_FALSE(catalog.ReservedReason("CharacterSprite2D").empty() || catalog.ReservedReason("Sha256").empty());
    // 4D.1: el documento de escena es un tipo global del motor; ningún proyecto puede llamarse así.
    EXPECT_FALSE(catalog.ReservedReason("SceneDocument").empty());
    // 4D.2: perfil level-2d@1 y módulo scene-doc, con la escena documental como integración y el nivel inicial en su plantilla.
    const Profile *level = catalog.FindProfile("level-2d@1");
    EXPECT_TRUE(level && level->available && level->templateId == "scene-doc@1" && level->context == "general");
    const Module *documents = catalog.FindModule("scene-doc");
    EXPECT_TRUE(documents && documents->available && documents->binding == "Scene/Document");
    const Binding *documentBinding = documents ? FindBinding(documents->binding) : nullptr;
    EXPECT_TRUE(documentBinding && documentBinding->available && documentBinding->header == "Scene/Document/DocumentScene.h");
    EXPECT_FALSE(catalog.ReservedReason("DocumentScene").empty() || catalog.ReservedReason("DocumentWorld").empty());
    const Template documentTemplate = LoadTemplate(catalog.root, "scene-doc@1");
    EXPECT_TRUE(documentTemplate.content.size() == 1 && documentTemplate.content[0].first == "Scenes/@ID@/Main.json");
    EXPECT_TRUE(LoadTemplate(catalog.root, "scene-basic@1").content.empty()); // las demás plantillas no cambian
    // 7B publica la LAN: disponible, con su cabecera como integración, la opción de build que exige y sus pruebas; ya no queda nada planificado.
    const Module *lan = catalog.FindModule("lan");
    EXPECT_TRUE(lan && lan->available && lan->phase.empty() && lan->buildOptions == std::vector<std::string>({"AE_ENABLE_LAN"}));
    const Binding *network = lan ? FindBinding(lan->binding) : nullptr;
    EXPECT_TRUE(network && network->available && network->header == "Network/LanTransport.h");
    EXPECT_TRUE(lan && lan->acceptanceTest.find("network.transport") != std::string::npos);
    EXPECT_TRUE(std::ranges::all_of(catalog.modules, [](const auto &entry) { return entry.second.available; }));
    // Sigilo con la LAN en enableWhen (como noTrace): entra con AE_ENABLE_LAN=ON, se omite sin error con OFF y, pedida sin condición, OFF la rechaza nombrando el flag.
    {
      Descriptor conditional;
      conditional.catalogVersion = catalog.catalogVersion;
      conditional.id = "IslaRed";
      conditional.profile = "tactical-stealth@1";
      conditional.menu = {true, "Isla en red", ""};
      conditional.file = DescriptorPath(conditional.id);
      conditional.enableWhen = {{"lan", "AE_ENABLE_LAN"}};
      std::vector<Problem> problems;
      const Options on = ParseOptions({"AE_ENABLE_LAN=ON"}, catalog, problems);
      const Options off = ParseOptions({"AE_ENABLE_LAN=OFF"}, catalog, problems);
      const Resolution withLan = Resolve(conditional, catalog, on, ResolveMode::Strict, problems);
      EXPECT_TRUE(problems.empty() && Find(withLan, "lan") && Find(withLan, "lan")->reason == Reason::Condition);
      EXPECT_TRUE(withLan.requiredOptions == std::vector<std::string>({"AE_ENABLE_LAN"}));
      const Resolution withoutLan = Resolve(conditional, catalog, off, ResolveMode::Strict, problems);
      EXPECT_TRUE(problems.empty() && !withoutLan.Contains("lan") && withoutLan.Contains("axono-view") && withoutLan.requiredOptions.empty());
      Descriptor always = conditional;
      always.enableWhen.clear();
      always.enable = {"lan"};
      Resolve(always, catalog, off, ResolveMode::Strict, problems);
      EXPECT_TRUE(HasProblem(problems, {"Games/Projects/IslaRed.json", "enable[0]", "requires AE_ENABLE_LAN=ON"}));
    }
    EXPECT_TRUE(catalog.fingerprint.size() == 64);
    EXPECT_TRUE(LoadCatalog(CATALOG).fingerprint == catalog.fingerprint); // misma fuente, misma huella
    // F4B: las demos viven en su propio proyecto; el motor ya no registra escenas heredadas que proteger.
    EXPECT_TRUE(catalog.legacyScenes.empty());
    EXPECT_TRUE(catalog.ReservedReason("Bounce").empty());
    EXPECT_FALSE(catalog.ReservedReason("Menu").empty());
    EXPECT_FALSE(catalog.ReservedReason("MENU").empty()); // en Windows sería el mismo archivo
    EXPECT_TRUE(catalog.ReservedReason("IslaDemo").empty());
  }

  // El catálogo se valida entero aunque ninguna escena use la ficha rota.
  void TestCatalogValidation() {
    TestSupport::TempWorkspace workspace("ae_generator_catalog");
    const auto problemsFor = [&](const std::string &name, const std::map<std::string, std::string> &modules,
                                 const std::map<std::string, std::string> &profiles) {
      const fs::path root = FixtureCatalog(workspace.Root() / name, modules, profiles);
      return ProblemsOf([&] { LoadCatalog(root); });
    };

    EXPECT_TRUE(HasProblem(problemsFor("cycle", {{"a", ModuleJson("a", "available", {"b"})}, {"b", ModuleJson("b", "available", {"a"})}}, {}),
                           {"Catalog/Modules/b.json", "requires", "dependency cycle: a -> b -> a"})); // la ficha que cierra el ciclo
    EXPECT_TRUE(HasProblem(problemsFor("missing", {{"x", ModuleJson("x", "available", {"zz"})}}, {}),
                           {"Catalog/Modules/x.json", "requires[0]", "unknown module 'zz'"}));
    EXPECT_TRUE(HasProblem(problemsFor("planned", {{"x", ModuleJson("x", "available", {"p"})}, {"p", ModuleJson("p", "planned")}}, {}),
                           {"Catalog/Modules/x.json", "requires", "planned", "x -> p"}));
    EXPECT_TRUE(HasProblem(problemsFor("binding", {{"x", ModuleJson("x", "available", {}, {}, {}, "ctx.teleport")}}, {}),
                           {"Catalog/Modules/x.json", "binding", "ctx.teleport"}));
    // 7B: la integración de red ya existe, así que una ficha disponible puede usarla (antes era el ejemplo de integración planificada).
    EXPECT_TRUE(problemsFor("network-binding", {{"x", ModuleJson("x", "available", {}, {}, {"AE_ENABLE_LAN"}, "Network/LanTransport")}}, {}).empty());
    EXPECT_TRUE(HasProblem(problemsFor("option", {{"x", ModuleJson("x", "available", {}, {}, {"AE_ENABLE_WARP"})}}, {}),
                           {"buildOptions[0]", "AE_ENABLE_WARP"}));
    EXPECT_TRUE(HasProblem(problemsFor("name", {{"x", ModuleJson("y")}}, {}), {"Catalog/Modules/x.json", "id", "'x.json'"}));
    EXPECT_TRUE(HasProblem(problemsFor("profile", {{"p", ModuleJson("p", "planned")}}, {{"fixture@1", ProfileJson("fixture", 1, {"p"})}}),
                           {"Catalog/Profiles/fixture@1.json", "required[0]", "planned"}));
    EXPECT_TRUE(HasProblem(problemsFor("template", {{"a", ModuleJson("a")}}, {{"fixture@1", ProfileJson("fixture", 1, {"a"}, {}, {}, "available", "nope@1")}}),
                           {"Catalog/Profiles/fixture@1.json", "template", "nope@1"}));
    EXPECT_TRUE(HasProblem(problemsFor("overlap", {{"a", ModuleJson("a")}}, {{"fixture@1", ProfileJson("fixture", 1, {"a"}, {"a"})}}),
                           {"defaults[0]", "already listed in 'required'"}));
    // 4D.2: el contenido de una plantilla vive en la carpeta del proyecto (<tipo>/@ID@/) y no puede salir de Content/.
    const auto contentProblems = [&](const std::string &name, const std::string &path) {
      const fs::path root = FixtureCatalog(workspace.Root() / name, {{"a", ModuleJson("a")}},
                                           {{"fixture@1", ProfileJson("fixture", 1, {"a"}, {}, {}, "available", "scene-doc@1")}});
      const fs::path manifest = root / "Templates" / "scene-doc@1" / "template.json";
      std::string text = ReadText(manifest);
      const std::string from = "\"Scenes/@ID@/Main.json\"";
      text.replace(text.find(from), from.size(), "\"" + path + "\"");
      WriteText(manifest, text);
      return ProblemsOf([&] { LoadCatalog(root); });
    };
    EXPECT_TRUE(HasProblem(contentProblems("content-shared", "Scenes/Main.json"), {"scene-doc@1", "content.Scenes/Main.json", "@ID@"}));
    EXPECT_TRUE(HasProblem(contentProblems("content-escape", "Scenes/@ID@/../../Save.json"), {"content.Scenes/@ID@/../../Save.json", "'..'"}));
    // El mecanismo de escenas heredadas sigue disponible para un catálogo que las declare.
    const Catalog legacy = LoadCatalog(FixtureCatalog(workspace.Root() / "legacy", {{"a", ModuleJson("a")}}, {}));
    EXPECT_TRUE(legacy.ReservedReason("BOUNCE").find("legacy scene 'Bounce'") != std::string::npos);
    // Un perfil planificado puede mencionar fichas planificadas.
    EXPECT_TRUE(problemsFor("planned-profile", {{"a", ModuleJson("a")}, {"p", ModuleJson("p", "planned")}},
                            {{"fixture@1", ProfileJson("fixture", 1, {"a"})}, {"future@1", ProfileJson("future", 1, {"p"}, {}, {}, "planned", "future@1")}})
                    .empty());
  }

  // Resolución: diamante, motivos, orden estable, conflictos, ausentes, planificados, desactivaciones y opciones.
  void TestResolution() {
    TestSupport::TempWorkspace workspace("ae_generator_resolution");
    const fs::path root = FixtureCatalog(
        workspace.Root() / "catalog",
        {{"base", ModuleJson("base")},
         {"left", ModuleJson("left", "available", {"base"})},
         {"right", ModuleJson("right", "available", {"base"})},
         {"top", ModuleJson("top", "available", {"left", "right"})},
         {"extra", ModuleJson("extra")},
         {"x", ModuleJson("x", "available", {}, {"y"})},
         {"y", ModuleJson("y")},
         {"lan", ModuleJson("lan", "available", {}, {}, {"AE_ENABLE_LAN"})},
         {"planned", ModuleJson("planned", "planned")},
         {"render-2d", ModuleJson("render-2d")},
         {"character-2d", ModuleJson("character-2d", "available", {"render-2d"})}},
        {{"fixture@1", ProfileJson("fixture", 1, {"top"}, {"render-2d"}, {"extra"})},
         {"later@1", ProfileJson("later", 1, {"planned"}, {}, {}, "planned", "later@1")}});
    const Catalog catalog = LoadCatalog(root);
    std::vector<Problem> ignored;
    const Options off = ParseOptions({}, catalog, ignored);
    const Options on = ParseOptions({"AE_ENABLE_LAN=ON"}, catalog, ignored);
    EXPECT_TRUE(ignored.empty() && !off.at("AE_ENABLE_LAN") && on.at("AE_ENABLE_LAN"));

    // Diamante: una sola instancia por capacidad y cada dependencia antes que quien la pide.
    std::vector<Problem> problems;
    const Resolution diamond = Resolve(Fixture(catalog), catalog, off, ResolveMode::Strict, problems);
    const std::vector<std::string> ids = Ids(diamond);
    EXPECT_TRUE(problems.empty());
    EXPECT_TRUE(ids == std::vector<std::string>({"base", "left", "render-2d", "right", "top"}));
    EXPECT_TRUE(IndexOf(ids, "base") < IndexOf(ids, "left") && IndexOf(ids, "base") < IndexOf(ids, "right"));
    EXPECT_TRUE(IndexOf(ids, "left") < IndexOf(ids, "top") && IndexOf(ids, "right") < IndexOf(ids, "top"));
    EXPECT_TRUE(Find(diamond, "top") && Find(diamond, "top")->reason == Reason::Profile);
    EXPECT_TRUE(Find(diamond, "render-2d") && Find(diamond, "render-2d")->reason == Reason::Default);
    EXPECT_TRUE(Find(diamond, "base") && Find(diamond, "base")->via == "left"); // el dependiente de menor ID
    EXPECT_TRUE(Find(diamond, "extra") == nullptr); // optional solo sugiere

    // El orden de enable no cambia la resolución.
    Descriptor forward = Fixture(catalog);
    forward.enable = {"extra", "y"};
    Descriptor backward = Fixture(catalog);
    backward.enable = {"y", "extra"};
    problems.clear();
    const Resolution first = Resolve(forward, catalog, off, ResolveMode::Strict, problems);
    const Resolution second = Resolve(backward, catalog, off, ResolveMode::Strict, problems);
    EXPECT_TRUE(problems.empty() && Describe(first) == Describe(second));
    EXPECT_TRUE(Find(first, "extra") && Find(first, "extra")->reason == Reason::Author);

    // Conflicto: el mismo par ordenado en ambos órdenes de solicitud.
    for (const auto &order : {std::vector<std::string>{"x", "y"}, std::vector<std::string>{"y", "x"}}) {
      Descriptor clash = Fixture(catalog);
      clash.enable = order;
      problems.clear();
      const Resolution result = Resolve(clash, catalog, off, ResolveMode::Strict, problems);
      EXPECT_TRUE(problems.size() == 1 && HasProblem(problems, {"Games/Projects/Fixture.json", "enable", "'x' conflicts with 'y'"}));
      EXPECT_TRUE(result.modules.empty()); // nada que escribir
    }

    // Módulo ausente o planificado, perfil planificado o versión desconocida.
    const auto resolveWith = [&](Descriptor descriptor, const Options &options, ResolveMode mode = ResolveMode::Strict) {
      std::vector<Problem> found;
      Resolve(descriptor, catalog, options, mode, found);
      return found;
    };
    Descriptor missing = Fixture(catalog);
    missing.enable = {"zz"};
    EXPECT_TRUE(HasProblem(resolveWith(missing, off), {"enable[0]", "unknown module 'zz'"}));
    Descriptor planned = Fixture(catalog);
    planned.enable = {"planned"};
    EXPECT_TRUE(HasProblem(resolveWith(planned, off), {"enable[0]", "planned for phase 9"}));
    EXPECT_TRUE(HasProblem(resolveWith(Fixture(catalog, "later@1"), off), {"profile", "planned for phase 9"}));
    EXPECT_TRUE(HasProblem(resolveWith(Fixture(catalog, "fixture@2"), off), {"profile", "unknown profile 'fixture@2'", "fixture@1"}));

    // Desactivar lo que la clausura exige muestra la cadena; un requisito del perfil no se puede apagar.
    Descriptor chain = Fixture(catalog);
    chain.enable = {"character-2d"};
    chain.disable = {"render-2d"};
    EXPECT_TRUE(HasProblem(resolveWith(chain, off), {"Games/Projects/Fixture.json", "disable[0]", "character-2d -> render-2d"}));
    Descriptor required = Fixture(catalog);
    required.disable = {"top"};
    EXPECT_TRUE(HasProblem(resolveWith(required, off), {"disable[0]", "required by profile fixture@1"}));
    Descriptor quiet = Fixture(catalog);
    quiet.disable = {"render-2d"};
    problems.clear();
    EXPECT_TRUE(Find(Resolve(quiet, catalog, off, ResolveMode::Strict, problems), "render-2d") == nullptr && problems.empty());

    // Opciones de build: plan admite la pendiente, create y registry la exigen; enableWhen en OFF omite el módulo.
    Descriptor network = Fixture(catalog);
    network.enable = {"lan"};
    EXPECT_TRUE(HasProblem(resolveWith(network, off), {"enable[0]", "AE_ENABLE_LAN=ON"}));
    problems.clear();
    const Resolution pending = Resolve(network, catalog, off, ResolveMode::Plan, problems);
    EXPECT_TRUE(problems.empty() && pending.pendingOptions == std::vector<std::string>({"AE_ENABLE_LAN"}));
    problems.clear();
    const Resolution enabled = Resolve(network, catalog, on, ResolveMode::Strict, problems);
    EXPECT_TRUE(problems.empty() && enabled.requiredOptions == std::vector<std::string>({"AE_ENABLE_LAN"}));

    Descriptor conditional = Fixture(catalog);
    conditional.enableWhen = {{"lan", "AE_ENABLE_LAN"}};
    problems.clear();
    EXPECT_TRUE(Find(Resolve(conditional, catalog, off, ResolveMode::Strict, problems), "lan") == nullptr && problems.empty());
    const Resolution conditionalOn = Resolve(conditional, catalog, on, ResolveMode::Strict, problems);
    EXPECT_TRUE(problems.empty() && Find(conditionalOn, "lan") && Find(conditionalOn, "lan")->reason == Reason::Condition);
    conditional.enable = {"lan"};
    EXPECT_TRUE(HasProblem(resolveWith(conditional, on), {"enableWhen.lan", "cannot be conditional"}));

    EXPECT_TRUE(HasProblem([&] {
      std::vector<Problem> found;
      ParseOptions({"AE_ENABLE_WARP=ON", "AE_ENABLE_LAN=maybe"}, catalog, found);
      return found;
    }(), {"--option", "unknown build option 'AE_ENABLE_WARP'"}));
  }

  // Descriptor v1: forma, reglas del ID, textos UTF-8, pares, rutas y catálogo de personajes.
  void TestDescriptor() {
    const Catalog catalog = LoadCatalog(CATALOG);
    const auto validate = [&](const std::string &bytes, const std::string &file = "Games/Projects/IslaDemo.json") {
      std::vector<Problem> problems;
      if (const auto descriptor = ParseDescriptor(bytes, file, problems)) {
        ValidateDescriptor(*descriptor, catalog, problems);
      }
      return problems;
    };
    const auto withField = [&](const std::string &field, const nlohmann::json &value) {
      nlohmann::ordered_json json = nlohmann::ordered_json::parse(ISLA_DESCRIPTOR);
      json[field] = value;
      return json.dump(2);
    };

    // El ejemplo de 05 §4 es válido y se vuelve a escribir con los mismos bytes.
    std::vector<Problem> problems;
    const auto example = ParseDescriptor(ISLA_DESCRIPTOR, "Games/Projects/IslaDemo.json", problems);
    EXPECT_TRUE(example.has_value() && problems.empty());
    if (example) {
      ValidateDescriptor(*example, catalog, problems);
      EXPECT_TRUE(problems.empty());
      EXPECT_TRUE(SerializeDescriptor(*example) == ISLA_DESCRIPTOR);
    }

    EXPECT_TRUE(HasProblem(validate(withField("enabel", nlohmann::json::array())), {"enabel", "unknown field"}));
    EXPECT_TRUE(HasProblem(validate(withField("schemaVersion", 2)), {"schemaVersion", "migrate"}));
    EXPECT_TRUE(HasProblem(validate(withField("catalogVersion", 2)), {"catalogVersion", "catalog version 2"}));
    EXPECT_TRUE(HasProblem(validate(withField("enable", "save-json")), {"enable", "list of strings"}));
    EXPECT_TRUE(HasProblem(validate(ISLA_DESCRIPTOR.substr(0, 40)), {"Games/Projects/IslaDemo.json", "invalid JSON"}));

    // ID reservado, de dispositivo, con otra capitalización o que no coincide con su archivo.
    for (const char *id : {"Menu", "MENU", "Scene", "Con", "Com1", "IslaCapabilities"}) {
      const std::string file = std::string("Games/Projects/") + id + ".json";
      EXPECT_TRUE(HasProblem(validate(withField("id", id), file), {file, "field 'id'"}));
    }
    EXPECT_TRUE(HasProblem(validate(withField("id", "islademo"), "Games/Projects/islademo.json"), {"'islademo' must start with an uppercase"}));
    EXPECT_TRUE(HasProblem(validate(ISLA_DESCRIPTOR, "Games/Projects/Otra.json"), {"Games/Projects/Otra.json", "id", "Games/Projects/IslaDemo.json"}));

    // Textos: Unicode válido, vacío, demasiado largo, solo espacios o con NUL.
    const auto menu = [&](const std::string &title, const std::string &controls) {
      return withField("menu", {{"visible", true}, {"title", title}, {"controls", controls}});
    };
    EXPECT_TRUE(validate(menu("\xC3\x81rbol \"\xC3\xB1" "and\xC3\xBA\" \xF0\x9F\x8C\xB4", "L\xC3\xADnea 1\nL\xC3\xADnea 2 \\ fin")).empty());
    EXPECT_TRUE(HasProblem(validate(menu("", "")), {"menu.title", "between 1 and 64"}));
    EXPECT_TRUE(HasProblem(validate(menu(std::string(65, 'a'), "")), {"menu.title", "found 65"}));
    EXPECT_TRUE(HasProblem(validate(menu("   ", "")), {"menu.title", "visible text"}));
    EXPECT_TRUE(HasProblem(validate(menu(std::string("a\0b", 3), "")), {"menu.title", "NUL"}));

    // menu.order: posición opcional entre 1 y 999, escrita entre visible y title.
    EXPECT_TRUE(validate(withField("menu", {{"visible", true}, {"order", 3}, {"title", "Isla"}, {"controls", ""}})).empty());
    for (const nlohmann::json &bad : {nlohmann::json(0), nlohmann::json(1000), nlohmann::json(2.5), nlohmann::json("1")}) {
      EXPECT_TRUE(HasProblem(validate(withField("menu", {{"visible", true}, {"order", bad}, {"title", "Isla"}, {"controls", ""}})),
                             {"menu.order", "between 1 and 999"}));
    }
    if (example) {
      Descriptor positioned = *example;
      positioned.menu.order = 4;
      const std::string bytes = SerializeDescriptor(positioned);
      EXPECT_TRUE(bytes.find("\"visible\": true,\n    \"order\": 4,\n    \"title\"") != std::string::npos);
      problems.clear();
      const auto reread = ParseDescriptor(bytes, "Games/Projects/IslaDemo.json", problems);
      EXPECT_TRUE(problems.empty() && reread && reread->menu.order == 4);
    }

    // Pares auxiliares y rutas de assets.
    EXPECT_TRUE(HasProblem(validate(withField("parts", {"Rules", "RULES"})), {"parts[1]", "same file on Windows"}));
    EXPECT_TRUE(HasProblem(validate(withField("parts", {"Rules", "Rules"})), {"parts[1]", "repeats 'Rules'"}));
    EXPECT_TRUE(HasProblem(validate(withField("parts", {"Game"})), {"parts[0]", "project namespace"}));
    EXPECT_TRUE(HasProblem(validate(withField("parts", {"Nul"})), {"parts[0]", "device name"}));
    EXPECT_TRUE(HasProblem(validate(withField("assets", {"../fuera.png"})), {"assets[0]", "'..'"}));
    EXPECT_TRUE(HasProblem(validate(withField("assets", {"C:/unidad.png"})), {"assets[0]", "absolute"}));

    // characterCatalog: forma de la referencia (la regla de capacidades se prueba con archivos reales).
    EXPECT_TRUE(HasProblem(validate(withField("characterCatalog", {{"catalogId", "Plague Front"}, {"catalogVersion", "1.0"}, {"manifest", "../x.json"}})),
                           {"characterCatalog.catalogId"}));
    EXPECT_TRUE(HasProblem(validate(withField("characterCatalog", {{"catalogId", "plaguefront"}, {"catalogVersion", "1.0"}, {"manifest", "a.json"}})),
                           {"characterCatalog.catalogVersion", "1.0.0"}));
    EXPECT_TRUE(HasProblem(validate(withField("characterCatalog", {{"catalogId", "plaguefront"}, {"catalogVersion", "1.0.0"}, {"manifest", "../x.json"}})),
                           {"characterCatalog.manifest"}));

    // add-part solo toca "parts": conserva el resto de campos y su orden.
    const std::string added = AddPartToDescriptor(ISLA_DESCRIPTOR, "Extra");
    nlohmann::ordered_json before = nlohmann::ordered_json::parse(ISLA_DESCRIPTOR);
    nlohmann::ordered_json after = nlohmann::ordered_json::parse(added);
    EXPECT_TRUE(after["parts"] == nlohmann::ordered_json({"Rules", "Extra"}));
    after.erase("parts");
    before.erase("parts");
    EXPECT_TRUE(after == before && after.dump() == before.dump()); // mismos campos y mismo orden
    nlohmann::ordered_json bare = nlohmann::ordered_json::parse(ISLA_DESCRIPTOR);
    bare.erase("parts");
    const std::string inserted = AddPartToDescriptor(bare.dump(4), "Rules");
    EXPECT_TRUE(inserted == ISLA_DESCRIPTOR); // sin "parts", se inserta antes de "menu"
  }

  // Registro: catálogo vacío válido, escena pública y oculta, literales escapados y bytes estables.
  void TestRegistryRendering() {
    const Catalog catalog = LoadCatalog(CATALOG);
    const std::vector<RegistryFile> empty = RenderRegistry(catalog, {});
    EXPECT_TRUE(empty.size() == 2 && empty[0].name == "ProjectRegistry.cpp" && empty[1].name == "ProjectRegistry.h");
    if (empty.size() == 2) {
      EXPECT_TRUE(empty[0].bytes.find("void RegisterScenes(SceneFactory::Scenes &, EngineContext &) {}") != std::string::npos);
      EXPECT_TRUE(empty[0].bytes.find("void AppendMenuEntries(std::vector<GameEntry> &) {}") != std::string::npos);
      EXPECT_TRUE(empty[0].bytes.find("std::array<CatalogReference, 0> CATALOG_REFERENCES = {};") != std::string::npos);
      EXPECT_TRUE(empty[1].bytes.find("std::array<std::string_view, 0> PROJECT_IDS = {};") != std::string::npos);
    }

    const auto load = [&](Descriptor descriptor) {
      std::vector<Problem> problems;
      LoadedProject project{descriptor, Resolve(descriptor, catalog, {{"AE_ENABLE_LAN", false}}, ResolveMode::Strict, problems), ""};
      EXPECT_TRUE(problems.empty());
      return project;
    };
    Descriptor hidden = IslaDescriptor(catalog);
    hidden.id = "IslaOculta";
    hidden.file = DescriptorPath(hidden.id);
    hidden.enable.clear();
    hidden.parts.clear();
    hidden.menu = {false, "Isla oculta", "Solo por nombre"};
    const std::vector<LoadedProject> projects = {load(IslaDescriptor(catalog)), load(hidden)};
    const std::vector<RegistryFile> files = RenderRegistry(catalog, projects);
    EXPECT_TRUE(files.size() == 4);
    if (files.size() == 4) {
      EXPECT_TRUE(files[0].name == "IslaDemoCapabilities.h" && files[1].name == "IslaOcultaCapabilities.h");
      const std::string &source = files[2].bytes;
      const std::size_t demo = source.find("AddScene(scenes, \"IslaDemo\", std::make_unique<IslaDemo::Game>(context));");
      const std::size_t secret = source.find("AddScene(scenes, \"IslaOculta\", std::make_unique<IslaOculta::Game>(context));");
      EXPECT_TRUE(demo != std::string::npos && secret != std::string::npos && demo < secret); // orden ordinal
      EXPECT_TRUE(source.find("games.push_back({\"IslaDemo\", \"Isla de prueba\", \"Abre la pausa para volver al men\\303\\272\"});") != std::string::npos);
      EXPECT_TRUE(source.find("Isla oculta") == std::string::npos); // la oculta no tiene botón
      EXPECT_TRUE(std::ranges::all_of(source, [](char c) { return static_cast<unsigned char>(c) < 0x80; })); // solo ASCII
      EXPECT_TRUE(files[3].bytes.find("PROJECT_IDS = {\"IslaDemo\", \"IslaOculta\"};") != std::string::npos);
      const std::string &capabilities = files[0].bytes;
      EXPECT_TRUE(capabilities.find("namespace IslaDemo::Capabilities {") != std::string::npos);
      EXPECT_TRUE(capabilities.find("#include \"Managers/SaveManager.h\"") != std::string::npos);
      EXPECT_TRUE(capabilities.find("inline constexpr bool HAS_SAVE_JSON = true;") != std::string::npos);
      EXPECT_TRUE(capabilities.find("inline constexpr bool HAS_HEX_GRID = false;") != std::string::npos);
      EXPECT_TRUE(capabilities.find("inline constexpr bool HAS_CHARACTER_2D = false;") != std::string::npos);
      EXPECT_TRUE(files[1].bytes.find("inline constexpr bool HAS_SAVE_JSON = false;") != std::string::npos);
    }
    const std::vector<RegistryFile> again = RenderRegistry(catalog, projects);
    EXPECT_TRUE(again.size() == files.size() && std::ranges::equal(again, files, {}, &RegistryFile::bytes, &RegistryFile::bytes));

    // menu.order manda sobre el ID: primero los ordenados, después el resto por ID; un oculto no ocupa posición.
    const auto named = [&](const std::string &id, bool visible, std::optional<int> order) {
      Descriptor descriptor = IslaDescriptor(catalog);
      descriptor.id = id;
      descriptor.file = DescriptorPath(id);
      descriptor.parts.clear();
      descriptor.menu = {visible, id, "", order};
      return load(descriptor);
    };
    const std::string menu = RenderRegistry(catalog, {named("Alfa", true, 2), named("Beta", true, std::nullopt),
                                                      named("Delta", false, 1), named("Gamma", true, 1)})[4]
                                 .bytes;
    const std::size_t gamma = menu.find("games.push_back({\"Gamma\"");
    const std::size_t alfa = menu.find("games.push_back({\"Alfa\"");
    const std::size_t beta = menu.find("games.push_back({\"Beta\"");
    EXPECT_TRUE(gamma != std::string::npos && alfa != std::string::npos && beta != std::string::npos);
    EXPECT_TRUE(gamma < alfa && alfa < beta && menu.find("games.push_back({\"Delta\"") == std::string::npos);
  }
} // namespace

int main() {
  TestSha256();
  TestText();
  TestPublishedCatalog();
  TestCatalogValidation();
  TestResolution();
  TestDescriptor();
  TestRegistryRendering();
  return TestSupport::Result();
}
