// Equipamiento (5C.4, FAB-10): la linterna de 04 §4 montada desde CharacterLab, equipo a mitad de Attack, y arma, escudo, armadura y casco.
#include "CharacterLab/Appearance.h"
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/Inspection.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/Sha256.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using OrderedJson = nlohmann::ordered_json;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // Tests/Fixtures/Characters: A, B y Common, cada uno con la forma de Content/

  bool Near(sf::Vector2f a, sf::Vector2f b, float tolerance = 1.f) { return std::abs(a.x - b.x) <= tolerance && std::abs(a.y - b.y) <= tolerance; }

  void Print(const CharacterProblems &problems, const char *where) {
    for (const CharacterProblem &problem : problems) {
      std::fprintf(stderr, "%s: %s\n", where, DescribeCharacterProblem(problem).c_str());
    }
  }

  const SocketSpot *SocketOf(const Inspection &inspection, const std::string &socket) {
    const auto found = std::ranges::find_if(inspection.sockets, [&](const SocketSpot &spot) { return spot.socket == socket; });
    return found != inspection.sockets.end() ? &*found : nullptr;
  }

  const FragmentSpot *FragmentOf(const Inspection &inspection, const std::string &part) {
    const auto found = std::ranges::find_if(inspection.fragments, [&](const FragmentSpot &spot) { return spot.part == part; });
    return found != inspection.fragments.end() ? &*found : nullptr;
  }

  // Las piezas de cada fragmento, de atrás adelante.
  std::vector<std::string> Order(const Inspection &inspection) {
    std::vector<std::string> parts;
    for (const FragmentSpot &spot : inspection.fragments) {
      parts.push_back(spot.part);
    }
    return parts;
  }

  // Una pieza de la armería: un fragmento con la misma región en cada vista dibujada; vistas con «W» llevan su propio arte en W.
  OrderedJson ArmoryPart(const std::string &id, const std::string &slot, const std::string &layer, const std::string &socket, const std::vector<int> &rect,
                         const std::vector<int> &pivot, const std::vector<std::string> &views, bool mirror, const std::vector<std::string> &hides) {
    OrderedJson regions = OrderedJson::object();
    OrderedJson byView = OrderedJson::object();
    for (const std::string &view : views) {
      std::string region = id + "." + view;
      std::ranges::transform(region, region.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); }); // los IDs, en minúsculas
      std::vector<int> own = rect;
      if (view == "W") {
        own[0] += 4; // el arte propio de W, al lado del de las demás vistas
      }
      regions[region] = OrderedJson{{"page", "armory"}, {"rect", own}, {"pivot", pivot}};
      byView[view] = OrderedJson::array({region});
    }
    const OrderedJson fragment{{"fragmentId", id}, {"layer", layer}, {"socket", socket}, {"poses", OrderedJson{{"idle", byView}}}};
    OrderedJson art{{"mirror", mirror}, {"hides", hides}, {"regions", regions}, {"fragments", OrderedJson::array({fragment})}};
    return OrderedJson{{"partId", id},
                       {"slot", slot},
                       {"families", OrderedJson::array({"knights"})},
                       {"variants", OrderedJson::array({"standard"})},
                       {"channels", OrderedJson::array()},
                       {"visibilityEditable", true},
                       {"representations", OrderedJson{{"2d", art}}}};
  }

  // El catálogo armory@1.0.0: un rig de caballero con escudo, torso, armadura, pelo, casco y arma por capas, y su definición.
  void WriteArmory(const fs::path &content) {
    Bitmap page(64, 32);
    const auto fill = [&](int x, int y, int w, int h, Rgba color) {
      for (int py = y; py < y + h; ++py) {
        for (int px = x; px < x + w; ++px) {
          page.Set(px, py, color);
        }
      }
    };
    fill(0, 0, 8, 12, Rgba{90, 90, 90, 255}); // plain
    fill(8, 0, 8, 12, Rgba{170, 170, 180, 255}); // mail
    fill(16, 0, 6, 4, Rgba{120, 70, 30, 255}); // locks
    fill(22, 0, 8, 6, Rgba{140, 150, 160, 255}); // helm
    fill(30, 0, 4, 12, Rgba{240, 240, 240, 255}); // sword
    fill(34, 0, 4, 12, Rgba{220, 220, 200, 255}); // sword, su propio arte en W
    fill(38, 0, 6, 8, Rgba{200, 40, 40, 255}); // buckler
    const std::string png = PngBytes(page).value_or("");
    const fs::path folder = content / "Characters" / "Armory" / "1.0.0";
    RootFixture::Write(content / "Textures" / "Armory" / "1.0.0" / "armory.png", png);
    RootFixture::Write(folder / "rigs" / "knight.v1.json", R"({"rigId": "knight.v1", "revision": 1, "projection": "topdown", "scale": 1, "canvas": [32, 48],
  "root": [16, 46], "directions": 4, "hysteresis": 0,
  "sockets": [{"socketId": "body"}, {"socketId": "head", "parent": "body"}, {"socketId": "hand.right", "parent": "body"}, {"socketId": "hand.left", "parent": "body"}],
  "layers": ["shield", "torso", "armor", "hair", "helmet", "weapon"],
  "order": {"S": ["shield", "torso", "armor", "hair", "helmet", "weapon"], "E": ["shield", "torso", "armor", "hair", "helmet", "weapon"],
            "N": ["weapon", "torso", "armor", "hair", "helmet", "shield"]},
  "actions": {"idle": "idle"},
  "poses": {"idle": {
    "S": [{"body": [16, 40], "head": [16, 20], "hand.right": [10, 36], "hand.left": [22, 36]}],
    "E": [{"body": [16, 40], "head": [17, 20], "hand.right": [22, 34], "hand.left": [12, 35]}],
    "N": [{"body": [16, 40], "head": [16, 20], "hand.right": [22, 36], "hand.left": [10, 36]}]}},
  "fallbacks": [{"view": "W", "from": "E", "operation": "mirror"}]}
)");
    RootFixture::Write(folder / "clips" / "idle.json", R"({"clipId": "idle", "frames": 1, "fps": 1, "mode": "loop", "mirror": true, "entryMarks": [], "marks": []}
)");
    OrderedJson files = OrderedJson::array();
    const auto add = [&](const OrderedJson &part) {
      const std::string id = part["partId"].get<std::string>();
      RootFixture::Write(folder / "parts" / (id + ".json"), part.dump(2) + "\n");
      files.push_back("parts/" + id + ".json");
    };
    add(ArmoryPart("plain", "torso", "torso", "body", {0, 0, 8, 12}, {4, 11}, {"S", "E", "N"}, true, {}));
    add(ArmoryPart("mail", "armor", "armor", "body", {8, 0, 8, 12}, {4, 11}, {"S", "E", "N"}, true, {}));
    add(ArmoryPart("locks", "hair", "hair", "head", {16, 0, 6, 4}, {3, 3}, {"S", "E", "N"}, true, {}));
    add(ArmoryPart("helm", "head", "helmet", "head", {22, 0, 8, 6}, {4, 5}, {"S", "E", "N"}, true, {"hair"}));
    add(ArmoryPart("sword", "hand.right", "weapon", "hand.right", {30, 0, 4, 12}, {2, 10}, {"S", "E", "N", "W"}, false, {}));
    add(ArmoryPart("buckler", "hand.left", "shield", "hand.left", {38, 0, 6, 8}, {3, 4}, {"S", "E", "N"}, true, {}));
    RootFixture::Write(folder / "definitions" / "knight.json", R"({"definitionId": "knight", "familyId": "knights", "slots": [
  {"slot": "torso", "required": true, "fallback": "plain", "accepts": ["plain"]},
  {"slot": "armor", "accepts": ["mail"]}, {"slot": "hair", "accepts": ["locks"]}, {"slot": "head", "accepts": ["helm"]},
  {"slot": "hand.right", "accepts": ["sword"]}, {"slot": "hand.left", "accepts": ["buckler"]}], "representations": {"2d": "knight.v1"}}
)");
    const OrderedJson manifest{{"schemaVersion", 1},
                               {"catalogId", "armory"},
                               {"catalogVersion", "1.0.0"},
                               {"shared", false},
                               {"imports", OrderedJson::array()},
                               {"definitions", {"definitions/knight.json"}},
                               {"parts", files},
                               {"rigs2d", {"rigs/knight.v1.json"}},
                               {"clips2d", {"clips/idle.json"}},
                               {"pages", OrderedJson::array({OrderedJson{{"pageId", "armory"}, {"texture", "Armory/1.0.0/armory.png"}, {"width", 64}, {"height", 32},
                                                                         {"sha256", Sha256Hex(png)}}})},
                               {"migrations", OrderedJson::array()}};
    RootFixture::Write(folder / "catalog.json", manifest.dump(2) + "\n");
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_characterlab_equipment");
  const fs::path content = workspace.Root() / "Content";
  for (const char *part : {"A", "Common"}) {
    fs::copy(FIXTURES / part, content, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  }
  WriteArmory(content);
  CharacterProblems problems;
  const std::shared_ptr<const CharacterCatalog2D> fixture =
      CharacterCatalog2D::Load(content, {"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"}, problems);
  Print(problems, "fixture-a");
  EXPECT_TRUE(fixture != nullptr);
  if (!fixture) {
    return TestSupport::Result();
  }
  const CharacterRig2D &small = *fixture->FindRig("small.v1");

  // 1. El ejemplo de taller de 04 §4, montado con el borrador del panel Personaje: settler con linen01 azul, short02 castaño y lantern01.
  std::optional<AppearanceDraft> settler = AppearanceDraft::Start(fixture, "settler", problems);
  EXPECT_TRUE(settler.has_value());
  if (!settler) {
    return TestSupport::Result();
  }
  settler->SetPart("hair", "short02");
  settler->SetPart("tool.right", "lantern01");
  settler->SetColor("torso", "cloth", CharacterColor{40, 70, 200, 255});
  settler->SetColor("hair", "hair", CharacterColor{110, 70, 40, 255});
  EXPECT_TRUE(settler->Apply(problems));
  Print(problems, "settler");
  AnimationManager animations;
  CharacterSprite2D actor(fixture, "settler", animations, 1);
  actor.SetFeet(sf::Vector2f(31.f, 17.f)); // donde lo dejaría una escena: el inspector traslada lo dibujado a los pies pedidos
  EXPECT_TRUE(actor.ApplyAppearance(settler->Applied(), problems) && actor.SetAction("walk"));
  actor.SetView(CharacterView::E);
  animations.AdvanceGroup(1, 2.5f / 8.f); // walk a 8 cuadros por segundo: el cuadro 2
  EXPECT_TRUE(actor.Frame() == 2);
  // Con los pies en (200,150): el agarre en (207,129) y la esquina de la linterna en (204,127), la cuenta pies + socket − raíz − pivote.
  const Inspection east = Inspect(actor, small, sf::Vector2f(200.f, 150.f));
  const SocketSpot *grip = SocketOf(east, "hand.right");
  const FragmentSpot *lantern = FragmentOf(east, "lantern01");
  EXPECT_TRUE(grip != nullptr && Near(grip->position, sf::Vector2f(207.f, 129.f), 0.f));
  EXPECT_TRUE(lantern != nullptr && Near(lantern->corner, sf::Vector2f(204.f, 127.f), 0.f) && !lantern->flipped);
  EXPECT_TRUE(lantern != nullptr && lantern->rect == (CharacterRect{64, 32, 12, 16}) && lantern->layer == "tool.right");
  EXPECT_TRUE(east.source && east.source->Authored() && !Order(east).empty() && Order(east).back() == "lantern01"); // delante en E
  // En cada vista la linterna cuelga de la mano (agarre − pivote, a un píxel); en W, con su dibujo, sin reflejar y detrás del torso reflejado.
  for (const CharacterView view : small.Outputs()) {
    actor.SetView(view);
    const Inspection seen = Inspect(actor, small, sf::Vector2f(200.f, 150.f));
    const SocketSpot *hand = SocketOf(seen, "hand.right");
    const FragmentSpot *light = FragmentOf(seen, "lantern01");
    const bool hangs = hand != nullptr && light != nullptr && !light->flipped && Near(light->corner, hand->position - sf::Vector2f(3.f, 2.f));
    if (!hangs) {
      std::fprintf(stderr, "vista %s: la linterna no cuelga del agarre\n", std::string(CharacterViewName(view)).c_str());
    }
    EXPECT_TRUE(hangs);
    if (view == CharacterView::W) {
      const FragmentSpot *torso = FragmentOf(seen, "linen01");
      EXPECT_TRUE(seen.source && seen.source->mirror && seen.source->from == CharacterView::E && torso != nullptr && torso->flipped);
      EXPECT_TRUE(Order(seen).front() == "lantern01" && light != nullptr && light->rect == (CharacterRect{32, 0, 12, 16})); // detrás y con su arte de W
    }
  }

  // 2. Cambiar de equipo a mitad de Attack conserva el cuadro, la mano y las marcas: quitar la linterna y volver a ponerla no repite el golpe.
  actor.SetView(CharacterView::E);
  EXPECT_TRUE(actor.SetAction("attack"));
  (void)actor.TakeMarks();
  animations.AdvanceGroup(1, 2.5f / 8.f);
  const std::vector<CharacterMarkEvent> marks = actor.TakeMarks();
  EXPECT_TRUE(actor.Frame() == 2 && std::ranges::count_if(marks, [](const CharacterMarkEvent &mark) { return mark.mark == "hit"; }) == 1);
  const std::optional<sf::Vector2f> handBefore = actor.Socket("hand.right");
  settler->SetPart("tool.right", "");
  EXPECT_TRUE(settler->Apply(problems) && actor.ApplyAppearance(settler->Applied(), problems));
  EXPECT_TRUE(actor.Frame() == 2 && actor.Socket("hand.right") == handBefore && !FragmentOf(Inspect(actor, small, {200.f, 150.f}), "lantern01"));
  settler->SetPart("tool.right", "lantern01");
  EXPECT_TRUE(settler->Apply(problems) && actor.ApplyAppearance(settler->Applied(), problems));
  EXPECT_TRUE(actor.Frame() == 2 && actor.Socket("hand.right") == handBefore && actor.TakeMarks().empty());

  // 3. La armería (FAB-10): arma, escudo, armadura y casco en sus sockets, con el orden de cada vista y las prioridades de ocultación.
  const std::shared_ptr<const CharacterCatalog2D> armory = CharacterCatalog2D::Load(content, {"armory", "1.0.0", "Characters/Armory/1.0.0/catalog.json"}, problems);
  Print(problems, "armory");
  EXPECT_TRUE(armory != nullptr);
  if (!armory) {
    return TestSupport::Result();
  }
  const CharacterRig2D &knightRig = *armory->FindRig("knight.v1");
  std::optional<AppearanceDraft> knight = AppearanceDraft::Start(armory, "knight", problems);
  EXPECT_TRUE(knight.has_value());
  if (!knight) {
    return TestSupport::Result();
  }
  knight->SetPart("armor", "mail");
  knight->SetPart("hair", "locks");
  knight->SetPart("head", "helm");
  knight->SetPart("hand.right", "sword");
  knight->SetPart("hand.left", "buckler");
  EXPECT_TRUE(knight->Apply(problems));
  Print(problems, "knight");
  CharacterSprite2D guard(armory, "knight", animations, 2);
  EXPECT_TRUE(guard.ApplyAppearance(knight->Applied(), problems) && guard.SetAction("idle"));
  // En S, de atrás adelante: escudo, torso, armadura, casco y arma; el casco tapa el pelo.
  guard.SetView(CharacterView::S);
  EXPECT_TRUE(Order(Inspect(guard, knightRig, {100.f, 100.f})) == (std::vector<std::string>{"buckler", "plain", "mail", "helm", "sword"}));
  // De espaldas, el arma queda detrás y el escudo delante.
  guard.SetView(CharacterView::N);
  EXPECT_TRUE(Order(Inspect(guard, knightRig, {100.f, 100.f})) == (std::vector<std::string>{"sword", "plain", "mail", "helm", "buckler"}));
  // Con el casco oculto, el pelo vuelve a verse en su capa.
  knight->SetVisible("head", false);
  EXPECT_TRUE(knight->Apply(problems) && guard.ApplyAppearance(knight->Applied(), problems));
  guard.SetView(CharacterView::S);
  EXPECT_TRUE(Order(Inspect(guard, knightRig, {100.f, 100.f})) == (std::vector<std::string>{"buckler", "plain", "mail", "locks", "sword"}));
  // En W, espejo de E: el cuerpo y el escudo se reflejan; el arma, unilateral, usa su propio dibujo de W sin reflejar, colgada de la mano.
  guard.SetView(CharacterView::W);
  const Inspection west = Inspect(guard, knightRig, {100.f, 100.f});
  const FragmentSpot *sword = FragmentOf(west, "sword");
  const FragmentSpot *buckler = FragmentOf(west, "buckler");
  const SocketSpot *swordHand = SocketOf(west, "hand.right");
  EXPECT_TRUE(west.source && west.source->mirror && sword != nullptr && !sword->flipped && sword->rect == (CharacterRect{34, 0, 4, 12}));
  EXPECT_TRUE(buckler != nullptr && buckler->flipped && FragmentOf(west, "plain") != nullptr && FragmentOf(west, "plain")->flipped);
  EXPECT_TRUE(sword != nullptr && swordHand != nullptr && Near(sword->corner, swordHand->position - sf::Vector2f(2.f, 10.f), 0.f));
  // La cobertura de lo aplicado lo dice vista a vista: W sale del espejo de E con el arma de W.
  std::vector<std::string> coverageProblems;
  const std::vector<CoverageRow> rows = Coverage(*armory, knight->Applied(), coverageProblems);
  EXPECT_TRUE(coverageProblems.empty() && rows.size() == 1 && rows[0].cells.size() == 4);
  return TestSupport::Result();
}
