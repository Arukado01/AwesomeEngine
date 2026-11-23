#include "Scene/Document/SceneDocument.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Documento de escena v1 (4D.1, LVL-01): sin ventana ni SFML; esta suite solo enlaza nlohmann JSON.
namespace {
  namespace fs = std::filesystem;
  using Json = nlohmann::json;
  using Doc = SceneDocument;

  fs::path Fixture(std::string_view name) { return fs::path(AE_TEST_SCENE_FIXTURES) / name; }

  std::string ReadBytes(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  }

  void WriteBytes(const fs::path &path, std::string_view bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }

  // Git puede sacar los fixtures con CRLF; ToText escribe LF, así que lo esperado se compara sin '\r'.
  std::string Lf(std::string_view text) {
    std::string out;
    std::ranges::copy_if(text, std::back_inserter(out), [](char c) { return c != '\r'; });
    return out;
  }

  // Huella FNV-1a de 64 bits: compara los bytes entre ejecuciones sin enlazar nada más que nlohmann JSON.
  std::uint64_t Fnv1a(std::string_view bytes) {
    std::uint64_t hash = 14695981039346656037ull;
    for (const char c : bytes) {
      hash ^= static_cast<unsigned char>(c);
      hash *= 1099511628211ull;
    }
    return hash;
  }

  bool Has(const Doc::Problems &problems, std::string_view code, std::string_view field) {
    return std::ranges::any_of(problems, [&](const Doc::Problem &problem) { return problem.code == code && problem.field == field; });
  }

  void Print(const Doc::Problems &problems) {
    for (const Doc::Problem &problem : problems) {
      std::printf("    %s\n", Doc::Describe(problem).c_str());
    }
  }

  Doc Example() {
    const Doc::ReadResult read = Doc::Load(Fixture("Main.json"), "Main.json");
    EXPECT_TRUE(read && read.document);
    Print(read.problems);
    return read.document.value_or(Doc{});
  }

  // LVL-01: cargar el ejemplo, escribirlo y releerlo da los mismos bytes, que son los del propio fixture.
  void TestRoundTrip() {
    std::printf("round trip\n");
    const std::string expected = Lf(ReadBytes(Fixture("Main.json")));
    const Doc::ReadResult first = Doc::Load(Fixture("Main.json"), "Main.json");
    EXPECT_TRUE(first.status == Doc::Status::Ok);
    EXPECT_TRUE(first.problems.empty());
    EXPECT_TRUE(first.version == 1 && first.migrations.empty());
    if (!first.document) {
      Print(first.problems);
      return;
    }
    const std::string text = first.document->ToText();
    EXPECT_TRUE(text == expected);
    const Doc::ReadResult second = Doc::Parse(text, "Main.json");
    EXPECT_TRUE(second && second.document && *second.document == *first.document);
    EXPECT_TRUE(second.document && second.document->ToText() == text);

    // Por disco, en la carpeta de niveles de un proyecto dentro de TempWorkspace.
    TestSupport::TempWorkspace workspace("ae_scene_document");
    const fs::path saved = workspace.Content() / "Scenes" / "IslaNiveles" / "Main.json";
    fs::create_directories(saved.parent_path());
    WriteBytes(saved, text);
    const Doc::ReadResult reread = Doc::Load(saved, "Content/Scenes/IslaNiveles/Main.json");
    EXPECT_TRUE(reread && reread.document && reread.document->ToText() == text);
    std::printf("  canonical Main.json: %zu bytes, fnv1a64 %016llx (equal to the fixture: %s)\n", text.size(),
                static_cast<unsigned long long>(Fnv1a(text)), text == expected ? "yes" : "NO");

    // Lo leído es lo que dice el archivo, componente a componente.
    const Doc &doc = *first.document;
    EXPECT_TRUE((doc.name == "Main" && doc.nextId == 8 && doc.grid == Doc::Size{16, 16}));
    EXPECT_TRUE(doc.layers.size() == 2 && doc.layers[1].id == "mundo" && doc.layers[1].order == 10);
    EXPECT_TRUE(doc.objects.size() == 6 && !doc.Find(3) && doc.Find(7));
    const Doc::Object *camera = doc.Find(1);
    EXPECT_TRUE((camera && camera->Find<Doc::Camera>() && camera->Find<Doc::Camera>()->primary &&
                 camera->Find<Doc::Camera>()->size == Doc::Vector{800, 800}));
    const Doc::Object *player = doc.Find(2);
    EXPECT_TRUE(player && player->components.size() == 4);
    if (player) {
      const Doc::Sprite *sprite = player->Find<Doc::Sprite>();
      EXPECT_TRUE((sprite && sprite->texture == "IslaNiveles/Jugador.png" && sprite->rect == Doc::PixelRect{0, 0, 48, 64} &&
                   sprite->origin == Doc::Vector{24, 64}));
      const Doc::Animation *animation = player->Find<Doc::Animation>();
      EXPECT_TRUE((animation && animation->frames == 4 && animation->fps == 8 && animation->columns == 4 &&
                   animation->frameSize == Doc::Size{48, 64} && animation->mode == Doc::Playback::Loop && animation->autoplay));
      const Doc::Collider *collider = player->Find<Doc::Collider>();
      EXPECT_TRUE((collider && collider->box == Doc::Rect{-16, -60, 32, 60} && !collider->trigger));
      const Doc::Behavior *behavior = player->Find<Doc::Behavior>();
      EXPECT_TRUE(behavior && behavior->id == "PlayerController" && behavior->params.size() == 4);
      if (behavior) {
        EXPECT_TRUE(std::get<double>(behavior->params.at("speed")) == 220 && std::get<double>(behavior->params.at("jump")) == 1.5);
        EXPECT_TRUE(std::get<std::string>(behavior->params.at("name")) == "Héroe" && std::get<bool>(behavior->params.at("wrap")));
      }
    }
    const Doc::Object *lantern = doc.Find(4);
    EXPECT_TRUE((lantern && lantern->parent == 2 && lantern->order == 1 && lantern->transform.position == Doc::Vector{12.5, -40} &&
                 lantern->transform.scale == Doc::Vector{0.5, 0.5}));
    EXPECT_TRUE(lantern && lantern->Find<Doc::Sprite>() && !lantern->Find<Doc::Sprite>()->rect);
    const Doc::Object *goal = doc.Find(5);
    EXPECT_TRUE(goal && goal->Find<Doc::Marker>() && goal->Find<Doc::Marker>()->kind == "goal" && !goal->Find<Doc::Marker>()->box);
    EXPECT_TRUE(goal && goal->Find<Doc::Collider>() && goal->Find<Doc::Collider>()->trigger);
    EXPECT_TRUE(goal && goal->Find<Doc::Audio>() && goal->Find<Doc::Audio>()->channel == Doc::Channel::Effect && goal->Find<Doc::Audio>()->volume == 80);
    const Doc::Object *music = doc.Find(6);
    EXPECT_TRUE(music && music->Find<Doc::Audio>() && music->Find<Doc::Audio>()->channel == Doc::Channel::Music &&
                music->Find<Doc::Audio>()->loop && music->Find<Doc::Audio>()->autoplay);
    const Doc::Object *sky = doc.Find(7);
    EXPECT_TRUE((sky && sky->order == -1 && sky->Find<Doc::Marker>() && sky->Find<Doc::Marker>()->box == Doc::Rect{-200, -50, 400, 100}));
  }

  // LVL-01: los bytes no dependen del orden de las claves, los espacios, los saltos ni la forma de los números de la entrada.
  void TestInputOrder() {
    std::printf("input order\n");
    const std::string expected = Lf(ReadBytes(Fixture("Main.json")));
    const std::string shuffled = ReadBytes(Fixture("MainShuffled.json"));
    const Json parsed = Json::parse(expected);
    std::string crlf;
    for (const char c : Lf(shuffled)) {
      crlf += c == '\n' ? std::string("\r\n") : std::string(1, c);
    }
    const std::vector<std::pair<std::string, std::string>> inputs = {{"MainShuffled.json", shuffled},
                                                                     {"compact, keys in alphabetical order", parsed.dump()},
                                                                     {"four spaces, keys in alphabetical order", parsed.dump(4)},
                                                                     {"MainShuffled.json with CRLF", crlf}};
    EXPECT_TRUE(Lf(shuffled) != expected);
    for (const auto &[label, input] : inputs) {
      const Doc::ReadResult read = Doc::Parse(input, label);
      EXPECT_TRUE(read && read.document && read.problems.empty());
      Print(read.problems);
      const bool same = read.document && read.document->ToText() == expected;
      EXPECT_TRUE(same);
      std::printf("  %s: %s\n", label.c_str(), same ? "same bytes" : "DIFFERENT BYTES");
    }
  }

  struct InvalidCase {
    const char *name; // para el registro
    std::function<void(Json &)> edit; // cambio sobre el ejemplo
    const char *code;
    const char *field;
  };

  // LVL-01: cada documento inválido se rechaza con archivo, campo y causa, y el que estaba cargado no cambia.
  void TestInvalidDocuments() {
    std::printf("invalid documents\n");
    const std::string canonical = Lf(ReadBytes(Fixture("Main.json")));
    Doc current = Example(); // el documento cargado
    const std::string loaded = current.ToText();
    const Json base = Json::parse(canonical);
    // Posiciones del ejemplo: 0 Camara (1), 1 Jugador (2), 2 Linterna (4, hija de 2), 3 Meta (5), 4 Musica (6), 5 Cielo (7).
    const std::vector<InvalidCase> cases = {
        {"repeated ID", [](Json &j) { j["objects"][3]["id"] = 2; }, "duplicate-id", "objects[3].id"},
        {"nextId below an ID", [](Json &j) { j["nextId"] = 7; }, "next-id-too-small", "nextId"},
        {"missing parent", [](Json &j) { j["objects"][2]["parent"] = 99; }, "unknown-parent", "objects[2].parent"},
        {"cycle of parents", [](Json &j) { j["objects"][1]["parent"] = 4; }, "parent-cycle", "objects[1].parent"},
        {"own parent", [](Json &j) { j["objects"][0]["parent"] = 1; }, "parent-cycle", "objects[0].parent"},
        {"missing layer", [](Json &j) { j["objects"][0]["layer"] = "cielo"; }, "unknown-layer", "objects[0].layer"},
        {"path climbing out of Content/", [](Json &j) { j["objects"][1]["components"][0]["texture"] = "../../Save.json"; },
         "path-outside-content", "objects[1].components[0].texture"},
        {"absolute path", [](Json &j) { j["objects"][4]["components"][0]["sound"] = "C:/Windows/Media/chord.wav"; }, "path-outside-content",
         "objects[4].components[0].sound"},
        {"rooted path", [](Json &j) { j["objects"][2]["components"][0]["texture"] = "/IslaNiveles/Linterna.png"; }, "path-outside-content",
         "objects[2].components[0].texture"},
        {"backslash in a path", [](Json &j) { j["objects"][5]["components"][0]["texture"] = "IslaNiveles\\Cielo.png"; }, "invalid-path",
         "objects[5].components[0].texture"},
        {"unknown component", [](Json &j) { j["objects"][1]["components"].push_back({{"type", "rigidbody"}, {"mass", 2}}); }, "unknown-component",
         "objects[1].components[4].type"},
        {"unknown field", [](Json &j) { j["objects"][0]["colour"] = "red"; }, "unknown-field", "objects[0].colour"},
        {"missing field", [](Json &j) { j["objects"][0].erase("id"); }, "missing-field", "objects[0].id"},
        {"wrong type", [](Json &j) { j["name"] = 5; }, "invalid-type", "name"},
        {"missing schemaVersion", [](Json &j) { j.erase("schemaVersion"); }, "missing-field", "schemaVersion"},
        {"schemaVersion as text", [](Json &j) { j["schemaVersion"] = "1"; }, "invalid-type", "schemaVersion"},
        {"level name with a space", [](Json &j) { j["name"] = "Nivel 1"; }, "invalid-name", "name"},
        {"level name of a device", [](Json &j) { j["name"] = "con"; }, "invalid-name", "name"},
        {"layer ID starting with a digit", [](Json &j) { j["layers"][0]["id"] = "1fondo"; }, "invalid-key", "layers[0].id"},
        {"repeated layer", [](Json &j) { j["layers"][1]["id"] = "fondo"; }, "duplicate-layer", "layers[1].id"},
        {"animation without sprite", [](Json &j) { j["objects"][1]["components"].erase(0); }, "animation-without-sprite",
         "objects[1].components[0]"},
        {"two primary cameras",
         [](Json &j) { j["objects"][5]["components"].push_back({{"type", "camera"}, {"size", {320, 240}}, {"primary", true}}); },
         "duplicate-primary-camera", "objects[5].components[2].primary"},
        {"two sprites", [](Json &j) { j["objects"][2]["components"].push_back(j["objects"][2]["components"][0]); }, "duplicate-component",
         "objects[2].components[1].type"},
        {"scale 0", [](Json &j) { j["objects"][2]["transform"]["scale"][1] = 0; }, "out-of-range", "objects[2].transform.scale[1]"},
        {"color over 255", [](Json &j) { j["objects"][5]["components"][0]["color"][3] = 300; }, "out-of-range", "objects[5].components[0].color[3]"},
        {"parameter that is a list", [](Json &j) { j["objects"][1]["components"][3]["params"]["path"] = Json::array({1, 2}); }, "invalid-type",
         "objects[1].components[3].params.path"},
        {"unknown playback mode", [](Json &j) { j["objects"][1]["components"][1]["mode"] = "pingpong"; }, "invalid-value",
         "objects[1].components[1].mode"},
        {"order beyond 32 bits", [](Json &j) { j["objects"][0]["order"] = 4294967296LL; }, "out-of-range", "objects[0].order"},
    };
    for (const InvalidCase &item : cases) {
      Json json = base;
      item.edit(json);
      const Doc::ReadResult read = Doc::Parse(json.dump(2), "Main.json");
      const bool rejected = read.status == Doc::Status::Invalid && !read.document;
      const bool found = Has(read.problems, item.code, item.field);
      const bool located = !read.problems.empty() && std::ranges::all_of(read.problems, [](const Doc::Problem &problem) {
                             return problem.file == "Main.json" && !problem.detail.empty();
                           });
      EXPECT_TRUE(rejected);
      EXPECT_TRUE(found);
      EXPECT_TRUE(located);
      std::printf("  %s: %s\n", item.name, rejected && found && located ? "rejected" : "NOT REJECTED AS EXPECTED");
      Print(read.problems);
      // Solo un documento válido sustituye al cargado.
      if (read.document) {
        current = *read.document;
      }
      EXPECT_TRUE(current.ToText() == loaded);
    }

    // JSON roto: falla antes de mirar ningún campo.
    const Doc::ReadResult broken = Doc::Parse(canonical.substr(0, canonical.size() / 2), "Main.json");
    EXPECT_TRUE(broken.status == Doc::Status::Invalid && !broken.document && Has(broken.problems, "invalid-json", ""));
    std::printf("  truncated JSON: %s\n", broken.status == Doc::Status::Invalid ? "rejected" : "NOT REJECTED");
    Print(broken.problems);
    const Doc::ReadResult list = Doc::Parse("[1, 2]", "Main.json");
    EXPECT_TRUE(list.status == Doc::Status::Invalid && Has(list.problems, "invalid-type", ""));

    // Un archivo que no existe es otro estado, no un documento inválido.
    const Doc::ReadResult missing = Doc::Load(Fixture("Absent.json"), "Absent.json");
    EXPECT_TRUE(missing.status == Doc::Status::Missing && !missing.document && Has(missing.problems, "missing-file", ""));
  }

  // LVL-01: una versión futura no se interpreta ni se reescribe, y su archivo conserva bytes y fecha.
  void TestFutureVersion() {
    std::printf("future version\n");
    TestSupport::TempWorkspace workspace("ae_scene_future");
    const fs::path path = workspace.Content() / "Future.json";
    fs::copy_file(Fixture("Future.json"), path);
    const std::string before = ReadBytes(path);
    const fs::file_time_type stamp = fs::last_write_time(path);
    const Doc::ReadResult read = Doc::Load(path, "Content/Future.json");
    EXPECT_TRUE(read.status == Doc::Status::FutureVersion && !read.document && read.version == 2);
    EXPECT_TRUE(Has(read.problems, "future-version", "schemaVersion") && read.problems.size() == 1);
    Print(read.problems);
    EXPECT_TRUE(ReadBytes(path) == before && fs::last_write_time(path) == stamp);
    std::printf("  file unchanged: %s, %zu bytes, fnv1a64 %016llx\n", ReadBytes(path) == before ? "yes" : "NO", before.size(),
                static_cast<unsigned long long>(Fnv1a(before)));
  }

  // Formato 0 simulado: capas como lista de nombres y objetos con x, y y una textura suelta.
  bool MigrateFrom0(Json &document, const std::string &file, Doc::Problems &problems) {
    const Json old = document.value("layers", Json::array());
    Json layers = Json::array();
    for (std::size_t i = 0; i < old.size(); ++i) {
      if (!old[i].is_string()) {
        problems.push_back({"invalid-type", file, "layers[" + std::to_string(i) + "]", "format 0 names each layer with a text"});
        return false;
      }
      layers.push_back({{"id", old[i]}, {"order", static_cast<int>(i) * 10}});
    }
    document["layers"] = layers;
    for (Json &object : document["objects"]) {
      object["transform"] = {{"position", {object.value("x", 0.0), object.value("y", 0.0)}}};
      object.erase("x");
      object.erase("y");
      if (object.contains("sprite")) {
        const Json sprite = {{"type", "sprite"}, {"texture", object["sprite"]}};
        object["components"] = Json::array({sprite});
        object.erase("sprite");
      }
    }
    return true;
  }

  // LVL-01: la migración trabaja sobre una copia: da el documento esperado y deja el original intacto.
  void TestMigration() {
    std::printf("migration\n");
    TestSupport::TempWorkspace workspace("ae_scene_migration");
    const fs::path path = workspace.Content() / "Legacy.json";
    fs::copy_file(Fixture("Legacy.json"), path);
    const std::string before = ReadBytes(path);
    const fs::file_time_type stamp = fs::last_write_time(path);
    const auto untouched = [&] { return ReadBytes(path) == before && fs::last_write_time(path) == stamp; };

    const std::vector<Doc::Migration> steps = {{0, MigrateFrom0}};
    const Doc::ReadResult read = Doc::Load(path, "Content/Legacy.json", steps);
    EXPECT_TRUE(read && read.document && read.version == 0 && read.migrations == std::vector<std::string>{"0->1"});
    Print(read.problems);
    const std::string expected = Lf(ReadBytes(Fixture("LegacyMigrated.json")));
    const bool same = read.document && read.document->ToText() == expected;
    EXPECT_TRUE(same);
    EXPECT_TRUE(untouched());
    std::printf("  0->1: %s; original unchanged: %s\n", same ? "expected document" : "UNEXPECTED DOCUMENT", untouched() ? "yes" : "NO");

    // Las migraciones del motor: con la versión 1 no hay ninguna, así que el formato 0 se rechaza.
    EXPECT_TRUE(Doc::Migrations().empty());
    const Doc::ReadResult builtin = Doc::Load(path, "Content/Legacy.json");
    EXPECT_TRUE(builtin.status == Doc::Status::Invalid && !builtin.document && Has(builtin.problems, "unsupported-version", "schemaVersion"));
    Print(builtin.problems);

    // Un salto que falla, lanza o deja campos de otra versión no abre nada ni toca el archivo.
    const std::vector<Doc::Migration> failing = {{0, [](Json &, const std::string &file, Doc::Problems &problems) {
                                                    problems.push_back({"invalid-layer", file, "layers", "cannot be converted"});
                                                    return false;
                                                  }}};
    const Doc::ReadResult failed = Doc::Load(path, "Content/Legacy.json", failing);
    EXPECT_TRUE(failed.status == Doc::Status::Invalid && Has(failed.problems, "invalid-layer", "layers"));
    const std::vector<Doc::Migration> throwing = {{0, [](Json &document, const std::string &, Doc::Problems &) { return document.at("absent").get<bool>(); }}};
    const Doc::ReadResult thrown = Doc::Load(path, "Content/Legacy.json", throwing);
    EXPECT_TRUE(thrown.status == Doc::Status::Invalid && Has(thrown.problems, "migration-failed", ""));
    Print(thrown.problems);
    const std::vector<Doc::Migration> sloppy = {{0, [](Json &, const std::string &, Doc::Problems &) { return true; }}};
    const Doc::ReadResult partial = Doc::Load(path, "Content/Legacy.json", sloppy);
    EXPECT_TRUE(partial.status == Doc::Status::Invalid && Has(partial.problems, "unknown-field", "objects[0].x"));
    EXPECT_TRUE(untouched());
  }

  // Los ID salen de nextId y no se reutilizan; el orden de dibujo sigue capa, orden y posición en el documento.
  void TestIdsAndDrawOrder() {
    std::printf("IDs and draw order\n");
    Doc doc = Example();
    EXPECT_TRUE(doc.AllocateId() == 8 && doc.nextId == 9);
    doc.objects.erase(doc.objects.begin() + 5); // borra Cielo, el de mayor ID
    EXPECT_TRUE(doc.AllocateId() == 9 && doc.nextId == 10);
    Doc::Object added;
    added.id = 8;
    added.name = "Nuevo";
    added.layer = "mundo";
    doc.objects.push_back(added);
    EXPECT_TRUE(doc.Validate("Main.json").empty());
    const Doc::ReadResult reread = Doc::Parse(doc.ToText(), "Main.json");
    EXPECT_TRUE(reread && reread.document && *reread.document == doc);

    Doc last;
    last.nextId = Doc::MAX_ID;
    EXPECT_TRUE(last.AllocateId() == Doc::MAX_ID && last.AllocateId() == 0 && last.nextId == Doc::MAX_ID + 1);

    const Doc example = Example();
    std::vector<int> ids;
    for (const std::size_t at : example.DrawOrder()) {
      ids.push_back(example.objects[at].id);
    }
    EXPECT_TRUE((ids == std::vector<int>{7, 6, 1, 2, 5, 4}));
    std::printf("  draw order of Main.json:");
    for (const int id : ids) {
      std::printf(" %d", id);
    }
    std::printf("\n");
  }

  // La caja de colisión no gira: un objeto girado con caja, también por su padre, se avisa sin invalidar el documento.
  void TestWarnings() {
    std::printf("warnings\n");
    const Json base = Json::parse(Lf(ReadBytes(Fixture("Main.json"))));
    Json turned = base;
    turned["objects"][3]["transform"]["rotation"] = 30;
    const Doc::ReadResult own = Doc::Parse(turned.dump(), "Main.json");
    EXPECT_TRUE(own && own.document && !Doc::HasErrors(own.problems));
    EXPECT_TRUE(Has(own.problems, "rotated-collider", "objects[3].components[1]") && own.problems.size() == 1 && own.problems[0].warning);
    Print(own.problems);

    Json inherited = base;
    inherited["objects"][1]["transform"]["rotation"] = 90;
    inherited["objects"][2]["components"].push_back({{"type", "collider"}, {"box", {0, 0, 8, 8}}});
    const Doc::ReadResult child = Doc::Parse(inherited.dump(), "Main.json");
    EXPECT_TRUE(child && Has(child.problems, "rotated-collider", "objects[1].components[2]") &&
                Has(child.problems, "rotated-collider", "objects[2].components[1]"));
    Print(child.problems);

    Json whole = base;
    whole["objects"][3]["transform"]["rotation"] = -360;
    const Doc::ReadResult full = Doc::Parse(whole.dump(), "Main.json");
    EXPECT_TRUE(full && full.problems.empty());
  }

  // Reglas de nombres y rutas, y un documento hecho en memoria, como lo hará el editor, con las mismas reglas.
  void TestRules() {
    std::printf("rules\n");
    EXPECT_TRUE(Doc::IsKey("mundo") && Doc::IsKey("PlayerController") && Doc::IsKey("spawn.zone") && Doc::IsKey("a-b_c"));
    EXPECT_FALSE(Doc::IsKey("") || Doc::IsKey("1a") || Doc::IsKey("a b") || Doc::IsKey("ñu") || Doc::IsKey(std::string(65, 'a')));
    EXPECT_TRUE(Doc::IsLevelName("Main") && Doc::IsLevelName("Nivel-2_b"));
    EXPECT_FALSE(Doc::IsLevelName("Nivel.2") || Doc::IsLevelName("NUL") || Doc::IsLevelName("lpt1") || Doc::IsLevelName("2Main"));
    EXPECT_TRUE(Doc::PathProblem("IslaNiveles/Jugador.png").empty() && Doc::PathProblem("Árbol.png").empty());
    for (const char *bad : {"", "../x.png", "a/../b.png", "/x.png", "C:x.png", "a\\b.png", "a//b.png", "./a.png", "a/", "a?.png"}) {
      const bool rejected = !Doc::PathProblem(bad).empty();
      EXPECT_TRUE(rejected);
      if (!rejected) {
        std::printf("  path accepted: %s\n", bad);
      }
    }

    const Doc example = Example();
    Doc doc = example;
    doc.objects[0].transform.scale[0] = std::numeric_limits<double>::quiet_NaN();
    doc.objects[1].name = "Ju\x01gador";
    doc.objects[3].name = "\xC3\x28";
    if (Doc::Behavior *behavior = doc.objects[1].Find<Doc::Behavior>()) {
      behavior->params["speed"] = std::numeric_limits<double>::infinity();
      behavior->params["bad key"] = true;
    }
    const Doc::Problems problems = doc.Validate("Main.json");
    EXPECT_TRUE(Has(problems, "out-of-range", "objects[0].transform.scale[0]"));
    EXPECT_TRUE(Has(problems, "invalid-text", "objects[1].name") && Has(problems, "invalid-text", "objects[3].name"));
    EXPECT_TRUE(Has(problems, "out-of-range", "objects[1].components[3].params.speed"));
    EXPECT_TRUE(Has(problems, "invalid-key", "objects[1].components[3].params.bad key"));
    Print(problems);

    const Doc::Problem sample{"duplicate-id", "Main.json", "objects[3].id", "ID 2 is already used by objects[1]"};
    EXPECT_TRUE(Doc::Describe(sample) == "Main.json: objects[3].id: ID 2 is already used by objects[1] [duplicate-id]");
    const Doc::Problem warning{"rotated-collider", "", "objects[3].components[1]", "the box does not turn", true};
    EXPECT_TRUE(Doc::Describe(warning) == "objects[3].components[1]: the box does not turn [rotated-collider, warning]");
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  TestRoundTrip();
  TestInputOrder();
  TestInvalidDocuments();
  TestFutureVersion();
  TestMigration();
  TestIdsAndDrawOrder();
  TestWarnings();
  TestRules();
  return TestSupport::Result();
}
