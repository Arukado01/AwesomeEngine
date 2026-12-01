#include "Graphics/Characters/CharacterAppearance.h"
#include "Managers/SaveManager.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

// Núcleo lógico del Character System (5A.1): sin ventana, sin SFML y sin renderer (REP-01).
namespace {
  using Json = nlohmann::json;

  // La definición del ejemplo de taller de 04 §3.2 y §4, con dos slots más para probar exclusiones y visibilidad.
  const char *const SETTLER = R"({
    "definitionId": "settler",
    "familyId": "human.small",
    "slots": [
      {"slot": "torso", "required": true, "fallback": "linen01", "accepts": ["linen01", "wool03"]},
      {"slot": "hair", "accepts": ["short02"]},
      {"slot": "head", "accepts": ["hood01"]},
      {"slot": "tool.right", "accepts": ["lantern01"]}
    ],
    "representations": {"2d": "small.v1", "3d": "small.mesh"}
  })";

  const char *const PARTS[] = {
      R"({"partId": "linen01", "slot": "torso", "families": ["human.small"], "variants": ["standard"], "channels": ["cloth"],
          "visibilityEditable": true, "representations": {"2d": {}, "3d": {}}})",
      R"({"partId": "wool03", "slot": "torso", "families": ["human.small"], "variants": ["standard", "patched"], "channels": ["cloth"],
          "representations": {"2d": {}, "3d": {}}})",
      R"({"partId": "short02", "slot": "hair", "families": ["human.small"], "variants": ["standard"], "channels": ["hair"],
          "visibilityEditable": true, "representations": {"2d": {}, "3d": {}}})",
      R"({"partId": "hood01", "slot": "head", "families": ["human.small"], "variants": ["standard"], "excludes": ["short02"],
          "visibilityEditable": true, "representations": {"2d": {}, "3d": {}}})",
      R"({"partId": "lantern01", "slot": "tool.right", "families": ["human.small"], "variants": ["standard"],
          "visibilityEditable": true, "representations": {"2d": {}}})",
  };

  // El documento de apariencia del ejemplo de 04 §3.2, byte a byte.
  const char *const EXAMPLE = R"({
    "schemaVersion": 1,
    "catalogId": "characterlab",
    "catalogVersion": "1.0.0",
    "definitionId": "settler",
    "slots": {
      "torso": {"partId":"linen01","variantId":"standard","colors":{"cloth":"#3366CCFF"},"visible":true},
      "hair": {"partId":"short02","variantId":"standard","colors":{"hair":"#664433FF"},"visible":true},
      "tool.right": {"partId":"lantern01","variantId":"standard","colors":{},"visible":true}
    }
  })";

  // Sustituye la primera aparición de un trozo del texto; sin ella, el texto queda igual y la prueba lo nota.
  std::string Replace(std::string text, const std::string &from, const std::string &to) {
    const std::size_t at = text.find(from);
    return at == std::string::npos ? text : text.replace(at, from.size(), to);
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

  CharacterDefinition Definition(const std::string &text = SETTLER) {
    CharacterProblems problems;
    const std::optional<CharacterDefinition> definition = ReadCharacterDefinition(Json::parse(text), "settler.json", problems);
    Print(problems);
    return definition.value_or(CharacterDefinition{});
  }

  std::vector<CharacterPart> Parts() {
    std::vector<CharacterPart> parts;
    CharacterProblems problems;
    for (const char *text : PARTS) {
      if (const std::optional<CharacterPart> part = ReadCharacterPart(Json::parse(text), "part.json", problems)) {
        parts.push_back(*part);
      }
    }
    Print(problems);
    return parts;
  }

  std::optional<CharacterModel> Model(const std::string &catalog = "characterlab", const std::string &version = "1.0.0") {
    CharacterProblems problems;
    std::optional<CharacterModel> model = CharacterModel::Create(catalog, version, {Definition()}, Parts(), problems);
    Print(problems);
    return model;
  }

  CharacterAppearance Example() {
    CharacterProblems problems;
    const std::optional<CharacterAppearance> appearance = CharacterAppearance::FromJson(Json::parse(EXAMPLE), "example.json", problems);
    Print(problems);
    return appearance.value_or(CharacterAppearance{});
  }

  CharacterMigrationStep Step(const std::string &text) {
    CharacterProblems problems;
    const std::optional<CharacterMigrationStep> step = ReadCharacterMigration(Json::parse(text), "step.json", problems);
    Print(problems);
    return step.value_or(CharacterMigrationStep{});
  }

  // Un adaptador de representación de mentira, sin SFML: traduce IDs lógicos a «modelos 3D» (04 §8).
  struct SyntheticPose {
    std::vector<std::string> meshes; // un nombre por slot visible, en el orden de la definición
    std::string action;
    long long tick = 0;
  };

  SyntheticPose Present3d(const CharacterModel &model, const CharacterAppearance &validated, const std::string &action, long long tick,
                          const std::map<std::string, std::string> &table, CharacterProblems &problems) {
    SyntheticPose pose{{}, action, tick};
    for (const CharacterResolvedSlot &slot : model.Resolve(validated)) {
      const auto found = table.find(slot.part->id + "/" + slot.selection->variant);
      if (found == table.end()) {
        problems.push_back({"missing-representation", model.Identity(), "", "parts." + slot.part->id, slot.part->id, "no 3d model for this part"});
      } else if (slot.selection->visible) {
        pose.meshes.push_back(found->second);
      }
    }
    return pose;
  }

  void TestIdsAndColors() {
    EXPECT_TRUE(CharacterIds::IsLocal("linen01") && CharacterIds::IsLocal("tool.right") && CharacterIds::IsLocal("a-b_c.9"));
    EXPECT_FALSE(CharacterIds::IsLocal("") || CharacterIds::IsLocal("Linen01") || CharacterIds::IsLocal("9lives") ||
                 CharacterIds::IsLocal("hat 01") || CharacterIds::IsLocal("common:hat01") || CharacterIds::IsLocal("ñandú"));
    EXPECT_FALSE(CharacterIds::IsLocal(std::string(65, 'a')));
    EXPECT_TRUE(CharacterIds::IsLocal(std::string(64, 'a')));
    EXPECT_TRUE(CharacterIds::IsReference("common:hat01") && CharacterIds::IsReference("hat01"));
    EXPECT_FALSE(CharacterIds::IsReference("common:") || CharacterIds::IsReference(":hat01") || CharacterIds::IsReference("a:b:c"));
    EXPECT_TRUE(CharacterIds::Alias("common:hat01") == "common" && CharacterIds::Local("common:hat01") == "hat01");
    EXPECT_TRUE(CharacterIds::Alias("hat01").empty() && CharacterIds::Local("hat01") == "hat01");
    EXPECT_TRUE(CharacterIds::IsVersion("1.0.0") && CharacterIds::IsVersion("10.20.30"));
    EXPECT_FALSE(CharacterIds::IsVersion("1.0") || CharacterIds::IsVersion("1.0.0-beta") || CharacterIds::IsVersion("v1.0.0") ||
                 CharacterIds::IsVersion("1..0") || CharacterIds::IsVersion(""));
    EXPECT_TRUE(CharacterIds::IsRepresentation("2d") && CharacterIds::IsRepresentation("3d") && CharacterIds::IsRepresentation("mesh"));
    EXPECT_FALSE(CharacterIds::IsRepresentation("2D") || CharacterIds::IsRepresentation("") || CharacterIds::IsRepresentation("2-d"));

    const std::optional<CharacterColor> blue = CharacterColor::Parse("#3366ccFF");
    EXPECT_TRUE(blue && blue->r == 0x33 && blue->g == 0x66 && blue->b == 0xCC && blue->a == 0xFF);
    EXPECT_TRUE(blue && blue->ToString() == "#3366CCFF");
    EXPECT_TRUE(CharacterColor{}.ToString() == "#FFFFFFFF");
    EXPECT_FALSE(CharacterColor::Parse("#3366CC") || CharacterColor::Parse("3366CCFF") || CharacterColor::Parse("#3366CCGG") ||
                 CharacterColor::Parse("#3366CCFF00"));
  }

  void TestReadRecords() {
    // La definición y las piezas del ejemplo se leen; el arte de cada representación no le importa al núcleo.
    const CharacterDefinition settler = Definition();
    EXPECT_TRUE(settler.id == "settler" && settler.family == "human.small" && settler.slots.size() == 4);
    EXPECT_TRUE(settler.FindSlot("torso") && settler.FindSlot("torso")->required && settler.FindSlot("torso")->fallback == "linen01");
    EXPECT_TRUE(settler.FindSlot("hair") && !settler.FindSlot("hair")->required && !settler.FindSlot("missing"));
    EXPECT_TRUE(settler.representations.at("2d") == "small.v1");
    const std::vector<CharacterPart> parts = Parts();
    EXPECT_TRUE(parts.size() == 5 && parts[0].channels == std::vector<std::string>{"cloth"} && parts[0].visibilityEditable);
    EXPECT_TRUE(parts[1].variants.size() == 2 && !parts[1].visibilityEditable && parts[3].excludes == std::vector<std::string>{"short02"});
    EXPECT_TRUE(parts[4].representations == std::vector<std::string>{"2d"});

    // Campos desconocidos, IDs mal escritos, listas repetidas o tipos inesperados: diagnóstico con archivo y campo.
    CharacterProblems problems;
    EXPECT_FALSE(ReadCharacterDefinition(Json::parse(R"({"definitionId": "Settler", "familyId": "human.small", "slot": [],
                                                       "slots": [{"slot": "torso", "accepts": ["a", "a"], "requierd": true}]})"),
                                         "bad.json", problems));
    EXPECT_TRUE(HasProblem(problems, "invalid-id", "definitionId", "Settler"));
    EXPECT_TRUE(HasProblem(problems, "unknown-field", "slot"));
    EXPECT_TRUE(HasProblem(problems, "unknown-field", "slots[0].requierd"));
    EXPECT_TRUE(HasProblem(problems, "duplicate-id", "slots[0].accepts[1]", "a"));
    EXPECT_TRUE(problems.front().file == "bad.json");
    problems.clear();
    EXPECT_FALSE(ReadCharacterPart(Json::parse(R"({"partId": "x", "slot": "torso", "families": [], "variants": ["standard"],
                                                 "representations": {"2d": 5}})"),
                                   "bad.json", problems));
    EXPECT_TRUE(HasProblem(problems, "missing-field", "families") && HasProblem(problems, "invalid-type", "representations.2d"));
    problems.clear();
    EXPECT_FALSE(ReadCharacterPart(Json::parse(R"({"partId": "x", "slot": "torso", "families": ["f"], "variants": [],
                                                 "channels": ["a","b","c","d","e","f","g","h","i","j","k","l","m","n","o","p","q"]})"),
                                   "bad.json", problems));
    EXPECT_TRUE(HasProblem(problems, "too-many", "channels"));
  }

  void TestModelRules() {
    // El catálogo del ejemplo es coherente.
    EXPECT_TRUE(Model().has_value());
    const auto create = [](const std::string &definition, std::vector<CharacterPart> parts) {
      CharacterProblems problems;
      CharacterModel::Create("characterlab", "1.0.0", {Definition(definition)}, std::move(parts), problems);
      return problems;
    };
    // Una pieza aceptada que el catálogo no tiene, una que va en otro slot y una que no admite la familia.
    std::string text = Replace(SETTLER, R"("accepts": ["short02"])", R"("accepts": ["short02", "linen01", "ghost"])");
    CharacterProblems problems = create(text, Parts());
    EXPECT_TRUE(HasProblem(problems, "unknown-part", "slots.hair.accepts", "ghost"));
    EXPECT_TRUE(HasProblem(problems, "incompatible-part", "slots.hair.accepts", "linen01"));
    std::vector<CharacterPart> parts = Parts();
    parts[2].families = {"human.large"};
    EXPECT_TRUE(HasProblem(create(SETTLER, parts), "incompatible-part", "slots.hair.accepts", "short02"));
    // Un slot obligatorio sin reserva, o con una reserva que no admite; y uno opcional con reserva.
    text = Replace(SETTLER, R"("fallback": "linen01", )", "");
    EXPECT_TRUE(HasProblem(create(text, Parts()), "missing-fallback", "slots.torso"));
    text = Replace(SETTLER, R"("fallback": "linen01")", R"("fallback": "short02")");
    EXPECT_TRUE(HasProblem(create(text, Parts()), "incompatible-part", "slots.torso.fallback", "short02"));
    text = Replace(SETTLER, R"({"slot": "hair", )", R"({"slot": "hair", "fallback": "short02", )");
    EXPECT_TRUE(HasProblem(create(text, Parts()), "invalid-fallback", "slots.hair.fallback"));
    // Dos piezas con el mismo ID, una que se excluye a sí misma y una exclusión de una pieza que no existe.
    parts = Parts();
    parts.push_back(parts[0]);
    parts[3].excludes = {"hood01", "ghost"};
    problems = create(SETTLER, parts);
    EXPECT_TRUE(HasProblem(problems, "duplicate-id", "parts", "linen01"));
    EXPECT_TRUE(HasProblem(problems, "invalid-exclusion", "parts.hood01.excludes", "hood01"));
    EXPECT_TRUE(HasProblem(problems, "unknown-part", "parts.hood01.excludes", "ghost"));
    // Dos reservas obligatorias que se excluyen harían inválida la apariencia por defecto.
    text = Replace(SETTLER, R"({"slot": "hair", )", R"({"slot": "hair", "required": true, "fallback": "short02", )");
    parts = Parts();
    parts[0].excludes = {"short02"};
    EXPECT_TRUE(HasProblem(create(text, parts), "excluded-parts", "definitions.settler.slots"));
    // Catálogo y versión con forma inválida.
    problems.clear();
    EXPECT_FALSE(CharacterModel::Create("Character Lab", "1.0", {}, {}, problems));
    EXPECT_TRUE(HasProblem(problems, "invalid-id", "catalogId") && HasProblem(problems, "invalid-version", "catalogVersion"));
  }

  void TestAppearanceDocument() {
    // El ejemplo de 04 §3.2 se lee, se escribe con sus cinco campos y vuelve igual; dos escrituras dan los mismos bytes.
    const CharacterAppearance example = Example();
    EXPECT_TRUE(example.catalogId == "characterlab" && example.catalogVersion == "1.0.0" && example.definition == "settler");
    EXPECT_TRUE(example.slots.size() == 3 && example.slots.at("torso").colors.at("cloth") == (CharacterColor{0x33, 0x66, 0xCC, 0xFF}));
    EXPECT_TRUE(example.slots.at("tool.right").colors.empty() && example.slots.at("tool.right").visible);
    const Json written = example.ToJson();
    EXPECT_TRUE(written == Json::parse(EXAMPLE));
    EXPECT_TRUE(example.ToText() == example.ToText() && example.ToText().ends_with("}\n"));
    CharacterProblems problems;
    EXPECT_TRUE(CharacterAppearance::FromJson(Json::parse(example.ToText()), "again.json", problems) == example);
    EXPECT_TRUE(problems.empty());

    // Lo que el formato no admite se rechaza con archivo y campo; un esquema futuro no se interpreta.
    Json bad = Json::parse(EXAMPLE);
    bad["actorId"] = 7;
    bad["slots"]["torso"]["colors"]["cloth"] = "#3366CC";
    bad["slots"]["hair"].erase("partId");
    bad["slots"]["Hat"] = {{"partId", "hood01"}, {"variantId", "standard"}};
    bad["catalogVersion"] = "1.0";
    EXPECT_FALSE(CharacterAppearance::FromJson(bad, "bad.json", problems));
    EXPECT_TRUE(HasProblem(problems, "unknown-field", "actorId"));
    EXPECT_TRUE(HasProblem(problems, "invalid-color", "slots.torso.colors.cloth"));
    EXPECT_TRUE(HasProblem(problems, "missing-field", "slots.hair.partId"));
    EXPECT_TRUE(HasProblem(problems, "invalid-id", "slots.Hat"));
    EXPECT_TRUE(HasProblem(problems, "invalid-version", "catalogVersion"));
    problems.clear();
    Json future = Json::parse(EXAMPLE);
    future["schemaVersion"] = 2;
    EXPECT_FALSE(CharacterAppearance::FromJson(future, "future.json", problems));
    EXPECT_TRUE(HasProblem(problems, "future-schema", "schemaVersion"));
    problems.clear();
    future["schemaVersion"] = "1";
    EXPECT_FALSE(CharacterAppearance::FromJson(future, "text.json", problems));
    EXPECT_TRUE(HasProblem(problems, "unknown-schema", "schemaVersion"));
    // Sin colores ni visibilidad, la entrada vale: canales vacíos y visible.
    problems.clear();
    Json lean = Json::parse(EXAMPLE);
    lean["slots"]["tool.right"] = {{"partId", "lantern01"}, {"variantId", "standard"}};
    const std::optional<CharacterAppearance> read = CharacterAppearance::FromJson(lean, "lean.json", problems);
    EXPECT_TRUE(read && read->slots.at("tool.right").visible && read->slots.at("tool.right").colors.empty());
  }

  void TestValidation() {
    const std::optional<CharacterModel> model = Model();
    if (!model) {
      EXPECT_TRUE(false);
      return;
    }
    // El ejemplo valida tal cual: ya tiene sus reservas y sus canales.
    CharacterProblems problems;
    const CharacterAppearance example = Example();
    const std::optional<CharacterAppearance> valid = model->Validate(example, problems);
    EXPECT_TRUE(valid && *valid == example && problems.empty());

    // Un slot obligatorio vacío recibe su reserva y un canal sin color queda en blanco, en la copia.
    CharacterAppearance partial = example;
    partial.slots.erase("torso");
    partial.slots.at("hair").colors.clear();
    const std::optional<CharacterAppearance> normalized = model->Validate(partial, problems);
    EXPECT_TRUE(normalized && normalized->slots.contains("torso") &&
                normalized->slots.at("torso") == (CharacterSelection{"linen01", "standard", {{"cloth", CharacterColor{}}}, true}));
    EXPECT_TRUE(normalized && normalized->slots.at("hair").colors.contains("hair") && normalized->slots.at("hair").colors.at("hair") == CharacterColor{});
    EXPECT_TRUE(!partial.slots.contains("torso") && partial.slots.at("hair").colors.empty());

    // La apariencia por defecto: solo los slots obligatorios, con su reserva.
    const std::optional<CharacterAppearance> initial = model->DefaultAppearance("settler", problems);
    EXPECT_TRUE(initial && initial->slots.size() == 1 && initial->slots.contains("torso") && initial->slots.at("torso").part == "linen01");
    EXPECT_TRUE(initial && model->Validate(*initial, problems) == initial);
    EXPECT_FALSE(model->DefaultAppearance("ghost", problems));
    EXPECT_TRUE(HasProblem(problems, "unknown-definition", "definitionId", "ghost"));

    // Cada rechazo identifica slot y restricción; la apariencia de entrada no cambia.
    const auto rejects = [&model](const CharacterAppearance &appearance, const std::string &code, const std::string &field) {
      CharacterProblems found;
      const bool rejected = !model->Validate(appearance, found);
      if (!rejected || !HasProblem(found, code, field)) {
        Print(found);
        return false;
      }
      return true;
    };
    CharacterAppearance wrong = example;
    wrong.slots["cape"] = {"linen01", "standard", {}, true};
    EXPECT_TRUE(rejects(wrong, "unknown-slot", "slots.cape"));
    wrong = example;
    wrong.slots.at("hair").part = "linen01";
    EXPECT_TRUE(rejects(wrong, "incompatible-part", "slots.hair.partId"));
    wrong = example;
    wrong.slots.at("hair").part = "ghost";
    EXPECT_TRUE(rejects(wrong, "unknown-part", "slots.hair.partId"));
    wrong = example;
    wrong.slots.at("torso").variant = "patched";
    EXPECT_TRUE(rejects(wrong, "unknown-variant", "slots.torso.variantId"));
    wrong = example;
    wrong.slots.at("torso").colors["hair"] = CharacterColor{};
    EXPECT_TRUE(rejects(wrong, "unknown-channel", "slots.torso.colors.hair"));
    wrong = example;
    wrong.slots.at("torso") = {"wool03", "patched", {}, false};
    EXPECT_TRUE(rejects(wrong, "visibility-locked", "slots.torso.visible"));
    wrong = example;
    wrong.slots["head"] = {"hood01", "standard", {}, true};
    EXPECT_TRUE(rejects(wrong, "excluded-parts", "slots."));
    wrong = example;
    wrong.definition = "ghost";
    EXPECT_TRUE(rejects(wrong, "unknown-definition", "definitionId"));
    // Una apariencia de otro catálogo con los mismos IDs locales, o de otra versión: diagnóstico de catálogo.
    wrong = example;
    wrong.catalogId = "plaguefront";
    EXPECT_TRUE(rejects(wrong, "foreign-catalog", "catalogId"));
    wrong = example;
    wrong.catalogVersion = "1.0.1";
    EXPECT_TRUE(rejects(wrong, "foreign-catalog", "catalogId"));
    // Ocultar una pieza que lo permite sí vale; la variante «patched» de wool03 también.
    wrong = example;
    wrong.slots.at("tool.right").visible = false;
    EXPECT_TRUE(model->Validate(wrong, problems).has_value());
    wrong.slots.at("torso") = {"wool03", "patched", {{"cloth", CharacterColor{1, 2, 3, 4}}}, true};
    EXPECT_TRUE(model->Validate(wrong, problems).has_value());
  }

  void TestSaveAndLoad() {
    // Guardar y cargar por SaveManager conserva las selecciones lógicas (CH-01), en un slot del proyecto.
    TestSupport::TempWorkspace workspace("ae_characters_appearance");
    const std::optional<CharacterModel> model = Model();
    CharacterProblems problems;
    CharacterAppearance first = Example();
    CharacterAppearance second = Example();
    second.slots.at("torso") = {"wool03", "patched", {{"cloth", CharacterColor{0x80, 0x20, 0x10, 0xFF}}}, true};
    second.slots.erase("tool.right");
    {
      SaveManager save(workspace.Content());
      EXPECT_TRUE(save.WriteSlot("characterlab-first", 1, first.ToJson()));
      EXPECT_TRUE(save.WriteSlot("characterlab-second", 1, second.ToJson()));
    }
    SaveManager save(workspace.Content());
    for (const auto &[name, expected] : {std::pair{"characterlab-first", &first}, std::pair{"characterlab-second", &second}}) {
      const SlotDocument document = save.ReadSlot(name, 1);
      EXPECT_TRUE(document.result.status == SaveStatus::Ok);
      const std::optional<CharacterAppearance> loaded = CharacterAppearance::FromJson(document.data, name, problems);
      EXPECT_TRUE(loaded && *loaded == *expected);
      EXPECT_TRUE(model && loaded && model->Validate(*loaded, problems) == *expected);
    }
    // El segundo actor cambió sin tocar al primero: cada uno conserva su apariencia.
    EXPECT_TRUE(first == Example() && !(first == second));
    EXPECT_TRUE(problems.empty());
  }

  void TestMigration() {
    const std::optional<CharacterModel> source = Model("characterlab", "1.0.0");
    const std::optional<CharacterModel> patch = Model("characterlab", "1.0.1");
    if (!source || !patch) {
      EXPECT_TRUE(false);
      return;
    }
    // REP-01: una revisión compatible (por ejemplo, regiones del atlas recolocadas) con un paso identidad; solo cambia la versión.
    const CharacterMigrationStep identity = Step(R"({"schemaVersion": 1, "catalogId": "characterlab", "from": "1.0.0", "to": "1.0.1",
                                                     "parts": {}, "reasons": {}})");
    CharacterMigrationReport report;
    CharacterProblems problems;
    const CharacterAppearance example = Example();
    const std::optional<CharacterAppearance> migrated = MigrateCharacterAppearance(example, {identity}, *patch, report, problems);
    CharacterAppearance expected = example;
    expected.catalogVersion = "1.0.1";
    EXPECT_TRUE(migrated && *migrated == expected && problems.empty());
    EXPECT_TRUE(report.steps == std::vector<std::string>{"1.0.0->1.0.1"} && report.changes.size() == 1 && report.changes[0].kind == "version");
    // Reabrir la copia ya migrada no repite el paso.
    EXPECT_TRUE(migrated && MigrateCharacterAppearance(*migrated, {identity}, *patch, report, problems) == migrated && report.steps.empty());

    // Un paso con alias: la pieza y la variante cambian por el motivo declarado; nada más se toca.
    std::vector<CharacterPart> parts = Parts();
    parts[0].id = "linen02";
    parts[0].variants = {"plain"};
    std::string definition = SETTLER;
    while (definition.find("linen01") != std::string::npos) {
      definition = Replace(definition, "linen01", "linen02");
    }
    const std::optional<CharacterModel> major = CharacterModel::Create("characterlab", "2.0.0", {Definition(definition)}, parts, problems);
    EXPECT_TRUE(major.has_value());
    const CharacterMigrationStep renamed = Step(R"({"schemaVersion": 1, "catalogId": "characterlab", "from": "1.0.1", "to": "2.0.0",
                                                    "parts": {"linen01": "linen02"}, "variants": {"linen02": {"standard": "plain"}},
                                                    "reasons": {"linen01": "the linen shirt was redrawn with new seams"}})");
    if (major) {
      const std::optional<CharacterAppearance> moved = MigrateCharacterAppearance(example, {renamed, identity}, *major, report, problems);
      EXPECT_TRUE(moved && moved->catalogVersion == "2.0.0" && moved->slots.at("torso").part == "linen02" &&
                  moved->slots.at("torso").variant == "plain");
      EXPECT_TRUE(moved && moved->slots.at("torso").colors == example.slots.at("torso").colors && moved->slots.at("hair") == example.slots.at("hair"));
      EXPECT_TRUE(report.steps == (std::vector<std::string>{"1.0.0->1.0.1", "1.0.1->2.0.0"}));
      bool partChange = false;
      for (const CharacterMigrationChange &change : report.changes) {
        partChange = partChange || (change.kind == "part" && change.slot == "torso" && change.before == "linen01" && change.after == "linen02" &&
                                    change.reason == "the linen shirt was redrawn with new seams");
      }
      EXPECT_TRUE(partChange);
      EXPECT_TRUE(problems.empty());

      // Sin ruta, con dos rutas, con un ciclo o con dos pasos iguales no se migra; tampoco a otro catálogo.
      const auto fails = [&](const std::vector<CharacterMigrationStep> &steps, const CharacterModel &target, const std::string &code) {
        CharacterProblems found;
        const bool failed = !MigrateCharacterAppearance(example, steps, target, report, found);
        if (!failed || !HasProblem(found, code)) {
          Print(found);
          return false;
        }
        return true;
      };
      EXPECT_TRUE(fails({renamed}, *major, "no-migration-path"));
      const CharacterMigrationStep shortcut = Step(R"({"schemaVersion": 1, "catalogId": "characterlab", "from": "1.0.0", "to": "2.0.0",
                                                       "parts": {"linen01": "linen02"}, "variants": {"linen02": {"standard": "plain"}}})");
      EXPECT_TRUE(fails({identity, renamed, shortcut}, *major, "ambiguous-migration"));
      const CharacterMigrationStep back = Step(R"({"schemaVersion": 1, "catalogId": "characterlab", "from": "1.0.1", "to": "1.0.0",
                                                   "parts": {}})");
      EXPECT_TRUE(fails({identity, back}, *major, "migration-cycle"));
      EXPECT_TRUE(fails({identity, identity, renamed}, *major, "duplicate-migration"));
      // Un alias que lleva a una pieza que el destino no admite deja la apariencia sin migrar.
      const CharacterMigrationStep broken = Step(R"({"schemaVersion": 1, "catalogId": "characterlab", "from": "1.0.1", "to": "2.0.0",
                                                     "parts": {"linen01": "linen02"}})");
      EXPECT_TRUE(fails({identity, broken}, *major, "unknown-variant"));
      // Dos slots que acaban en el mismo.
      const CharacterMigrationStep merged = Step(R"({"schemaVersion": 1, "catalogId": "characterlab", "from": "1.0.0", "to": "1.0.1",
                                                     "slots": {"hair": "torso"}, "parts": {}})");
      EXPECT_TRUE(fails({merged}, *patch, "migration-collision"));
      CharacterAppearance foreign = example;
      foreign.catalogId = "plaguefront";
      CharacterProblems found;
      EXPECT_FALSE(MigrateCharacterAppearance(foreign, {identity}, *patch, report, found));
      EXPECT_TRUE(HasProblem(found, "foreign-catalog"));
    }
    // Un paso mal escrito no se lee.
    problems.clear();
    EXPECT_FALSE(ReadCharacterMigration(Json::parse(R"({"schemaVersion": 1, "catalogId": "characterlab", "from": "1.0.0", "to": "1.0.0",
                                                       "parts": {"Linen01": "linen02"}, "extra": true})"),
                                        "bad.json", problems));
    EXPECT_TRUE(HasProblem(problems, "invalid-version", "to") && HasProblem(problems, "invalid-id", "parts.Linen01") &&
                HasProblem(problems, "unknown-field", "extra"));
    problems.clear();
    EXPECT_FALSE(ReadCharacterMigration(Json::parse(R"({"schemaVersion": 2, "catalogId": "characterlab", "from": "1.0.0", "to": "1.0.1"})"),
                                        "future.json", problems));
    EXPECT_TRUE(HasProblem(problems, "unknown-schema", "schemaVersion"));
  }

  void TestRepresentationBoundary() {
    const std::optional<CharacterModel> model = Model();
    if (!model) {
      EXPECT_TRUE(false);
      return;
    }
    // El archivo lógico solo lleva los cinco campos de 04 §3.2: ni coordenadas, ni capas, ni acción, ni handles.
    const CharacterAppearance example = Example();
    const Json json = example.ToJson();
    std::vector<std::string> keys;
    for (const auto &item : json.items()) {
      keys.push_back(item.key());
    }
    EXPECT_TRUE(keys == (std::vector<std::string>{"catalogId", "catalogVersion", "definitionId", "schemaVersion", "slots"}));
    for (const auto &slot : json.at("slots").items()) {
      std::vector<std::string> fields;
      for (const auto &item : slot.value().items()) {
        fields.push_back(item.key());
      }
      EXPECT_TRUE(fields == (std::vector<std::string>{"colors", "partId", "variantId", "visible"}));
    }

    // El juego guarda su actor, su inventario y su acción aparte; el presentador recibe selección, acción y tick por separado.
    struct GameActor {
      int id = 17;
      std::vector<std::string> inventory{"linen01", "lantern01", "wool03"};
      std::string action = "walk";
      long long tick = 1200;
    } actor;
    const std::map<std::string, std::string> meshes = {{"linen01/standard", "mesh.linen01"}, {"short02/standard", "mesh.short02"},
                                                       {"wool03/standard", "mesh.wool03"}, {"hood01/standard", "mesh.hood01"}};
    CharacterProblems problems;
    const std::optional<CharacterAppearance> valid = model->Validate(example, problems);
    CharacterAppearance withoutLantern = example;
    withoutLantern.slots.erase("tool.right");
    const std::optional<CharacterAppearance> plain = model->Validate(withoutLantern, problems);
    if (valid && plain) {
      const SyntheticPose pose = Present3d(*model, *plain, actor.action, actor.tick, meshes, problems);
      EXPECT_TRUE(pose.meshes == (std::vector<std::string>{"mesh.linen01", "mesh.short02"}) && pose.action == "walk" && pose.tick == 1200);
      EXPECT_TRUE(problems.empty());
      // Una pieza sin esa representación da un diagnóstico con su ID; la selección sigue siendo la misma.
      Present3d(*model, *valid, actor.action, actor.tick, meshes, problems);
      EXPECT_TRUE(HasProblem(problems, "missing-representation", "parts.lantern01", "lantern01"));
      EXPECT_TRUE(*valid == example);
    }
    EXPECT_TRUE(actor.id == 17 && actor.inventory.size() == 3 && actor.action == "walk");

    // La cobertura por representación se comprueba antes de usarla: 2d completa, 3d sin la linterna.
    problems.clear();
    EXPECT_TRUE(model->Covers("settler", "2d", problems) && problems.empty());
    EXPECT_FALSE(model->Covers("settler", "3d", problems));
    EXPECT_TRUE(HasProblem(problems, "missing-representation", "parts.lantern01", "lantern01") && problems.size() == 1);
    problems.clear();
    EXPECT_FALSE(model->Covers("settler", "vr", problems));
    EXPECT_TRUE(HasProblem(problems, "missing-representation", "definitions.settler.representations"));
  }
} // namespace

int main() {
  TestIdsAndColors();
  TestReadRecords();
  TestModelRules();
  TestAppearanceDocument();
  TestValidation();
  TestSaveAndLoad();
  TestMigration();
  TestRepresentationBoundary();
  return TestSupport::Result();
}
