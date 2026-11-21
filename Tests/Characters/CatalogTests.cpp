#include "Graphics/Characters/CharacterCatalog2D.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <string>
#include <vector>

// Catálogo 2D del Character System (5A.2): dos juegos con los mismos IDs locales y un paquete compartido, sin ventana.
namespace {
  namespace fs = std::filesystem;
  using Json = nlohmann::json;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // Tests/Fixtures/Characters: A, B y Common, cada uno con la forma de Content/
  const CharacterCatalogReference A{"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"};
  const CharacterCatalogReference A101{"fixture-a", "1.0.1", "Characters/FixtureA/1.0.1/catalog.json"};
  const CharacterCatalogReference B{"fixture-b", "1.0.0", "Characters/FixtureB/1.0.0/catalog.json"};

  // Monta una carpeta Content con los proyectos pedidos: un juego nunca ve los archivos del otro si no se le dan.
  fs::path Mount(const TestSupport::TempWorkspace &workspace, std::initializer_list<const char *> roots, const std::string &name = "Content") {
    const fs::path content = workspace.Root() / name;
    for (const char *root : roots) {
      fs::copy(FIXTURES / root, content, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    }
    return content;
  }

  // Cambia un JSON del montaje como lo haría un autor a mano.
  void Edit(const fs::path &file, const std::function<void(Json &)> &change) {
    Json json;
    {
      std::ifstream in(file);
      json = Json::parse(in);
    }
    change(json);
    std::ofstream(file, std::ios::binary | std::ios::trunc) << json.dump(2) << "\n";
  }

  bool HasProblem(const CharacterProblems &problems, const std::string &code, const std::string &field = "", const std::string &id = "") {
    for (const CharacterProblem &problem : problems) {
      if (problem.code == code && problem.field.find(field) != std::string::npos && (id.empty() || problem.id == id)) {
        return true;
      }
    }
    return false;
  }

  void Print(const CharacterProblems &problems) {
    for (const CharacterProblem &problem : problems) {
      std::fprintf(stderr, "  %s\n", DescribeCharacterProblem(problem).c_str());
    }
  }

  std::shared_ptr<const CharacterCatalog2D> Load(const fs::path &content, const CharacterCatalogReference &reference, CharacterProblems &problems) {
    return CharacterCatalog2D::Load(content, reference, problems);
  }

  // Carga que debe fallar con un código concreto; si no, imprime lo que salió.
  bool Rejects(const fs::path &content, const CharacterCatalogReference &reference, const std::string &code, const std::string &field = "",
               const std::string &id = "") {
    CharacterProblems problems;
    const bool rejected = !Load(content, reference, problems);
    if (!rejected || !HasProblem(problems, code, field, id)) {
      std::fprintf(stderr, "  se esperaba %s en %s:\n", code.c_str(), field.c_str());
      Print(problems);
      return false;
    }
    return true;
  }

  void TestViews() {
    EXPECT_TRUE(CharacterViewName(CharacterView::NE) == "NE" && ParseCharacterView("SW") == CharacterView::SW && !ParseCharacterView("ne"));
    EXPECT_TRUE(MirrorCharacterView(CharacterView::E) == CharacterView::W && MirrorCharacterView(CharacterView::NW) == CharacterView::NE);
    EXPECT_TRUE(MirrorCharacterView(CharacterView::SE) == CharacterView::SW && MirrorCharacterView(CharacterView::N) == CharacterView::N);
    EXPECT_TRUE(MirrorCharacterView(CharacterView::S) == CharacterView::S);
  }

  void TestLoadGames() {
    TestSupport::TempWorkspace workspace("ae_characters_catalog");
    const fs::path contentA = Mount(workspace, {"A", "Common"}, "ContentA");
    const fs::path contentB = Mount(workspace, {"B", "Common"}, "ContentB");
    CharacterProblems problems;
    // A -> B -> A en el mismo proceso: cada juego con su Content, sin los archivos del otro (CH-02).
    const auto a = Load(contentA, A, problems);
    const auto b = Load(contentB, B, problems);
    const auto again = Load(contentA, A, problems);
    Print(problems);
    EXPECT_TRUE(a && b && again && problems.empty());
    if (!a || !b || !again) {
      return;
    }
    EXPECT_TRUE(a->Identity() == "fixture-a@1.0.0" && b->Identity() == "fixture-b@1.0.0" && !a->Shared());
    EXPECT_TRUE(a->Model().Definitions().size() == 2 && a->Model().FindDefinition("settler") && a->Model().FindDefinition("scout"));
    EXPECT_TRUE(a->Model().Parts().size() == 5 && a->Model().FindPart("common:hat01") && !a->Model().FindPart("hat01"));
    EXPECT_TRUE(a->Pages().size() == 3 && a->Rigs().size() == 2 && a->Clips().size() == 4 && a->Migrations().empty());
    // El mismo ID local en los dos juegos resuelve su propia pieza: páginas distintas y píxeles distintos.
    const CharacterPart2D *linenA = a->FindArt("linen01");
    const CharacterPart2D *linenB = b->FindArt("linen01");
    EXPECT_TRUE(linenA && linenB && linenA != linenB);
    if (linenA && linenB) {
      const CharacterPage2D &pageA = a->Pages()[linenA->regions.front().page];
      const CharacterPage2D &pageB = b->Pages()[linenB->regions.front().page];
      EXPECT_TRUE(pageA.texture == "FixtureA/1.0.0/body.png" && pageB.texture == "FixtureB/1.0.0/body.png");
      EXPECT_TRUE(pageA.catalog == "fixture-a@1.0.0" && pageB.catalog == "fixture-b@1.0.0" && pageA.sha256 != pageB.sha256);
    }
    // El paquete común importado expresamente por los dos resuelve la misma pieza con sus propias páginas.
    const CharacterPart2D *hatA = a->FindArt("common:hat01");
    const CharacterPart2D *hatB = b->FindArt("common:hat01");
    EXPECT_TRUE(hatA && hatB && a->Pages()[hatA->regions.front().page].texture == "Common/1.0.0/hats.png");
    EXPECT_TRUE(hatB && b->Pages()[hatB->regions.front().page].catalog == "fixture-common@1.0.0");
    // Rig, clip y la geometría del ejemplo de 04 §4: walk, cuadro 2, vista E, la mano derecha en (31,37).
    const CharacterRig2D *rig = a->RigOf("settler");
    EXPECT_TRUE(rig && rig->id == "small.v1" && rig->canvas == (CharacterPoint{48, 64}) && rig->root == (CharacterPoint{24, 58}));
    const CharacterClip2D *walk = rig ? a->ClipOf(*rig, "walk") : nullptr;
    EXPECT_TRUE(walk && walk->frames == 8 && walk->fps == 8 && walk->loop && walk->marks.size() == 2 && walk->marks[0].frame == 2 && walk->marks[1].frame == 6);
    const CharacterClip2D *attack = rig ? a->ClipOf(*rig, "attack") : nullptr;
    EXPECT_TRUE(attack && !attack->loop && attack->entryMarks == std::vector<std::string>{"swing"});
    if (rig) {
      const CharacterPoseFrames2D *pose = rig->Pose("walk", CharacterView::E);
      const std::optional<std::size_t> hand = rig->SocketIndex("hand.right");
      EXPECT_TRUE(pose && hand && pose->size() == 8 && (*pose)[2][*hand] == (CharacterPoint{31, 37}));
      EXPECT_TRUE(!rig->Pose("walk", CharacterView::W) && rig->Outputs().size() == 4);
      // La linterna del ejemplo: página props, región (64,32,12,16), pivote (3,2).
      const CharacterPart2D *lantern = a->FindArt("lantern01");
      const std::vector<std::size_t> *frames = lantern ? lantern->fragments.front().Frames("walk", CharacterView::E) : nullptr;
      EXPECT_TRUE(frames && lantern->regions[(*frames)[2]].rect == (CharacterRect{64, 32, 12, 16}) && lantern->regions[(*frames)[2]].pivot == (CharacterPoint{3, 2}));
      EXPECT_TRUE(lantern && a->Pages()[lantern->regions.front().page].texture == "FixtureA/1.0.0/props.png");
    }
    // El de ocho direcciones: cinco vistas autoradas y tres por espejo.
    const CharacterRig2D *eight = a->RigOf("scout");
    EXPECT_TRUE(eight && eight->directions == 8 && eight->Outputs().size() == 8 && eight->fallbacks.size() == 3);
  }

  void TestResolveView() {
    TestSupport::TempWorkspace workspace("ae_characters_views");
    CharacterProblems problems;
    const auto a = Load(Mount(workspace, {"A", "Common"}), A, problems);
    Print(problems);
    const CharacterRig2D *rig = a ? a->RigOf("settler") : nullptr;
    if (!a || !rig) {
      EXPECT_TRUE(false);
      return;
    }
    const CharacterEquipped2D linen{a->FindArt("linen01"), "standard"};
    const CharacterEquipped2D lantern{a->FindArt("lantern01"), "standard"};
    const CharacterEquipped2D hat{a->FindArt("common:hat01"), "standard"};
    // E está autorada; W sale de reflejar E para todo el conjunto, también con la linterna, que aporta su propio dibujo de W.
    const auto east = a->ResolveView(*rig, "walk", CharacterView::E, std::vector{linen, lantern, hat});
    EXPECT_TRUE(east && east->Authored() && east->from == CharacterView::E);
    const auto west = a->ResolveView(*rig, "walk", CharacterView::W, std::vector{linen, lantern, hat});
    EXPECT_TRUE(west && west->mirror && west->from == CharacterView::E && west->requested == CharacterView::W && !west->Authored());
    EXPECT_TRUE(CharacterCatalog2D::Covers(*rig, *a->ClipOf(*rig, "walk"), lantern, "walk", CharacterView::W, CharacterView::E, true));
    // Una pieza sin arte para nada no se puede resolver; una acción que el rig no tiene, tampoco.
    const CharacterEquipped2D empty{nullptr, "standard"};
    EXPECT_FALSE(a->ResolveView(*rig, "walk", CharacterView::W, std::vector{linen, empty}));
    EXPECT_FALSE(a->ResolveView(*rig, "fly", CharacterView::S, std::vector{linen}));
    // El rostro no tiene arte de N: la vista de espalda no dibuja su capa, así que N se resuelve igual.
    const CharacterEquipped2D face{a->FindArt("face01"), "standard"};
    EXPECT_TRUE(a->ResolveView(*rig, "idle", CharacterView::N, std::vector{linen, face}).has_value());
  }

  void TestCrossReferences() {
    TestSupport::TempWorkspace workspace("ae_characters_cross");
    const fs::path content = Mount(workspace, {"A", "B", "Common"});
    const fs::path manifestA = content / A.manifest;
    const fs::path settler = content / "Characters/FixtureA/1.0.0/definitions/settler.json";
    // Una pieza de un alias que no se importa, o que la importación no permite, no existe para este catálogo.
    Edit(settler, [](Json &json) { json["slots"][3]["accepts"] = {"other:hat01"}; });
    EXPECT_TRUE(Rejects(content, A, "unknown-part", "slots.head.accepts", "other:hat01"));
    Edit(settler, [](Json &json) { json["slots"][3]["accepts"] = {"common:wig01"}; });
    EXPECT_TRUE(Rejects(content, A, "unknown-part", "slots.head.accepts", "common:wig01"));
    Edit(settler, [](Json &json) { json["slots"][3]["accepts"] = {"common:hat01"}; });
    // Exportar algo que el paquete no tiene; importar una versión que no es la de su carpeta.
    Edit(manifestA, [](Json &json) { json["imports"][0]["exports"] = {"hat01", "wig01"}; });
    EXPECT_TRUE(Rejects(content, A, "unknown-export", "imports[0].exports", "wig01"));
    Edit(manifestA, [](Json &json) {
      json["imports"][0]["exports"] = {"hat01"};
      json["imports"][0]["catalogVersion"] = "1.1.0";
    });
    EXPECT_TRUE(Rejects(content, A, "invalid-path", "manifest"));
    EXPECT_TRUE(Rejects(content, A, "invalid-import", "imports[0]", "fixture-common@1.1.0"));
    // Importar el catálogo de otro juego está prohibido aunque exista: solo se comparten paquetes.
    Edit(manifestA, [](Json &json) {
      json["imports"][0] = {{"alias", "b"}, {"catalogId", "fixture-b"}, {"catalogVersion", "1.0.0"}, {"manifest", "Characters/FixtureB/1.0.0/catalog.json"},
                            {"exports", {"linen01"}}};
    });
    EXPECT_TRUE(Rejects(content, A, "import-not-shared", "imports[0]", "fixture-b@1.0.0"));
    // Una página de A que apunta a las texturas de B: referencia a recursos de otro juego.
    Edit(manifestA, [](Json &json) {
      json["imports"][0] = {{"alias", "common"}, {"catalogId", "fixture-common"}, {"catalogVersion", "1.0.0"},
                            {"manifest", "Characters/Common/1.0.0/catalog.json"}, {"exports", {"hat01"}}};
      json["pages"][0]["texture"] = "FixtureB/1.0.0/body.png";
    });
    EXPECT_TRUE(Rejects(content, A, "foreign-texture", "pages[0].texture", "FixtureB/1.0.0/body.png"));
    // Un paquete que se importa a sí mismo: ciclo de importaciones, con su cadena.
    const fs::path common = content / "Characters/Common/1.0.0/catalog.json";
    Edit(common, [](Json &json) {
      json["imports"] = Json::array({{{"alias", "self"}, {"catalogId", "fixture-common"}, {"catalogVersion", "1.0.0"},
                                      {"manifest", "Characters/Common/1.0.0/catalog.json"}, {"exports", {"hat01"}}}});
    });
    EXPECT_TRUE(Rejects(content, B, "import-cycle", "imports", "fixture-common@1.0.0"));
    // Una referencia cuya versión no es la carpeta del manifiesto, y una cuyo manifiesto es de otro catálogo.
    Mount(workspace, {"Common"});
    EXPECT_TRUE(Rejects(content, {"fixture-b", "2.0.0", "Characters/FixtureB/1.0.0/catalog.json"}, "invalid-path", "manifest"));
    EXPECT_TRUE(Rejects(content, {"fixture-zz", "1.0.0", "Characters/FixtureB/1.0.0/catalog.json"}, "wrong-catalog", "catalogId", "fixture-b@1.0.0"));
  }

  void TestPages() {
    TestSupport::TempWorkspace workspace("ae_characters_pages");
    const fs::path content = Mount(workspace, {"A", "Common"});
    const fs::path props = content / "Textures/FixtureA/1.0.0/props.png";
    const fs::path saved = workspace.Root() / "props.png";
    CharacterProblems problems;
    const auto active = Load(content, A, problems);
    EXPECT_TRUE(active && problems.empty());
    // Sin la página, el catálogo no carga; al devolverla, el mismo proceso lo vuelve a cargar (04 §7).
    fs::rename(props, saved);
    EXPECT_TRUE(Rejects(content, A, "missing-page", "pages[1].texture", "FixtureA/1.0.0/props.png"));
    fs::rename(saved, props);
    EXPECT_TRUE(Load(content, A, problems) != nullptr);
    // El catálogo activo sigue intacto durante los intentos fallidos: es inmutable.
    EXPECT_TRUE(active && active->Pages().size() == 3 && active->FindArt("lantern01"));
    // Un byte de más cambia la huella; un tamaño declarado distinto; un archivo que no es PNG.
    fs::copy_file(props, saved, fs::copy_options::overwrite_existing);
    std::ofstream(props, std::ios::binary | std::ios::app) << '\0';
    EXPECT_TRUE(Rejects(content, A, "page-hash-mismatch", "pages[1].sha256", "props"));
    fs::copy_file(saved, props, fs::copy_options::overwrite_existing);
    const fs::path manifest = content / A.manifest;
    Edit(manifest, [](Json &json) { json["pages"][1]["width"] = 64; });
    EXPECT_TRUE(Rejects(content, A, "page-size-mismatch", "pages[1]", "props"));
    Edit(manifest, [](Json &json) { json["pages"][1]["width"] = 128; });
    std::ofstream(props, std::ios::binary | std::ios::trunc) << "not a png";
    EXPECT_TRUE(Rejects(content, A, "invalid-page", "pages[1].texture"));
    fs::copy_file(saved, props, fs::copy_options::overwrite_existing);
    EXPECT_TRUE(Load(content, A, problems) != nullptr);
    Print(problems);
  }

  void TestValidation() {
    TestSupport::TempWorkspace workspace("ae_characters_validation");
    const fs::path pristine = Mount(workspace, {"A", "Common"}, "Pristine");
    int round = 0;
    // Cada caso parte de una copia limpia de A, rompe una regla y comprueba su diagnóstico.
    const auto rejects = [&](const std::string &relative, const std::function<void(Json &)> &change, const std::string &code, const std::string &field,
                             const std::string &id = "") {
      const fs::path content = workspace.Root() / ("Case" + std::to_string(++round));
      fs::copy(pristine, content, fs::copy_options::recursive);
      Edit(content / "Characters/FixtureA/1.0.0" / relative, change);
      return Rejects(content, A, code, field, id);
    };
    // Sockets en ciclo; una pieza que se une a un socket que el rig no tiene; una pose a la que le falta un socket.
    EXPECT_TRUE(rejects("rigs/small.v1.json", [](Json &json) { json["sockets"][0]["parent"] = "hand.right"; }, "socket-cycle", "sockets"));
    EXPECT_TRUE(rejects("parts/lantern01.json", [](Json &json) { json["representations"]["2d"]["fragments"][0]["socket"] = "tail"; }, "incompatible-rig",
                        "fragments.lantern.socket", "tail"));
    EXPECT_TRUE(rejects("rigs/small.v1.json", [](Json &json) { json["poses"]["walk"]["E"][3].erase("hand.left"); }, "missing-socket", "poses.walk.E[3]",
                        "hand.left"));
    // Una vista sin pose propia ni alternativa, y una alternativa que parte de una vista derivada.
    EXPECT_TRUE(rejects("rigs/small.v1.json", [](Json &json) { json["poses"]["walk"].erase("E"); }, "missing-view", "definitions.settler"));
    EXPECT_TRUE(rejects("rigs/small.v1.json", [](Json &json) { json["poses"]["walk"].erase("E"); }, "derived-fallback", "rigs.small.v1.fallbacks"));
    // Un recorte fuera de la página y un número de cuadros que no es el del clip.
    EXPECT_TRUE(rejects("parts/lantern01.json", [](Json &json) { json["representations"]["2d"]["regions"]["lantern.e"]["rect"] = {120, 32, 12, 16}; },
                        "region-outside-page", "regions.lantern.e.rect", "lantern.e"));
    EXPECT_TRUE(rejects("parts/linen01.json", [](Json &json) { json["representations"]["2d"]["fragments"][0]["poses"]["walk"]["E"].erase(0); },
                        "frame-count-mismatch", "poses.walk.E", "walk"));
    // Espejo de un equipo unilateral: sin su dibujo de W, la linterna no se puede reflejar y el perfil de cuatro no se cubre.
    EXPECT_TRUE(rejects("parts/lantern01.json", [](Json &json) {
      for (auto &[action, views] : json["representations"]["2d"]["fragments"][0]["poses"].items()) {
        views.erase("W");
      }
    }, "missing-coverage", "definitions.settler"));
    // Dos piezas que se pueden llevar juntas y se tapan la una a la otra: cuál se ve queda sin definir.
    {
      const fs::path content = workspace.Root() / "Occlusion";
      fs::copy(pristine, content, fs::copy_options::recursive);
      Edit(content / "Characters/FixtureA/1.0.0/parts/lantern01.json", [](Json &json) { json["representations"]["2d"]["hides"] = {"hair"}; });
      Edit(content / "Characters/FixtureA/1.0.0/parts/short02.json", [](Json &json) { json["representations"]["2d"]["hides"] = {"tool.right"}; });
      EXPECT_TRUE(Rejects(content, A, "ambiguous-occlusion", "definitions.settler"));
    }
    // Un espejo entre vistas que no son simétricas y una histéresis de medio paso.
    EXPECT_TRUE(rejects("rigs/small.v1.json", [](Json &json) { json["fallbacks"][0]["from"] = "N"; }, "invalid-fallback", "fallbacks[0]"));
    EXPECT_TRUE(rejects("rigs/small.v1.json", [](Json &json) { json["hysteresis"] = 45; }, "out-of-range", "hysteresis"));
    // Clip con cero cuadros por segundo y una marca fuera del clip.
    EXPECT_TRUE(rejects("clips/walk.json", [](Json &json) { json["fps"] = 0; }, "out-of-range", "fps"));
    EXPECT_TRUE(rejects("clips/walk.json", [](Json &json) { json["marks"][1]["frame"] = 8; }, "out-of-range", "marks[1].frame"));
    // Manifiesto: un campo desconocido, una ruta que sale de su carpeta, un nombre con otras mayúsculas y un esquema futuro.
    EXPECT_TRUE(rejects("catalog.json", [](Json &json) { json["extra"] = true; }, "unknown-field", "extra"));
    EXPECT_TRUE(rejects("catalog.json", [](Json &json) { json["parts"][0] = "../1.0.1/parts/linen01.json"; }, "invalid-path", "parts[0]"));
    EXPECT_TRUE(rejects("catalog.json", [](Json &json) { json["parts"][0] = "Parts/linen01.json"; }, "missing-file", ""));
    EXPECT_TRUE(rejects("catalog.json", [](Json &json) { json["schemaVersion"] = 2; }, "future-schema", "schemaVersion"));
    // Cada problema dice catálogo y archivo.
    const fs::path content = workspace.Root() / "Located";
    fs::copy(pristine, content, fs::copy_options::recursive);
    Edit(content / "Characters/FixtureA/1.0.0/clips/walk.json", [](Json &json) { json["fps"] = -1; });
    CharacterProblems problems;
    EXPECT_FALSE(Load(content, A, problems));
    EXPECT_TRUE(!problems.empty() && problems.front().catalog == "fixture-a@1.0.0" && problems.front().file == "Characters/FixtureA/1.0.0/clips/walk.json");
  }

  void TestRevisions() {
    TestSupport::TempWorkspace workspace("ae_characters_revisions");
    const fs::path content = Mount(workspace, {"A", "Common"});
    CharacterProblems problems;
    const auto first = Load(content, A, problems);
    const auto patch = Load(content, A101, problems);
    Print(problems);
    EXPECT_TRUE(first && patch);
    if (!first || !patch) {
      return;
    }
    // La revisión compatible recoloca las regiones en páginas nuevas: mismos IDs de región, otros rectángulos y otras claves de textura.
    const CharacterPart2D *before = first->FindArt("lantern01");
    const CharacterPart2D *after = patch->FindArt("lantern01");
    EXPECT_TRUE(before && after && before->regions.size() == after->regions.size());
    for (std::size_t i = 0; before && after && i < before->regions.size(); ++i) {
      EXPECT_TRUE(before->regions[i].id == after->regions[i].id && before->regions[i].pivot == after->regions[i].pivot);
    }
    EXPECT_TRUE(before && after && !(before->regions[0].rect == after->regions[0].rect));
    EXPECT_TRUE(patch->Pages()[0].texture == "FixtureA/1.0.1/body.png" && first->Pages()[0].texture == "FixtureA/1.0.0/body.png");
    // La nueva publica el paso desde 1.0.0: una apariencia de 1.0.0 migra y solo cambia su versión (REP-01).
    EXPECT_TRUE(patch->Migrations().size() == 1 && patch->Migrations()[0].from == "1.0.0" && patch->Migrations()[0].to == "1.0.1");
    const std::optional<CharacterAppearance> initial = first->Model().DefaultAppearance("settler", problems);
    CharacterMigrationReport report;
    const std::optional<CharacterAppearance> moved =
        initial ? MigrateCharacterAppearance(*initial, patch->Migrations(), patch->Model(), report, problems) : std::nullopt;
    CharacterAppearance expected = initial.value_or(CharacterAppearance{});
    expected.catalogVersion = "1.0.1";
    EXPECT_TRUE(moved && *moved == expected && problems.empty());
  }
} // namespace

int main() {
  TestViews();
  TestLoadGames();
  TestResolveView();
  TestCrossReferences();
  TestPages();
  TestValidation();
  TestRevisions();
  return TestSupport::Result();
}
