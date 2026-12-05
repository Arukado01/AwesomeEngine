#include "Graphics/Characters/CharacterCatalog2D.h"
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
#include <initializer_list>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// Rigs con límites (5D.1, R46 y 04 §18): el rango de cada articulación por vista, las uniones entre piezas y las plantillas de rig (04 §12.2).
namespace {
  namespace fs = std::filesystem;
  using Json = nlohmann::json;

  const CharacterCatalogReference LIMBS{"limbs", "1.0.0", "Characters/Limbs/1.0.0/catalog.json"};
  const CharacterCatalogReference A{"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"};
  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES;
  const fs::path FOLDER = "Characters/Limbs/1.0.0";
  const fs::path MANIFEST = FOLDER / "catalog.json";
  const fs::path RIG = FOLDER / "rigs/leg.v1.json";
  const fs::path DERIVED_A = FOLDER / "rigs/leg.a.json";
  const fs::path DERIVED_B = FOLDER / "rigs/leg.b.json";
  const fs::path TEMPLATE = FOLDER / "rigs/leg.template.json";
  const fs::path PART = FOLDER / "parts/leg01.json";

  // Cadera, rodilla y pie de un cuadro: x e y de cada uno, en el lienzo de 64 x 64 con los pies en (32, 62).
  using Leg = std::array<int, 6>;
  constexpr std::array<Leg, 1> IDLE_E = {Leg{32, 32, 33, 44, 32, 56}};
  constexpr std::array<Leg, 4> WALK_E = {Leg{32, 32, 35, 43, 33, 55}, Leg{32, 32, 34, 44, 31, 55}, Leg{32, 32, 31, 44, 27, 54}, Leg{32, 32, 33, 44, 32, 56}};
  constexpr std::array<Leg, 1> IDLE_S = {Leg{30, 32, 30, 44, 30, 56}};
  constexpr std::array<Leg, 4> WALK_S = {Leg{30, 32, 30, 44, 30, 56}, Leg{30, 32, 31, 44, 30, 56}, Leg{30, 32, 30, 44, 30, 56}, Leg{30, 32, 29, 44, 30, 56}};

  std::vector<Leg> FramesOf(std::string_view action, std::string_view view) {
    if (action == "idle") {
      return view == "E" ? std::vector<Leg>(IDLE_E.begin(), IDLE_E.end()) : std::vector<Leg>(IDLE_S.begin(), IDLE_S.end());
    }
    return view == "E" ? std::vector<Leg>(WALK_E.begin(), WALK_E.end()) : std::vector<Leg>(WALK_S.begin(), WALK_S.end());
  }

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

  // Coloca cadera, rodilla y pie de un cuadro de una pose del rig.
  void SetLeg(Json &rig, const char *action, const char *view, std::size_t frame, const Leg &leg) {
    Json &pose = rig["poses"][action][view][frame];
    pose["hip"] = Point(leg[0], leg[1]);
    pose["knee"] = Point(leg[2], leg[3]);
    pose["foot"] = Point(leg[4], leg[5]);
  }

  // El rig de la pierna, como rig o como plantilla: la rodilla se dobla hacia atrás de 0 a 160 grados de lado y casi nada de frente.
  Json LegRig(const char *idKey, const char *id, bool joints) {
    Json rig = Json::object();
    rig[idKey] = id;
    rig["revision"] = 1;
    rig["projection"] = "side-scroller";
    rig["scale"] = 1;
    rig["canvas"] = Point(64, 64);
    rig["root"] = Point(32, 62);
    rig["directions"] = 4;
    Json sockets = Json::array();
    sockets.push_back({{"socketId", "root"}});
    sockets.push_back({{"socketId", "pelvis"}, {"parent", "root"}});
    sockets.push_back({{"socketId", "hip"}, {"parent", "pelvis"}});
    sockets.push_back({{"socketId", "knee"}, {"parent", "hip"}});
    sockets.push_back({{"socketId", "foot"}, {"parent", "knee"}});
    rig["sockets"] = sockets;
    rig["layers"] = Json::array({"thigh", "shin"});
    rig["order"]["E"] = Json::array({"thigh", "shin"});
    rig["order"]["S"] = Json::array({"thigh", "shin"});
    rig["actions"]["idle"] = "idle";
    rig["actions"]["walk"] = "walk";
    for (const char *action : {"idle", "walk"}) {
      for (const char *view : {"E", "S"}) {
        Json frames = Json::array();
        for (const Leg &leg : FramesOf(action, view)) {
          Json frame = Json::object();
          frame["root"] = Point(32, 62);
          frame["pelvis"] = Point(leg[0], 30);
          frame["hip"] = Point(leg[0], leg[1]);
          frame["knee"] = Point(leg[2], leg[3]);
          frame["foot"] = Point(leg[4], leg[5]);
          frames.push_back(frame);
        }
        rig["poses"][action][view] = frames;
      }
    }
    Json mirror = Json::object();
    mirror["view"] = "W";
    mirror["from"] = "E";
    mirror["operation"] = "mirror";
    Json use = Json::object();
    use["view"] = "N";
    use["from"] = "S";
    use["operation"] = "use";
    rig["fallbacks"] = Json::array({mirror, use});
    if (joints) {
      Json knee = Json::object();
      knee["socket"] = "knee";
      knee["from"] = "hip";
      knee["to"] = "foot";
      knee["limits"]["E"] = Json::array({0, 160});
      knee["limits"]["S"] = Json::array({-20, 20});
      rig["joints"] = Json::array({knee});
    }
    return rig;
  }

  // Un catálogo de prueba completo: la pierna con su plantilla, dos rigs derivados y una pieza con un muslo y una espinilla que se unen en la rodilla.
  void WriteLimbs(const fs::path &content) {
    const fs::path meta = content / FOLDER;
    const fs::path texture = content / "Textures/Limbs/1.0.0/page.png";
    fs::create_directories(texture.parent_path());
    EXPECT_TRUE(sf::Image({64, 64}, sf::Color(90, 140, 200)).saveToFile(texture));
    std::ifstream in(texture, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    WriteJson(meta / "clips/idle.json", {{"clipId", "idle"}, {"frames", 1}, {"fps", 1}, {"mode", "loop"}, {"mirror", true}, {"entryMarks", Json::array()}, {"marks", Json::array()}});
    WriteJson(meta / "clips/walk.json", {{"clipId", "walk"}, {"frames", 4}, {"fps", 8}, {"mode", "loop"}, {"mirror", true}, {"entryMarks", Json::array()}, {"marks", Json::array()}});
    WriteJson(content / RIG, LegRig("rigId", "leg.v1", true));
    Json templateRig = LegRig("templateId", "leg", true);
    Json source = Json::object();
    source["path"] = "Sketches/leg.png";
    source["sha256"] = Sha256Hex("leg");
    templateRig["sources"] = Json::array({source});
    WriteJson(content / TEMPLATE, templateRig);
    // leg.a deriva sin límites; leg.b los lleva y mueve un píxel la rodilla del último cuadro de walk.
    Json a = LegRig("rigId", "leg.a", false);
    a["template"] = "leg";
    WriteJson(content / DERIVED_A, a);
    Json b = LegRig("rigId", "leg.b", true);
    b["template"] = "leg";
    SetLeg(b, "walk", "E", 3, Leg{32, 32, 34, 44, 32, 56});
    WriteJson(content / DERIVED_B, b);
    // Cada cuadro tiene su dibujo de muslo y de espinilla, con el pivote arriba y el extremo donde cae el socket siguiente.
    Json regions = Json::object();
    Json thigh = Json::object();
    Json shin = Json::object();
    for (const char *action : {"idle", "walk"}) {
      for (const char *view : {"E", "S"}) {
        Json thighIds = Json::array();
        Json shinIds = Json::array();
        const std::vector<Leg> frames = FramesOf(action, view);
        for (std::size_t f = 0; f < frames.size(); ++f) {
          const Leg &leg = frames[f];
          const std::string suffix = std::string(action) + (view[0] == 'E' ? ".e." : ".s.") + std::to_string(f);
          Json upper = Json::object();
          upper["page"] = "page";
          upper["rect"] = Json::array({0, 0, 4, 14});
          upper["pivot"] = Point(2, 1);
          upper["ends"]["knee"] = Point(2 + leg[2] - leg[0], 1 + leg[3] - leg[1]);
          Json lower = Json::object();
          lower["page"] = "page";
          lower["rect"] = Json::array({4, 0, 4, 14});
          lower["pivot"] = Point(2, 1);
          lower["ends"]["foot"] = Point(2 + leg[4] - leg[2], 1 + leg[5] - leg[3]);
          regions["thigh." + suffix] = upper;
          regions["shin." + suffix] = lower;
          thighIds.push_back("thigh." + suffix);
          shinIds.push_back("shin." + suffix);
        }
        thigh[action][view] = thighIds;
        shin[action][view] = shinIds;
      }
    }
    Json fragments = Json::array();
    fragments.push_back({{"fragmentId", "thigh"}, {"layer", "thigh"}, {"socket", "hip"}, {"poses", thigh}});
    fragments.push_back({{"fragmentId", "shin"}, {"layer", "shin"}, {"socket", "knee"}, {"poses", shin}});
    Json art = Json::object();
    art["mirror"] = true;
    art["hides"] = Json::array();
    art["regions"] = regions;
    art["fragments"] = fragments;
    Json part = {{"partId", "leg01"}, {"slot", "leg"}, {"families", {"human.limb"}}, {"variants", {"standard"}}, {"channels", Json::array()}, {"visibilityEditable", false}};
    part["representations"]["2d"] = art;
    WriteJson(content / PART, part);
    // Cuatro definiciones: dos sobre el rig con límites, para ver que una unión abierta se dice una vez, y una sobre cada derivado.
    constexpr std::array<const char *, 4> NAMES = {"stander", "sitter", "walker", "runner"};
    constexpr std::array<const char *, 4> RIGS = {"leg.v1", "leg.v1", "leg.a", "leg.b"};
    Json definitions = Json::array();
    for (std::size_t i = 0; i < NAMES.size(); ++i) {
      Json slot = {{"slot", "leg"}, {"required", true}, {"fallback", "leg01"}, {"accepts", {"leg01"}}};
      Json record = Json::object();
      record["definitionId"] = NAMES[i];
      record["familyId"] = "human.limb";
      record["slots"] = Json::array({slot});
      record["representations"]["2d"] = RIGS[i];
      WriteJson(meta / "definitions" / (std::string(NAMES[i]) + ".json"), record);
      definitions.push_back("definitions/" + std::string(NAMES[i]) + ".json");
    }
    Json page = {{"pageId", "page"}, {"texture", "Limbs/1.0.0/page.png"}, {"width", 64}, {"height", 64}, {"sha256", Sha256Hex(bytes)}};
    Json manifest = {{"schemaVersion", 1}, {"catalogId", "limbs"}, {"catalogVersion", "1.0.0"}, {"shared", false}, {"imports", Json::array()}};
    manifest["definitions"] = definitions;
    manifest["parts"] = Json::array({"parts/leg01.json"});
    manifest["rigs2d"] = Json::array({"rigs/leg.v1.json", "rigs/leg.a.json", "rigs/leg.b.json"});
    manifest["rigTemplates"] = Json::array({"rigs/leg.template.json"});
    manifest["clips2d"] = Json::array({"clips/idle.json", "clips/walk.json"});
    manifest["pages"] = Json::array({page});
    manifest["migrations"] = Json::array();
    WriteJson(content / MANIFEST, manifest);
  }

  // Una carpeta Content propia con el catálogo de la pierna.
  struct Content {
    TestSupport::TempWorkspace workspace;

    explicit Content(const char *prefix) : workspace(prefix) { WriteLimbs(workspace.Content()); }
    std::shared_ptr<const CharacterCatalog2D> Load(CharacterProblems &problems) const { return CharacterCatalog2D::Load(workspace.Content(), LIMBS, problems); }
    // Cambia un JSON del catálogo y lo vuelve a escribir.
    void Edit(const fs::path &relative, const std::function<void(Json &)> &change) const {
      Json json = ReadJson(workspace.Content() / relative);
      change(json);
      WriteJson(workspace.Content() / relative, json);
    }
  };

  // El catálogo con un cambio; devuelve lo que diagnostica la carga, que debe fallar.
  CharacterProblems Broken(const fs::path &file, const std::function<void(Json &)> &change) {
    Content content("ae_characters_rigs_bad");
    content.Edit(file, change);
    CharacterProblems problems;
    const auto catalog = content.Load(problems);
    EXPECT_TRUE(catalog == nullptr && !problems.empty());
    return problems;
  }

  // El catálogo con un cambio que debe seguir valiendo.
  bool Good(const fs::path &file, const std::function<void(Json &)> &change) {
    Content content("ae_characters_rigs_good");
    content.Edit(file, change);
    CharacterProblems problems;
    const auto catalog = content.Load(problems);
    Print(problems);
    return catalog != nullptr && problems.empty();
  }

  // El ángulo de una articulación: recto es 0, y el signo dice hacia dónde gira el hueso que sale.
  void TestBend() {
    const auto near = [](std::optional<double> value, double expected) { return value && std::abs(*value - expected) < 1e-9; };
    EXPECT_TRUE(near(CharacterJointBend({0, 0}, {0, 10}, {0, 20}), 0));
    EXPECT_TRUE(near(CharacterJointBend({0, 0}, {0, 10}, {-10, 10}), 90)); // baja y gira a su derecha, como las agujas del reloj en pantalla
    EXPECT_TRUE(near(CharacterJointBend({0, 0}, {0, 10}, {10, 10}), -90));
    EXPECT_TRUE(near(CharacterJointBend({0, 0}, {0, 10}, {0, 0}), 180)); // doblado del todo sobre sí mismo
    EXPECT_TRUE(near(CharacterJointBend({32, 32}, {31, 44}, {27, 54}), std::atan2(38.0, 124.0) * 180.0 / 3.14159265358979323846));
    EXPECT_FALSE(CharacterJointBend({5, 5}, {5, 5}, {9, 9}).has_value());
    EXPECT_FALSE(CharacterJointBend({1, 1}, {5, 5}, {5, 5}).has_value());
  }

  void TestLoad() {
    Content content("ae_characters_rigs_load");
    CharacterProblems problems;
    const auto catalog = content.Load(problems);
    Print(problems);
    const CharacterRig2D *rig = catalog ? catalog->FindRig("leg.v1") : nullptr;
    EXPECT_TRUE(rig && problems.empty());
    if (!rig) {
      return;
    }
    EXPECT_TRUE(rig->joints.size() == 1 && rig->joints[0].socket == "knee" && rig->joints[0].from == "hip" && rig->joints[0].to == "foot" && rig->joints[0].track.empty());
    const std::array<double, 2> *east = rig->joints[0].Range(CharacterView::E);
    const std::array<double, 2> *south = rig->joints[0].Range(CharacterView::S);
    EXPECT_TRUE(east && (*east)[0] == 0 && (*east)[1] == 160 && south && (*south)[0] == -20 && (*south)[1] == 20);
    EXPECT_TRUE(!rig->joints[0].Range(CharacterView::W) && !rig->joints[0].Range(CharacterView::N) && rig->templateId.empty());
    // La plantilla se publica aparte, con sus archivos de origen; las derivadas la citan y las definiciones las usan como cualquier rig.
    const CharacterRigTemplate2D *leg = catalog->FindRigTemplate("leg");
    EXPECT_TRUE(leg && catalog->RigTemplates().size() == 1 && leg->rig.joints.size() == 1 && leg->sources.size() == 1 && leg->sources[0].path == "Sketches/leg.png" &&
                leg->sources[0].sha256 == Sha256Hex("leg") && !catalog->FindRigTemplate("leg.v1") && !catalog->FindRig("leg"));
    const CharacterRig2D *a = catalog->FindRig("leg.a");
    const CharacterRig2D *b = catalog->FindRig("leg.b");
    EXPECT_TRUE(a && b && a->templateId == "leg" && b->templateId == "leg" && a->joints.empty() && b->joints.size() == 1);
    EXPECT_TRUE(catalog->RigOf("walker") == a && catalog->RigOf("runner") == b && catalog->RigOf("stander") == rig);
    // Editar una derivada no toca su plantilla: leg.b mueve la rodilla de un cuadro y la plantilla sigue como el rig original.
    if (leg && b) {
      const CharacterPoseFrames2D *original = rig->Pose("walk", CharacterView::E);
      const CharacterPoseFrames2D *shared = leg->rig.Pose("walk", CharacterView::E);
      const CharacterPoseFrames2D *edited = b->Pose("walk", CharacterView::E);
      const std::size_t knee = rig->SocketIndex("knee").value_or(0);
      EXPECT_TRUE(original && shared && edited && (*shared)[3][knee] == (*original)[3][knee] && (*edited)[3][knee] == (CharacterPoint{34, 44}) &&
                  (*shared)[3][knee] == (CharacterPoint{33, 44}));
    }
    // Cada región lleva su unión: el socket y el punto del dibujo que cae sobre él.
    const CharacterPart2D *art = catalog->FindArt("leg01");
    const auto region = art ? std::ranges::find(art->regions, std::string("thigh.walk.e.2"), &CharacterRegion2D::id) : std::vector<CharacterRegion2D>::const_iterator{};
    EXPECT_TRUE(art && region != art->regions.end() && region->ends.size() == 1 && region->ends[0].first == "knee" && region->ends[0].second == (CharacterPoint{1, 13}));
  }

  // Cada cuadro de las poses dibujadas, en las vistas con rango (R46 y CH-06): una rodilla al revés no se publica.
  void TestJointLimits() {
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { SetLeg(rig, "walk", "E", 2, Leg{32, 32, 29, 44, 31, 55}); }), "joint-out-of-range", "poses.walk.E[2]",
                    "in action 'walk', view E, frame 2, the joint 'knee' (hip -> knee -> foot) bends -24.3 degrees, outside its range [0.0, 160.0]"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { SetLeg(rig, "walk", "S", 1, Leg{30, 32, 34, 44, 30, 56}); }), "joint-out-of-range", "poses.walk.S[1]", "view S, frame 1"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { SetLeg(rig, "idle", "S", 0, Leg{30, 32, 30, 32, 30, 56}); }), "degenerate-joint", "poses.idle.S[0]", "without length"));
    // La plantilla se comprueba igual que un rig.
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &rig) { SetLeg(rig, "walk", "E", 1, Leg{32, 32, 30, 44, 33, 55}); }), "joint-out-of-range", "poses.walk.E[1]", "frame 1"));
    // En el borde del rango vale: una pierna recta de lado está en 0 grados.
    EXPECT_TRUE(Good(RIG, [](Json &rig) { SetLeg(rig, "walk", "E", 3, Leg{32, 32, 32, 44, 32, 56}); }));
    // Lo que declara la articulación tiene que existir en el árbol del rig.
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["joints"][0]["from"] = "pelvis"; }), "invalid-joint", "joints[0].from", "must be the parent of the joint 'knee'"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["joints"][0]["to"] = "hip"; }), "invalid-joint", "joints[0].to", "must be a child of the joint 'knee'"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["joints"][0]["socket"] = "elbow"; }), "unknown-socket", "joints[0].socket"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["joints"][0]["track"] = "arms"; }), "unknown-track", "joints[0].track"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["joints"][0]["stiffness"] = 1; }), "unknown-field", "joints[0].stiffness"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) {
      const Json copy = rig["joints"][0];
      rig["joints"].push_back(copy);
    }), "duplicate-id", "joints[1]", "toward 'foot'"));
    // Rangos: de -180 a 180, mínimo antes que máximo, y solo en vistas con poses; una vista reflejada sigue a la suya.
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["joints"][0]["limits"]["W"] = Json::array({0, 10}); }), "unused-limits", "joints[0].limits.W", "mirrored"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["joints"][0]["limits"]["E"] = Json::array({90, 10}); }), "invalid-limits", "joints[0].limits.E"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["joints"][0]["limits"]["E"] = Json::array({0, 200}); }), "out-of-range", "joints[0].limits.E[1]"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["joints"][0]["limits"] = Json::object(); }), "invalid-type", "joints[0].limits"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["joints"][0]["limits"]["Q"] = Json::array({0, 10}); }), "invalid-view", "joints[0].limits.Q"));
    // Con pistas, la articulación se comprueba en las acciones de la suya.
    const auto tracked = [](Json &rig) {
      Json track = Json::object();
      track["trackId"] = "main";
      track["layers"] = Json::array({"thigh", "shin"});
      rig["tracks"] = Json::array({track});
      rig["joints"][0]["track"] = "main";
    };
    EXPECT_TRUE(Good(RIG, tracked));
    EXPECT_TRUE(Has(Broken(RIG, [&](Json &rig) { tracked(rig); SetLeg(rig, "walk", "E", 2, Leg{32, 32, 29, 44, 31, 55}); }), "joint-out-of-range", "poses.walk.E[2]"));
  }

  // Uniones (04 §18): el extremo de cada dibujo cae a un píxel como mucho del socket que toca, en cada cuadro de cada rig que la usa.
  void TestUnions() {
    EXPECT_TRUE(Good(PART, [](Json &part) { part["representations"]["2d"]["regions"]["thigh.walk.e.1"]["ends"]["knee"][0] = 5; }));
    const CharacterProblems open = Broken(PART, [](Json &part) { part["representations"]["2d"]["regions"]["thigh.walk.e.1"]["ends"]["knee"][0] = 7; });
    EXPECT_TRUE(Has(open, "open-union", "parts.leg01.representations.2d.fragments.thigh.poses.walk.E[1]",
                    "in action 'walk', view E, frame 1, the region 'thigh.walk.e.1' of fragment 'thigh' ends 3 px from the socket 'knee' of rig 'leg.v1' (at most 1)"));
    // Una vez por rig, aunque dos definiciones lo usen: leg.v1, leg.a y leg.b.
    const auto count = [&](std::string_view rig) {
      return std::ranges::count_if(open, [&](const CharacterProblem &problem) { return problem.code == "open-union" && problem.detail.find(rig) != std::string::npos; });
    };
    EXPECT_TRUE(count("rig 'leg.v1'") == 1 && count("rig 'leg.a'") == 1 && count("rig 'leg.b'") == 1 && count("") == 3);
    EXPECT_TRUE(std::ranges::all_of(open, [](const CharacterProblem &problem) { return problem.code != "open-union" || problem.id == "leg01"; }));
    EXPECT_TRUE(Has(Broken(PART, [](Json &part) { part["representations"]["2d"]["regions"]["shin.idle.s.0"]["ends"]["toe"] = Point(1, 1); }), "incompatible-rig",
                    "parts.leg01.representations.2d.regions.shin.idle.s.0.ends.toe", "has no such socket"));
    EXPECT_TRUE(Has(Broken(PART, [](Json &part) { part["representations"]["2d"]["regions"]["shin.idle.s.0"]["ends"] = Json::array({1, 2}); }), "invalid-type", "ends"));
    EXPECT_TRUE(Has(Broken(PART, [](Json &part) { part["representations"]["2d"]["regions"]["shin.idle.s.0"]["ends"]["Foot"] = Point(1, 1); }), "invalid-id", "ends.Foot"));
    EXPECT_TRUE(Has(Broken(PART, [](Json &part) { part["representations"]["2d"]["regions"]["shin.idle.s.0"]["ends"]["foot"] = 3; }), "invalid-type", "ends.foot"));
  }

  // Plantillas (04 §12.2): un rig derivado conserva la revisión, la escala, el árbol de sockets, el lienzo, la raíz, la proyección y las direcciones.
  void TestTemplates() {
    EXPECT_TRUE(Has(Broken(DERIVED_A, [](Json &rig) { rig["template"] = "arm"; }), "unknown-template", "template", "does not publish"));
    EXPECT_TRUE(Has(Broken(DERIVED_A, [](Json &rig) { rig["scale"] = 2; }), "incompatible-template", "scale", "the rig has scale 2 and its template 'leg' has 1"));
    EXPECT_TRUE(Has(Broken(DERIVED_A, [](Json &rig) { rig["revision"] = 2; }), "incompatible-template", "revision"));
    EXPECT_TRUE(Has(Broken(DERIVED_A, [](Json &rig) { rig["canvas"] = Point(96, 84); }), "incompatible-template", "canvas", "[96, 84]"));
    EXPECT_TRUE(Has(Broken(DERIVED_A, [](Json &rig) { rig["root"] = Point(32, 63); }), "incompatible-template", "root"));
    EXPECT_TRUE(Has(Broken(DERIVED_A, [](Json &rig) { rig["projection"] = "topdown"; }), "incompatible-template", "projection"));
    EXPECT_TRUE(Has(Broken(DERIVED_A, [](Json &rig) { rig["sockets"][3]["parent"] = "pelvis"; }), "incompatible-template", "sockets",
                    "the parent of 'knee' is 'pelvis' here and 'hip' in the template 'leg'"));
    // Un socket de más o de menos tampoco: el árbol es el de la plantilla.
    EXPECT_TRUE(Has(Broken(DERIVED_A, [](Json &rig) {
      Json toe = Json::object();
      toe["socketId"] = "toe";
      toe["parent"] = "foot";
      rig["sockets"].push_back(toe);
      for (auto &action : rig["poses"].items()) {
        for (auto &view : action.value().items()) {
          for (Json &frame : view.value()) {
            frame["toe"] = Point(34, 57);
          }
        }
      }
    }), "incompatible-template", "sockets", "the socket 'toe' is not in the template 'leg'"));
    // El archivo de la plantilla: su ID es templateId, no deriva de otra y sus orígenes llevan huella.
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &rig) { rig["template"] = "leg"; }), "unknown-field", "template"));
    const CharacterProblems renamed = Broken(TEMPLATE, [](Json &rig) {
      rig["rigId"] = rig["templateId"];
      rig.erase("templateId");
    });
    EXPECT_TRUE(Has(renamed, "unknown-field", "rigId") && Has(renamed, "missing-field", "templateId"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &rig) { rig["sources"][0]["sha256"] = "ABC"; }), "invalid-hash", "sources[0].sha256"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &rig) { rig["sources"][0]["path"] = ""; }), "invalid-path", "sources[0].path"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &rig) { rig["sources"][0]["size"] = 3; }), "unknown-field", "sources[0].size"));
    EXPECT_TRUE(Has(Broken(TEMPLATE, [](Json &rig) { rig["sources"] = "leg.png"; }), "invalid-type", "sources"));
    // En el manifiesto: una lista de rutas, sin IDs repetidos ni archivos que falten.
    EXPECT_TRUE(Has(Broken(MANIFEST, [](Json &manifest) { manifest["rigTemplates"].push_back("rigs/missing.json"); }), "missing-file", "", "exact name"));
    EXPECT_TRUE(Has(Broken(MANIFEST, [](Json &manifest) { manifest["rigTemplates"] = "rigs/leg.template.json"; }), "invalid-type", "rigTemplates"));
    {
      Content content("ae_characters_rigs_twice");
      fs::copy_file(content.workspace.Content() / TEMPLATE, content.workspace.Content() / FOLDER / "rigs/leg.copy.json");
      content.Edit(MANIFEST, [](Json &manifest) { manifest["rigTemplates"].push_back("rigs/leg.copy.json"); });
      CharacterProblems problems;
      EXPECT_TRUE(!content.Load(problems) && Has(problems, "duplicate-id", "templateId", "two rig templates use the same ID"));
    }
    // Sin la lista, como los catálogos de 5A a 5C: nada cambia.
    EXPECT_TRUE(Good(MANIFEST, [](Json &manifest) {
      manifest.erase("rigTemplates");
      manifest["rigs2d"] = Json::array({"rigs/leg.v1.json"});
      manifest["definitions"] = Json::array({"definitions/stander.json", "definitions/sitter.json"});
    }));
  }

  // Los catálogos de prueba de 5A se leen igual, sin límites ni plantillas.
  void TestCompatibility() {
    TestSupport::TempWorkspace workspace("ae_characters_rigs_compat");
    for (const char *root : {"A", "Common"}) {
      fs::copy(FIXTURES / root, workspace.Content(), fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    }
    CharacterProblems problems;
    const auto catalog = CharacterCatalog2D::Load(workspace.Content(), A, problems);
    Print(problems);
    EXPECT_TRUE(catalog && problems.empty() && catalog->RigTemplates().empty() && !catalog->Rigs().empty());
    EXPECT_TRUE(catalog && std::ranges::all_of(catalog->Rigs(), [](const CharacterRig2D &rig) { return rig.joints.empty() && rig.templateId.empty(); }));
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  TestBend();
  TestLoad();
  TestJointLimits();
  TestUnions();
  TestTemplates();
  TestCompatibility();
  return TestSupport::Result();
}
