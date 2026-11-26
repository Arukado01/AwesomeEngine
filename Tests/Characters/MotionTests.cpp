#include "Graphics/Characters/CharacterCatalog2D.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/Sha256.h"

#include <SFML/Graphics/Image.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Movimiento (5E.1, 04 §18 y §13.3): el largo de cada hueso por vista, los apoyos y el avance de cada acción, la silueta, las plantillas de
// clip con sus derivados y la proyección del arte de una pieza (04 §11.2).
namespace {
  namespace fs = std::filesystem;
  using Json = nlohmann::json;

  const CharacterCatalogReference WALKER{"walker", "1.0.0", "Characters/Walker/1.0.0/catalog.json"};
  const CharacterCatalogReference A{"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"};
  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES;
  const fs::path FOLDER = "Characters/Walker/1.0.0";
  const fs::path MANIFEST = FOLDER / "catalog.json";
  const fs::path RIG = FOLDER / "rigs/walker.v1.json";
  const fs::path PART = FOLDER / "parts/leg01.json";
  const fs::path WALK = FOLDER / "clips/walk.json";
  const fs::path TEMPLATE = FOLDER / "clips/walk.leg.template.json";

  // Rodilla y pie de cada cuadro de andar, de lado, con la cadera quieta en (32, 32) sobre un lienzo de 64 x 64 y los pies en (32, 62). El pie
  // apoya del cuadro 0 al 4 y retrocede 2 px por cuadro: el personaje avanza 16 px por ciclo. Del 5 al 7 va por el aire hacia delante.
  using Step = std::array<int, 4>;
  constexpr std::array<Step, 8> WALK_E = {Step{36, 43, 40, 56}, Step{35, 44, 38, 56}, Step{34, 44, 36, 56}, Step{33, 44, 34, 56},
                                          Step{32, 44, 32, 56}, Step{35, 43, 33, 52}, Step{37, 42, 37, 51}, Step{37, 42, 40, 53}};
  constexpr Step IDLE_E = {32, 44, 32, 56};

  void Print(const CharacterProblems &problems) {
    for (const CharacterProblem &problem : problems) {
      std::fprintf(stderr, "  %s\n", DescribeCharacterProblem(problem).c_str());
    }
  }

  // Un problema con ese código cuyo campo y cuyo texto contienen lo pedido.
  bool Has(const CharacterProblems &problems, std::string_view code, std::string_view field = {}, std::string_view detail = {}) {
    const bool found = std::ranges::any_of(problems, [&](const CharacterProblem &problem) {
      return problem.code == code && problem.field.find(field) != std::string::npos && problem.detail.find(detail) != std::string::npos;
    });
    if (!found) {
      std::fprintf(stderr, "  falta el problema %.*s en %.*s con «%.*s»; llegaron:\n", static_cast<int>(code.size()), code.data(), static_cast<int>(field.size()),
                   field.data(), static_cast<int>(detail.size()), detail.data());
      Print(problems);
    }
    return found;
  }

  Json ReadJson(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return Json::parse(in);
  }

  void WriteJson(const fs::path &file, const Json &json) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary | std::ios::trunc) << json.dump(2) << '\n';
  }

  Json Point(int x, int y) { return Json::array({x, y}); }

  // Un cuadro: la raíz en los pies, la cadera y lo que dice el paso.
  Json Frame(const Step &step) {
    Json frame = Json::object();
    frame["root"] = Point(32, 62);
    frame["hip"] = Point(32, 32);
    frame["knee"] = Point(step[0], step[1]);
    frame["foot"] = Point(step[2], step[3]);
    return frame;
  }

  Json WalkFrames() {
    Json frames = Json::array();
    for (const Step &step : WALK_E) {
      frames.push_back(Frame(step));
    }
    return frames;
  }

  // El movimiento de andar: 16 px por ciclo hacia delante, con el pie apoyado del cuadro 0 al 4.
  Json WalkMotion(bool silhouette) {
    Json support = Json::object();
    support["socket"] = "foot";
    support["from"] = 0;
    support["to"] = 4;
    Json motion = Json::object();
    motion["advance"]["E"] = Json::array({16, 0});
    motion["support"] = Json::array({support});
    if (silhouette) {
      motion["silhouette"] = Json::array({5, 2}); // lo que cambian el ancho (de 4 a 9) y el alto (de 24 a 26) de la pierna dibujada
    }
    return motion;
  }

  Json Clip(const char *id, int frames, int fps) {
    Json clip = Json::object();
    clip["clipId"] = id;
    clip["frames"] = frames;
    clip["fps"] = fps;
    clip["mode"] = "loop";
    clip["mirror"] = true;
    clip["entryMarks"] = Json::array();
    clip["marks"] = Json::array();
    return clip;
  }

  // Un catálogo completo: una pierna que anda de lado, con sus huesos, su movimiento, su plantilla de clip y un clip que deriva de ella.
  void WriteWalker(const fs::path &content) {
    const fs::path meta = content / FOLDER;
    const fs::path texture = content / "Textures/Walker/1.0.0/page.png";
    fs::create_directories(texture.parent_path());
    EXPECT_TRUE(sf::Image({64, 64}, sf::Color(90, 140, 200)).saveToFile(texture));
    std::ifstream in(texture, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    WriteJson(meta / "clips/idle.json", Clip("idle", 1, 1));
    Json walk = Clip("walk", 8, 8);
    walk["template"] = "walk.leg";
    walk["templateVersion"] = "walker@1.0.0";
    WriteJson(content / WALK, walk);

    Json pattern = Json::object();
    pattern["templateId"] = "walk.leg";
    pattern["rigRevision"] = 1;
    pattern["scale"] = 1;
    pattern["canvas"] = Point(64, 64);
    pattern["root"] = Point(32, 62);
    pattern["sockets"] = Json::array({"root", "hip", "knee", "foot"});
    pattern["frames"] = 8;
    pattern["fps"] = 8;
    pattern["mode"] = "loop";
    pattern["mirror"] = true;
    pattern["entryMarks"] = Json::array();
    Json step = Json::object();
    step["frame"] = 0;
    step["markId"] = "step";
    pattern["marks"] = Json::array({step});
    pattern["poses"]["E"] = WalkFrames();
    pattern["motion"] = WalkMotion(false);
    Json source = Json::object();
    source["path"] = "Sketches/walk.png";
    source["sha256"] = Sha256Hex("walk");
    pattern["sources"] = Json::array({source});
    WriteJson(content / TEMPLATE, pattern);

    Json rig = Json::object();
    rig["rigId"] = "walker.v1";
    rig["revision"] = 1;
    rig["projection"] = "side-scroller";
    rig["scale"] = 1;
    rig["canvas"] = Point(64, 64);
    rig["root"] = Point(32, 62);
    rig["directions"] = 4;
    Json sockets = Json::array();
    sockets.push_back({{"socketId", "root"}});
    sockets.push_back({{"socketId", "hip"}, {"parent", "root"}});
    sockets.push_back({{"socketId", "knee"}, {"parent", "hip"}});
    sockets.push_back({{"socketId", "foot"}, {"parent", "knee"}});
    rig["sockets"] = sockets;
    rig["layers"] = Json::array({"thigh", "shin"});
    rig["order"]["E"] = Json::array({"thigh", "shin"});
    rig["actions"]["idle"] = "idle";
    rig["actions"]["walk"] = "walk";
    rig["poses"]["idle"]["E"] = Json::array({Frame(IDLE_E)});
    rig["poses"]["walk"]["E"] = WalkFrames();
    Json fallbacks = Json::array();
    for (const char *view : {"W", "N", "S"}) {
      Json fallback = Json::object();
      fallback["view"] = view;
      fallback["from"] = "E";
      fallback["operation"] = view[0] == 'W' ? "mirror" : "use";
      fallbacks.push_back(fallback);
    }
    rig["fallbacks"] = fallbacks;
    // El muslo mide de 11 a 13 px de lado y la espinilla, de 9 a 14: se acorta cuando el pie se levanta.
    Json thighBone = Json::object();
    thighBone["socket"] = "knee";
    thighBone["length"]["E"] = Json::array({11, 13});
    Json shinBone = Json::object();
    shinBone["socket"] = "foot";
    shinBone["length"]["E"] = Json::array({9, 14});
    rig["bones"] = Json::array({thighBone, shinBone});
    rig["motion"]["walk"] = WalkMotion(true);
    WriteJson(content / RIG, rig);

    // La pieza: un muslo y una espinilla de 4 x 14 con el pivote arriba, el mismo dibujo en todos los cuadros.
    Json regions = Json::object();
    regions["thigh"]["page"] = "page";
    regions["thigh"]["rect"] = Json::array({0, 0, 4, 14});
    regions["thigh"]["pivot"] = Point(2, 1);
    regions["shin"]["page"] = "page";
    regions["shin"]["rect"] = Json::array({4, 0, 4, 14});
    regions["shin"]["pivot"] = Point(2, 1);
    Json fragments = Json::array();
    for (const auto &[name, socket] : {std::pair{"thigh", "hip"}, std::pair{"shin", "knee"}}) {
      Json fragment = Json::object();
      fragment["fragmentId"] = name;
      fragment["layer"] = name;
      fragment["socket"] = socket;
      fragment["poses"]["idle"]["E"] = Json::array({name});
      fragment["poses"]["walk"]["E"] = Json::array({name, name, name, name, name, name, name, name});
      fragments.push_back(fragment);
    }
    Json art = Json::object();
    art["projection"] = "side-scroller";
    art["mirror"] = true;
    art["hides"] = Json::array();
    art["regions"] = regions;
    art["fragments"] = fragments;
    Json part = {{"partId", "leg01"}, {"slot", "leg"}, {"families", {"biped.leg"}}, {"variants", {"standard"}}, {"channels", Json::array()}, {"visibilityEditable", false}};
    part["representations"]["2d"] = art;
    WriteJson(content / PART, part);

    Json slot = {{"slot", "leg"}, {"required", true}, {"fallback", "leg01"}, {"accepts", {"leg01"}}};
    Json definition = Json::object();
    definition["definitionId"] = "walker";
    definition["familyId"] = "biped.leg";
    definition["slots"] = Json::array({slot});
    definition["representations"]["2d"] = "walker.v1";
    WriteJson(meta / "definitions/walker.json", definition);

    Json page = {{"pageId", "page"}, {"texture", "Walker/1.0.0/page.png"}, {"width", 64}, {"height", 64}, {"sha256", Sha256Hex(bytes)}};
    Json manifest = {{"schemaVersion", 1}, {"catalogId", "walker"}, {"catalogVersion", "1.0.0"}, {"shared", false}, {"imports", Json::array()}};
    manifest["definitions"] = Json::array({"definitions/walker.json"});
    manifest["parts"] = Json::array({"parts/leg01.json"});
    manifest["rigs2d"] = Json::array({"rigs/walker.v1.json"});
    manifest["clips2d"] = Json::array({"clips/idle.json", "clips/walk.json"});
    manifest["clipTemplates"] = Json::array({"clips/walk.leg.template.json"});
    manifest["pages"] = Json::array({page});
    manifest["migrations"] = Json::array();
    WriteJson(content / MANIFEST, manifest);
  }

  // Una carpeta Content propia con el catálogo de la pierna.
  struct Content {
    TestSupport::TempWorkspace workspace;

    explicit Content(const char *prefix) : workspace(prefix) { WriteWalker(workspace.Content()); }
    std::shared_ptr<const CharacterCatalog2D> Load(CharacterProblems &problems) const { return CharacterCatalog2D::Load(workspace.Content(), WALKER, problems); }
    void Edit(const fs::path &relative, const std::function<void(Json &)> &change) const {
      Json json = ReadJson(workspace.Content() / relative);
      change(json);
      WriteJson(workspace.Content() / relative, json);
    }
  };

  // El catálogo con un cambio; devuelve lo que diagnostica la carga, que debe fallar.
  CharacterProblems Broken(const fs::path &file, const std::function<void(Json &)> &change) {
    Content content("ae_characters_motion_bad");
    content.Edit(file, change);
    CharacterProblems problems;
    const auto catalog = content.Load(problems);
    EXPECT_TRUE(catalog == nullptr && !problems.empty());
    return problems;
  }

  // El catálogo con un cambio que debe seguir valiendo.
  bool Good(const fs::path &file, const std::function<void(Json &)> &change) {
    Content content("ae_characters_motion_good");
    content.Edit(file, change);
    CharacterProblems problems;
    const auto catalog = content.Load(problems);
    Print(problems);
    return catalog != nullptr && problems.empty();
  }

  bool Near(sf::Vector2f a, sf::Vector2f b, float tolerance = 0.001f) { return std::abs(a.x - b.x) <= tolerance && std::abs(a.y - b.y) <= tolerance; }

  // Lo que se lee: huesos, movimiento, plantilla de clip, derivado y proyección; y un catálogo de antes sigue igual.
  void TestLoad() {
    Content content("ae_characters_motion_load");
    CharacterProblems problems;
    const auto catalog = content.Load(problems);
    Print(problems);
    const CharacterRig2D *rig = catalog ? catalog->FindRig("walker.v1") : nullptr;
    EXPECT_TRUE(rig && problems.empty());
    if (!rig) {
      return;
    }
    EXPECT_TRUE(rig->bones.size() == 2 && rig->bones[0].socket == "knee" && rig->bones[0].Range(CharacterView::E) != nullptr &&
                (*rig->bones[0].Range(CharacterView::E))[1] == 13.0 && rig->bones[0].Range(CharacterView::S) == nullptr && rig->bones[1].socket == "foot");
    const CharacterMotion2D *motion = rig->Motion("walk");
    EXPECT_TRUE(motion != nullptr && rig->Motion("idle") == nullptr && rig->Motion("run") == nullptr);
    if (motion) {
      const CharacterSupport2D support{"foot", 0, 4};
      EXPECT_TRUE(motion->advance[static_cast<std::size_t>(CharacterView::E)] == (std::array<double, 2>{16.0, 0.0}) &&
                  !motion->advance[static_cast<std::size_t>(CharacterView::W)].has_value() && motion->support == std::vector<CharacterSupport2D>{support} &&
                  motion->silhouette == (std::array<double, 2>{5.0, 2.0}));
    }
    // El avance de una vista autorada, y el de su espejo; una acción o una vista sin dato no avanzan.
    EXPECT_TRUE(rig->Advance("walk", CharacterView::E, false) == (std::array<double, 2>{16.0, 0.0}) &&
                rig->Advance("walk", CharacterView::E, true) == (std::array<double, 2>{-16.0, 0.0}) &&
                rig->Advance("idle", CharacterView::E, false) == (std::array<double, 2>{0.0, 0.0}) &&
                rig->Advance("walk", CharacterView::S, false) == (std::array<double, 2>{0.0, 0.0}));
    // La plantilla de clip, con lo que exige y con sus poses, y el clip que deriva de ella.
    const CharacterClipTemplate2D *pattern = catalog->FindClipTemplate("walk.leg");
    EXPECT_TRUE(catalog->ClipTemplates().size() == 1 && pattern != nullptr && catalog->FindClipTemplate("walk") == nullptr);
    if (pattern) {
      const CharacterPoseFrames2D &poses = pattern->poses[static_cast<std::size_t>(CharacterView::E)];
      EXPECT_TRUE(pattern->clip.id == "walk.leg" && pattern->clip.frames == 8 && pattern->clip.fps == 8.f && pattern->clip.loop && pattern->clip.marks.size() == 1 &&
                  pattern->clip.marks[0].id == "step" && pattern->rigRevision == 1 && pattern->scale == 1 && pattern->canvas == (CharacterPoint{64, 64}) &&
                  pattern->root == (CharacterPoint{32, 62}) && pattern->sockets == (std::vector<std::string>{"root", "hip", "knee", "foot"}));
      EXPECT_TRUE(poses.size() == 8 && poses[0][3] == (CharacterPoint{40, 56}) && poses[6][2] == (CharacterPoint{37, 42}) &&
                  pattern->poses[static_cast<std::size_t>(CharacterView::W)].empty() && pattern->motion.support.size() == 1 && !pattern->motion.silhouette &&
                  pattern->sources.size() == 1 && pattern->sources[0].path == "Sketches/walk.png" && pattern->sources[0].sha256 == Sha256Hex("walk"));
    }
    const CharacterClip2D *walk = catalog->FindClip("walk");
    const CharacterClip2D *idle = catalog->FindClip("idle");
    EXPECT_TRUE(walk && idle && walk->templateId == "walk.leg" && walk->templateVersion == "walker@1.0.0" && idle->templateId.empty() && idle->templateVersion.empty());
    EXPECT_TRUE(catalog->FindArt("leg01") != nullptr && catalog->FindArt("leg01")->projection == "side-scroller");

    // Un catálogo de 5A a 5D no declara nada de esto y se lee igual.
    const TestSupport::TempWorkspace before("ae_characters_motion_before");
    for (const char *root : {"A", "Common"}) {
      fs::copy(FIXTURES / root, before.Content(), fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    }
    CharacterProblems older;
    const auto fixture = CharacterCatalog2D::Load(before.Content(), A, older);
    Print(older);
    EXPECT_TRUE(fixture && older.empty() && fixture->ClipTemplates().empty());
    if (fixture) {
      const CharacterRig2D *small = fixture->FindRig("small.v1");
      EXPECT_TRUE(small && small->bones.empty() && small->motion.empty() && small->Advance("walk", CharacterView::S, false) == (std::array<double, 2>{0.0, 0.0}) &&
                  fixture->FindArt("linen01") != nullptr && fixture->FindArt("linen01")->projection.empty() && fixture->FindClip("walk")->templateId.empty());
    }
  }

  // El largo de cada hueso, en cada cuadro de cada vista con rango.
  void TestBones() {
    // La rodilla seis píxeles más abajo en un cuadro: el muslo se alarga y la espinilla se queda corta. Se dice con su acción, su vista y su cuadro.
    const CharacterProblems stretched = Broken(RIG, [](Json &rig) { rig["poses"]["walk"]["E"][2]["knee"] = Point(34, 50); });
    EXPECT_TRUE(Has(stretched, "bone-out-of-range", "poses.walk.E[2]", "in action 'walk', view E, frame 2, the bone 'hip -> knee' measures 18.1 px, outside its range [11.0, 13.0]"));
    EXPECT_TRUE(Has(stretched, "bone-out-of-range", "poses.walk.E[2]", "the bone 'knee -> foot' measures 6.3 px, outside its range [9.0, 14.0]"));
    EXPECT_TRUE(std::ranges::count_if(stretched, [](const CharacterProblem &problem) { return problem.code == "bone-out-of-range"; }) == 2);
    // Sin el rango, la misma pose vale: los límites son datos del rig.
    EXPECT_TRUE(Good(RIG, [](Json &rig) {
      rig["poses"]["walk"]["E"][2]["knee"] = Point(34, 50);
      rig.erase("bones");
      rig["motion"]["walk"].erase("silhouette");
    }));
    // Lo que no es un hueso, o no tiene rango que valga.
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["bones"][0]["socket"] = "root"; }), "invalid-bone", "bones[0].socket", "'root' has no parent"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["bones"][0]["socket"] = "tail"; }), "unknown-socket", "bones[0].socket"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["bones"][1]["socket"] = "knee"; }), "duplicate-id", "bones[1]", "already measures the bone that ends at 'knee'"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["bones"][0]["length"]["E"] = Json::array({13, 11}); }), "invalid-limits", "bones[0].length.E"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["bones"][0]["length"]["E"] = Json::array({-1, 11}); }), "out-of-range", "bones[0].length.E[0]"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["bones"][0]["length"]["S"] = Json::array({11, 13}); }), "unused-limits", "bones[0].length.S", "no authored pose"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["bones"][0]["length"] = Json::object(); }), "invalid-type", "bones[0].length"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["bones"][0]["length"]["X"] = Json::array({1, 2}); }), "invalid-view", "bones[0].length.X"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["bones"][0]["width"] = 3; }), "unknown-field", "bones[0].width"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["bones"][0]["track"] = "legs"; }), "unknown-track", "bones[0].track"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["bones"] = Json::object(); }), "invalid-type", "bones"));
  }

  // Los apoyos y el avance: mientras el pie apoya, no se mueve del sitio una vez descontado lo que avanza el personaje.
  void TestSupports() {
    // El pie tres píxeles más adelante en un cuadro de su apoyo: patina. El largo de su hueso sigue en su rango.
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["poses"]["walk"]["E"][2]["foot"] = Point(39, 56); }), "sliding-support", "motion.walk.support[0]",
                    "in action 'walk', view E, frame 2, the socket 'foot' is 3.0 px from where it stood when its support began in frame 0, with the character advancing "
                    "[16.0, 0.0] px per cycle (at most 1)"));
    // El mismo paso con la mitad de avance: el ciclo ya no coincide con lo que recorre el pie, y se nota en el segundo cuadro.
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"]["advance"]["E"] = Json::array({8, 0}); }), "sliding-support", "motion.walk.support[0]",
                    "frame 2, the socket 'foot' is 2.0 px from where it stood when its support began in frame 0, with the character advancing [8.0, 0.0]"));
    // Sin avance declarado, el personaje no se mueve: un pie que retrocede patina.
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"].erase("advance"); }), "sliding-support", "motion.walk.support[0]", "advancing [0.0, 0.0]"));
    // Un píxel de más sigue valiendo: el arte es de píxeles enteros.
    EXPECT_TRUE(Good(RIG, [](Json &rig) { rig["poses"]["walk"]["E"][2]["foot"] = Point(37, 56); }));
    // Un apoyo que cruza el final del ciclo: del último cuadro al 4, con el pie ya en el suelo dos píxeles por delante.
    EXPECT_TRUE(Good(RIG, [](Json &rig) {
      rig["poses"]["walk"]["E"][7]["foot"] = Point(42, 56);
      rig["motion"]["walk"]["support"][0]["from"] = 7;
      rig.erase("bones");
      rig["motion"]["walk"].erase("silhouette");
    }));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) {
                      rig["motion"]["walk"]["support"][0]["from"] = 7;
                      rig.erase("bones");
                    }),
                    "sliding-support", "motion.walk.support[0]", "frame 0, the socket 'foot' is 3.0 px from where it stood when its support began in frame 7"));
    // Lo que no es un movimiento.
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["run"] = Json::object(); }), "unknown-action", "motion.run"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"]["advance"]["S"] = Json::array({0, 16}); }), "unused-advance", "motion.walk.advance.S", "no authored pose"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"]["advance"]["E"] = Json::array({16}); }), "invalid-type", "motion.walk.advance.E"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"]["advance"]["Q"] = Json::array({1, 1}); }), "invalid-view", "motion.walk.advance.Q"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"]["support"][0]["socket"] = "hand"; }), "unknown-socket", "motion.walk.support[0].socket"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"]["support"][0]["to"] = 8; }), "out-of-range", "motion.walk.support[0].to"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"]["support"][0].erase("from"); }), "missing-field", "motion.walk.support[0].from"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"]["speed"] = 3; }), "unknown-field", "motion.walk.speed"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"] = Json::array(); }), "invalid-type", "motion"));
    // Una acción quieta también puede declarar su apoyo.
    EXPECT_TRUE(Good(RIG, [](Json &rig) {
      Json support = Json::object();
      support["socket"] = "foot";
      support["from"] = 0;
      support["to"] = 0;
      rig["motion"]["idle"]["support"] = Json::array({support});
    }));
  }

  // La silueta: lo dibujado con la pieza de reserva no cambia más de lo que declara la acción.
  void TestSilhouette() {
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"]["silhouette"] = Json::array({4, 2}); }), "unstable-silhouette", "definitions.walker",
                    "definition 'walker', rig 'walker.v1', action 'walk', view E: the character is 4 px wide in frame 4 and 9 px in frame 6: its width changes 5 px along "
                    "the action, more than the 4.0 px its motion allows"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"]["silhouette"] = Json::array({5, 1}); }), "unstable-silhouette", "definitions.walker",
                    "the character is 24 px tall in frame 6 and 26 px in frame 1: its height changes 2 px along the action, more than the 1.0 px its motion allows"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"]["silhouette"] = Json::array({5}); }), "invalid-type", "motion.walk.silhouette"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["motion"]["walk"]["silhouette"] = Json::array({-1, 2}); }), "out-of-range", "motion.walk.silhouette[0]"));
    // Sin declararla no se comprueba.
    EXPECT_TRUE(Good(RIG, [](Json &rig) { rig["motion"]["walk"].erase("silhouette"); }));
  }

  // La escena mueve al actor al paso que da su acción y el pie apoyado no patina: de lado, por su espejo y con otra escala.
  void TestScene() {
    Content content("ae_characters_motion_scene");
    CharacterProblems problems;
    const auto catalog = content.Load(problems);
    Print(problems);
    EXPECT_TRUE(catalog != nullptr);
    if (!catalog) {
      return;
    }
    AnimationManager animations;
    CharacterSprite2D actor(catalog, "walker", animations, 1);
    EXPECT_TRUE(actor.Valid() && actor.SetAction("idle"));
    actor.SetView(CharacterView::E);
    EXPECT_TRUE(Near(actor.Advance(), {0.f, 0.f}) && Near(actor.Velocity(), {0.f, 0.f}));
    EXPECT_TRUE(actor.SetAction("walk"));
    // Ocho cuadros a ocho por segundo: un ciclo por segundo, 16 px por segundo.
    EXPECT_TRUE(Near(actor.Advance(), {16.f, 0.f}) && Near(actor.Velocity(), {16.f, 0.f}));
    struct Case {
      CharacterView view;
      float scale;
      sf::Vector2f advance;
    };
    for (const Case &item : {Case{CharacterView::E, 1.f, {16.f, 0.f}}, Case{CharacterView::W, 1.f, {-16.f, 0.f}}, Case{CharacterView::E, 2.f, {32.f, 0.f}},
                             Case{CharacterView::N, 1.f, {16.f, 0.f}}}) {
      actor.SetView(item.view);
      actor.SetScale(item.scale);
      EXPECT_TRUE(Near(actor.Advance(), item.advance) && Near(actor.Velocity(), item.advance));
      const sf::Vector2f velocity = actor.Velocity();
      const sf::Vector2f start(100.f, 200.f);
      std::optional<sf::Vector2f> planted;
      float worst = 0.f;
      for (int frame = 0; frame <= 4; ++frame) {
        const float seconds = static_cast<float>(frame) / 8.f;
        EXPECT_TRUE(actor.Restart());
        animations.AdvanceGroup(1, seconds + 0.5f / 8.f);
        (void)actor.TakeMarks();
        actor.SetFeet(start + velocity * seconds);
        const std::optional<sf::Vector2f> foot = actor.Socket("foot");
        EXPECT_TRUE(actor.Frame() == frame && foot.has_value());
        if (!foot) {
          continue;
        }
        planted = planted ? planted : foot;
        worst = std::max({worst, std::abs(foot->x - planted->x), std::abs(foot->y - planted->y)});
      }
      // El pie apoyado se queda donde pisó, a un píxel como mucho a la escala del arte.
      EXPECT_TRUE(planted.has_value() && worst <= static_cast<float>(CHARACTER_SUPPORT_TOLERANCE) * item.scale);
      if (worst > static_cast<float>(CHARACTER_SUPPORT_TOLERANCE) * item.scale) {
        std::fprintf(stderr, "  el pie patina %.2f px en la vista %s a escala %.0f\n", static_cast<double>(worst), std::string(CharacterViewName(item.view)).c_str(),
                     static_cast<double>(item.scale));
      }
    }
    // A la mitad de esa velocidad, el mismo pie resbala: la medida distingue una escena que no va al paso.
    actor.SetView(CharacterView::E);
    actor.SetScale(1.f);
    EXPECT_TRUE(actor.Restart());
    const std::optional<sf::Vector2f> first = actor.Socket("foot");
    animations.AdvanceGroup(1, 4.5f / 8.f);
    actor.SetFeet(actor.Feet() + actor.Velocity() * 0.5f * (4.f / 8.f));
    const std::optional<sf::Vector2f> last = actor.Socket("foot");
    EXPECT_TRUE(first && last && actor.Frame() == 4 && std::abs(last->x - first->x) > 3.f);
  }

  // Plantillas de clip (04 §13.2) y la referencia de un clip derivado.
  void TestTemplates() {
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern["poses"]["E"].erase(7); }), "frame-count-mismatch", "poses.E", "has 7 frames and the template has 8"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern["poses"]["E"][3].erase("foot"); }), "missing-socket", "poses.E[3]", "view E, frame 3"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern["poses"]["E"][3]["tail"] = Point(1, 1); }), "unknown-socket", "poses.E[3].tail"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern["poses"] = Json::object(); }), "invalid-type", "poses"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern["poses"]["X"] = Json::array(); }), "invalid-pose", "poses.X"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern["sockets"] = Json::array(); }), "invalid-type", "sockets"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern.erase("rigRevision"); }), "missing-field", "rigRevision"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern["frames"] = 0; }), "out-of-range", "frames"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern["rigId"] = "walker.v1"; }), "unknown-field", "rigId"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern["sources"][0]["sha256"] = "abc"; }), "invalid-hash", "sources[0].sha256"));
    // Su movimiento se comprueba con sus propias poses, y se dice que es de la plantilla.
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern["poses"]["E"][2]["foot"] = Point(39, 56); }), "sliding-support", "motion.support[0]",
                    "in the clip template 'walk.leg', view E, frame 2, the socket 'foot' is 3.0 px"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern["motion"]["support"][0]["socket"] = "hand"; }), "unknown-socket", "motion.support[0].socket"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &pattern) { pattern["motion"]["advance"]["S"] = Json::array({0, 4}); }), "unused-advance", "motion.advance.S"));
    // La lista del manifiesto, como las demás.
    EXPECT_TRUE(Has(Broken(MANIFEST, [](Json &manifest) { manifest["clipTemplates"].push_back("clips/missing.json"); }), "missing-file", "", "exact name"));
    EXPECT_TRUE(Has(Broken(MANIFEST, [](Json &manifest) { manifest["clipTemplates"] = "clips/walk.leg.template.json"; }), "invalid-type", "clipTemplates"));
    {
      Content content("ae_characters_motion_twice");
      fs::copy_file(content.workspace.Content() / TEMPLATE, content.workspace.Content() / FOLDER / "clips/walk.copy.json");
      content.Edit(MANIFEST, [](Json &manifest) { manifest["clipTemplates"].push_back("clips/walk.copy.json"); });
      CharacterProblems problems;
      EXPECT_TRUE(content.Load(problems) == nullptr && Has(problems, "duplicate-id", "templateId", "two clip templates use the same ID"));
    }
    // El clip derivado: nombra una plantilla que el catálogo publica y la versión de la que salió, las dos cosas o ninguna.
    EXPECT_TRUE(Has(Broken(WALK, [](Json &clip) { clip["template"] = "run.leg"; }), "unknown-template", "template", "names a clip template this catalog does not publish"));
    EXPECT_TRUE(Has(Broken(WALK, [](Json &clip) { clip.erase("templateVersion"); }), "invalid-derivation", "templateVersion"));
    EXPECT_TRUE(Has(Broken(WALK, [](Json &clip) { clip.erase("template"); }), "invalid-derivation", "template"));
    EXPECT_TRUE(Has(Broken(WALK, [](Json &clip) { clip["templateVersion"] = "walker"; }), "invalid-version", "templateVersion"));
    EXPECT_TRUE(Has(Broken(WALK, [](Json &clip) { clip["templateVersion"] = "walker@1.0"; }), "invalid-version", "templateVersion"));
    // El derivado se puede editar sin que deje de valer: es un clip como los demás, y su procedencia, un dato.
    EXPECT_TRUE(Good(WALK, [](Json &clip) { clip["fps"] = 10; }));
    // Sin plantillas ni derivados, el catálogo es el de siempre.
    {
      Content content("ae_characters_motion_plain");
      content.Edit(MANIFEST, [](Json &manifest) { manifest.erase("clipTemplates"); });
      content.Edit(WALK, [](Json &clip) {
        clip.erase("template");
        clip.erase("templateVersion");
      });
      CharacterProblems problems;
      const auto catalog = content.Load(problems);
      Print(problems);
      EXPECT_TRUE(catalog && problems.empty() && catalog->ClipTemplates().empty() && catalog->FindClip("walk")->templateId.empty());
    }
  }

  // Arte por perspectiva (04 §11.2): una pieza dibujada para una proyección no vale en un rig de otra.
  void TestProjection() {
    EXPECT_TRUE(Has(Broken(PART, [](Json &part) { part["representations"]["2d"]["projection"] = "topdown"; }), "foreign-projection", "parts.leg01.representations.2d.projection",
                    "the part 'leg01' is drawn for the topdown projection and the definition 'walker' uses the rig 'walker.v1', which is side-scroller"));
    EXPECT_TRUE(Has(Broken(PART, [](Json &part) { part["representations"]["2d"]["projection"] = "sideways"; }), "invalid-projection", "representations.2d.projection"));
    EXPECT_TRUE(Has(Broken(PART, [](Json &part) { part["representations"]["2d"]["projection"] = 2; }), "invalid-type", "representations.2d.projection"));
    // Una pieza que no la dice vale en cualquier rig, como hasta ahora.
    EXPECT_TRUE(Good(PART, [](Json &part) { part["representations"]["2d"].erase("projection"); }));
    // Y el rig puede cambiar de proyección con ella.
    {
      Content content("ae_characters_motion_topdown");
      content.Edit(PART, [](Json &part) { part["representations"]["2d"]["projection"] = "topdown"; });
      content.Edit(RIG, [](Json &rig) { rig["projection"] = "topdown"; });
      CharacterProblems problems;
      const auto catalog = content.Load(problems);
      Print(problems);
      EXPECT_TRUE(catalog && problems.empty());
    }
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  TestLoad();
  TestBones();
  TestSupports();
  TestSilhouette();
  TestScene();
  TestTemplates();
  TestProjection();
  return TestSupport::Result();
}
