#include "Graphics/Characters/CharacterAppearance.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

// Otra representación reabre la apariencia solo con JSON.
namespace {
  namespace fs = std::filesystem;
  using Json = nlohmann::json;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // catálogos de prueba con forma de Content/
  const std::string MANIFEST_100 = "Characters/FixtureA/1.0.0/catalog.json";
  const std::string MANIFEST_101 = "Characters/FixtureA/1.0.1/catalog.json"; // revisión compatible con regiones movidas

  void Print(const CharacterProblems &problems) {
    for (const CharacterProblem &problem : problems) {
      std::fprintf(stderr, "  %s\n", DescribeCharacterProblem(problem).c_str());
    }
  }

  // Lee un archivo entero, vacío si falla.
  std::string ReadText(const fs::path &file) {
    std::ifstream stream(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
  }

  Json ReadJson(const fs::path &file) { return Json::parse(ReadText(file), nullptr, false); }

  // Lee solo la parte lógica de las piezas.
  std::vector<CharacterPart> ReadParts(const fs::path &folder, const Json &manifest, CharacterProblems &problems) {
    std::vector<CharacterPart> parts;
    for (const Json &path : manifest.value("parts", Json::array())) {
      if (std::optional<CharacterPart> part = ReadCharacterPart(ReadJson(folder / path.get<std::string>()), path.get<std::string>(), problems)) {
        parts.push_back(std::move(*part));
      }
    }
    return parts;
  }

  // Lee el modelo lógico de un catálogo de prueba.
  std::optional<CharacterModel> ReadModel(const fs::path &content, const std::string &manifest, CharacterProblems &problems) {
    const Json catalog = ReadJson(content / manifest);
    if (!catalog.is_object()) {
      return std::nullopt;
    }
    const fs::path folder = (content / manifest).parent_path();
    std::vector<CharacterDefinition> definitions;
    for (const Json &path : catalog.value("definitions", Json::array())) {
      if (std::optional<CharacterDefinition> definition = ReadCharacterDefinition(ReadJson(folder / path.get<std::string>()), path.get<std::string>(), problems)) {
        definitions.push_back(std::move(*definition));
      }
    }
    std::vector<CharacterPart> parts = ReadParts(folder, catalog, problems);
    for (const Json &item : catalog.value("imports", Json::array())) {
      const std::string alias = item.at("alias").get<std::string>(), imported = item.at("manifest").get<std::string>();
      const std::vector<CharacterPart> available = ReadParts((content / imported).parent_path(), ReadJson(content / imported), problems);
      for (const Json &exported : item.at("exports")) {
        for (CharacterPart part : available) {
          if (part.id != exported.get<std::string>()) {
            continue;
          }
          part.id = alias + ":" + part.id; // la pieza importada lleva el alias, como al cargar
          for (std::string &excluded : part.excludes) {
            excluded = alias + ":" + excluded;
          }
          parts.push_back(std::move(part));
        }
      }
    }
    return CharacterModel::Create(catalog.at("catalogId").get<std::string>(), catalog.at("catalogVersion").get<std::string>(), std::move(definitions), std::move(parts),
                                  problems);
  }

  // Lo que el juego guarda aparte de la apariencia.
  struct GameActor {
    int id = 0;
    std::vector<std::string> inventory;
    std::set<std::string> authorized;
    std::string action;
    std::uint64_t tick = 0;

    bool operator==(const GameActor &) const = default;
  };

  // Datos lógicos de un slot en la pose.
  struct PosedSlot {
    std::string slot;
    std::string part;
    std::string variant;
    std::map<std::string, std::string> colors;
    std::string action;
    std::uint64_t frame = 0;

    bool operator==(const PosedSlot &) const = default;
  };

  // Pose simulada que solo lee.
  class PoseBackend {
  public:
    explicit PoseBackend(std::map<std::string, std::uint64_t> frames) : frames_(std::move(frames)) {}

    std::vector<PosedSlot> Pose(const std::vector<CharacterResolvedSlot> &selection, const std::string &action, std::uint64_t tick) const {
      const auto found = frames_.find(action);
      const std::uint64_t frames = found == frames_.end() ? 1 : found->second; // sin animación queda en el primer cuadro
      std::vector<PosedSlot> posed;
      for (const CharacterResolvedSlot &slot : selection) {
        if (!slot.selection->visible) {
          continue;
        }
        PosedSlot item{slot.slot->id, slot.part->id, slot.selection->variant, {}, action, tick % frames};
        for (const auto &[channel, color] : slot.selection->colors) {
          item.colors[channel] = color.ToString();
        }
        posed.push_back(std::move(item));
      }
      return posed;
    }

  private:
    std::map<std::string, std::uint64_t> frames_; // cuántos cuadros tiene cada acción en esta representación
  };

  // Todas las claves de un JSON, a cualquier profundidad.
  void CollectKeys(const Json &json, std::set<std::string> &keys) {
    if (json.is_object()) {
      for (const auto &item : json.items()) {
        keys.insert(item.key());
        CollectKeys(item.value(), keys);
      }
    } else if (json.is_array()) {
      for (const Json &value : json) {
        CollectKeys(value, keys);
      }
    }
  }

  // Apariencia completa del colono para la prueba.
  std::optional<CharacterAppearance> Settler(const CharacterModel &model, CharacterProblems &problems) {
    std::optional<CharacterAppearance> appearance = model.DefaultAppearance("settler", problems);
    const CharacterDefinition *definition = model.FindDefinition("settler");
    if (!appearance || !definition) {
      return std::nullopt;
    }
    for (const CharacterSlot &slot : definition->slots) {
      const CharacterPart *part = slot.accepts.empty() ? nullptr : model.FindPart(slot.accepts.front());
      if (appearance->slots.contains(slot.id) || !part || part->variants.empty()) {
        continue;
      }
      CharacterAppearance tried = *appearance;
      tried.slots[slot.id] = CharacterSelection{part->id, part->variants.front(), {}, true};
      CharacterProblems ignored;
      if (std::optional<CharacterAppearance> valid = model.Validate(tried, ignored)) {
        appearance = std::move(valid); // un slot excluido por otro queda vacío
      }
    }
    std::uint8_t shade = 40;
    for (auto &[slot, selection] : appearance->slots) {
      for (auto &[channel, color] : selection.colors) {
        color = CharacterColor{shade, static_cast<std::uint8_t>(shade + 60), static_cast<std::uint8_t>(shade + 120), 255};
        shade = static_cast<std::uint8_t>(shade + 30);
      }
      const CharacterPart *part = model.FindPart(selection.part);
      selection.visible = !(slot == "tool.right" && part && part->visibilityEditable); // la linterna, guardada pero sin dibujar
    }
    return model.Validate(*appearance, problems);
  }

  // Se guarda y reabre solo con datos lógicos.
  void TestReopen(const fs::path &content, const fs::path &folder) {
    CharacterProblems problems;
    const std::optional<CharacterModel> model = ReadModel(content, MANIFEST_100, problems);
    const std::optional<CharacterAppearance> settler = model ? Settler(*model, problems) : std::nullopt;
    Print(problems);
    EXPECT_TRUE(model && settler && problems.empty());
    if (!model || !settler) {
      return;
    }
    EXPECT_TRUE(settler->slots.size() >= 3 && settler->slots.contains("tool.right") && !settler->slots.at("tool.right").visible);
    const fs::path file = folder / "settler.json";
    fs::create_directories(folder);
    std::ofstream(file, std::ios::binary) << settler->ToText();
    const std::string text = ReadText(file);
    const Json json = Json::parse(text, nullptr, false);
    std::optional<CharacterAppearance> reopened = CharacterAppearance::FromJson(json, "settler.json", problems);
    reopened = reopened ? model->Validate(*reopened, problems) : std::nullopt;
    Print(problems);
    EXPECT_TRUE(reopened && *reopened == *settler && reopened->ToText() == text && problems.empty());
    std::vector<std::string> fields;
    for (const auto &item : json.items()) {
      fields.push_back(item.key());
    }
    EXPECT_TRUE(fields == (std::vector<std::string>{"catalogId", "catalogVersion", "definitionId", "schemaVersion", "slots"}));
    EXPECT_TRUE(json.value("schemaVersion", 0) == 1 && json.value("catalogId", "") == "fixture-a" && json.value("catalogVersion", "") == "1.0.0" &&
                json.value("definitionId", "") == "settler");
    for (const auto &slot : json.at("slots").items()) {
      std::vector<std::string> keys;
      for (const auto &item : slot.value().items()) {
        keys.push_back(item.key());
      }
      EXPECT_TRUE(keys == (std::vector<std::string>{"colors", "partId", "variantId", "visible"}));
    }
    // Solo se admiten las claves lógicas.
    std::set<std::string> allowed{"schemaVersion", "catalogId", "catalogVersion", "definitionId", "slots", "colors", "partId", "variantId", "visible"};
    for (const CharacterSlot &slot : model->FindDefinition("settler")->slots) {
      allowed.insert(slot.id);
    }
    for (const CharacterPart &part : model->Parts()) {
      allowed.insert(part.channels.begin(), part.channels.end());
    }
    std::set<std::string> keys;
    CollectKeys(json, keys);
    bool known = true;
    for (const std::string &key : keys) {
      if (!allowed.contains(key)) {
        std::fprintf(stderr, "  the appearance file has the key '%s'\n", key.c_str());
        known = false;
      }
    }
    EXPECT_TRUE(known);
    EXPECT_TRUE(text.find(".png") == std::string::npos && text.find("FixtureA/") == std::string::npos && text.find("rect") == std::string::npos &&
                text.find("lantern.") == std::string::npos);
  }

  // La pose simulada no cambia nada del actor.
  void TestPose(const fs::path &content) {
    CharacterProblems problems;
    const std::optional<CharacterModel> model = ReadModel(content, MANIFEST_100, problems);
    const std::optional<CharacterAppearance> settler = model ? Settler(*model, problems) : std::nullopt;
    if (!model || !settler) {
      EXPECT_TRUE(false);
      return;
    }
    GameActor actor{17, {"linen01", "lantern01", "short02"}, {"lantern01"}, "walk", 1200};
    const GameActor before = actor;
    const CharacterAppearance kept = *settler;
    const PoseBackend backend({{"idle", 2}, {"walk", 8}, {"attack", 4}});
    const std::vector<CharacterResolvedSlot> selection = model->Resolve(*settler);
    bool everyFrame = true, sameSlots = true;
    std::set<std::uint64_t> frames;
    for (std::uint64_t step = 0; step < 600; ++step) {
      const std::vector<PosedSlot> posed = backend.Pose(selection, actor.action, actor.tick + step);
      everyFrame = everyFrame && !posed.empty() && posed.front().frame == (actor.tick + step) % 8 && posed.front().action == "walk";
      sameSlots = sameSlots && posed.size() == settler->slots.size() - 1; // la linterna oculta no se pinta
      frames.insert(posed.empty() ? 99 : posed.front().frame);
    }
    EXPECT_TRUE(everyFrame && sameSlots && frames.size() == 8);
    EXPECT_TRUE(actor == before && *settler == kept);
    // Otra acción cambia el cuadro, no la apariencia.
    const std::vector<PosedSlot> attack = backend.Pose(selection, "attack", 1201), walk = backend.Pose(selection, "walk", 1201);
    EXPECT_TRUE(!attack.empty() && !walk.empty() && attack.front().frame == 1 && walk.front().frame == 1 && attack.size() == walk.size());
    bool sameChoice = attack.size() == walk.size();
    for (std::size_t index = 0; sameChoice && index < attack.size(); ++index) {
      sameChoice = attack[index].part == walk[index].part && attack[index].variant == walk[index].variant && attack[index].colors == walk[index].colors;
    }
    EXPECT_TRUE(sameChoice);
    // Ocultar una pieza no la quita.
    EXPECT_TRUE(settler->slots.contains("tool.right") && std::ranges::find(actor.inventory, "lantern01") != actor.inventory.end() && actor.authorized.contains("lantern01"));
  }

  // Una revisión compatible solo cambia la versión.
  void TestCompatibleRevision(const fs::path &content) {
    // Cambian las regiones, no los datos lógicos.
    const Json old = ReadJson(content / "Characters/FixtureA/1.0.0/parts/lantern01.json"), moved = ReadJson(content / "Characters/FixtureA/1.0.1/parts/lantern01.json");
    EXPECT_TRUE(old.is_object() && moved.is_object() && old.at("representations") != moved.at("representations"));
    CharacterProblems problems;
    const std::optional<CharacterPart> before = ReadCharacterPart(old, "lantern01.json", problems), after = ReadCharacterPart(moved, "lantern01.json", problems);
    EXPECT_TRUE(before && after && before->id == after->id && before->variants == after->variants && before->channels == after->channels &&
                before->representations == after->representations);
    const std::optional<CharacterModel> source = ReadModel(content, MANIFEST_100, problems);
    const std::optional<CharacterModel> revision = ReadModel(content, MANIFEST_101, problems);
    const std::optional<CharacterAppearance> settler = source ? Settler(*source, problems) : std::nullopt;
    const std::optional<CharacterMigrationStep> step =
        ReadCharacterMigration(ReadJson(content / "Characters/FixtureA/1.0.1/migrations/1.0.0-1.0.1.json"), "1.0.0-1.0.1.json", problems);
    Print(problems);
    EXPECT_TRUE(source && revision && settler && step && problems.empty());
    if (!source || !revision || !settler || !step) {
      return;
    }
    CharacterMigrationReport report;
    const std::optional<CharacterAppearance> migrated = MigrateCharacterAppearance(*settler, {*step}, *revision, report, problems);
    CharacterAppearance expected = *settler;
    expected.catalogVersion = "1.0.1";
    EXPECT_TRUE(migrated && *migrated == expected && problems.empty());
    EXPECT_TRUE(report.changes.size() == 1 && report.changes.front().kind == "version" && report.changes.front().before == "1.0.0" && report.changes.front().after == "1.0.1");
    if (!migrated) {
      return;
    }
    // Sin migración la apariencia de 1.0.0 no vale.
    CharacterProblems refused;
    EXPECT_FALSE(revision->Validate(*settler, refused).has_value());
    const PoseBackend backend({{"walk", 8}});
    for (const std::uint64_t tick : {0ull, 3ull, 1200ull}) {
      EXPECT_TRUE(backend.Pose(source->Resolve(*settler), "walk", tick) == backend.Pose(revision->Resolve(*migrated), "walk", tick));
    }
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_characters_representation");
  const fs::path content = workspace.Content();
  for (const char *catalog : {"A", "Common"}) {
    fs::copy(FIXTURES / catalog, content, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  }
  TestReopen(content, workspace.Root() / "appearances");
  TestPose(content);
  TestCompatibleRevision(content);
  return TestSupport::Result();
}
