#include "Graphics/Characters/CharacterSprite2D.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/Sha256.h"

#include <SFML/Graphics/Image.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

// Pistas del Character System (5B.2B, 04 §17): piernas y torso con acciones distintas, unidos por la pelvis, y el orden de una postura (CH-05).
namespace {
  namespace fs = std::filesystem;
  using Json = nlohmann::json;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES;
  const CharacterCatalogReference HALVES{"fixture-halves", "1.0.0", "Characters/Halves/1.0.0/catalog.json"};
  const CharacterCatalogReference A{"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"};
  const CharacterCatalogReference SHAPE{"shape", "1.0.0", "Characters/Shape/1.0.0/catalog.json"};
  const fs::path RIG = "Characters/Halves/1.0.0/rigs/halves.v1.json";
  const fs::path LEGS = "Characters/Halves/1.0.0/parts/legs01.json";
  const fs::path TORSO = "Characters/Halves/1.0.0/parts/torso01.json";
  constexpr AnimationGroup GROUP = 7; // grupo de animación de la escena de prueba
  constexpr std::array<CharacterView, 8> VIEWS = {CharacterView::N, CharacterView::NE, CharacterView::E, CharacterView::SE,
                                                  CharacterView::S, CharacterView::SW, CharacterView::W, CharacterView::NW};

  void Print(const CharacterProblems &problems) {
    for (const CharacterProblem &problem : problems) {
      std::fprintf(stderr, "  %s\n", DescribeCharacterProblem(problem).c_str());
    }
  }

  Json ReadJson(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return Json::parse(in);
  }

  void WriteJson(const fs::path &file, const Json &json) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary | std::ios::trunc) << json.dump(2) << '\n';
  }

  bool Near(sf::Vector2f a, sf::Vector2f b) { return std::abs(a.x - b.x) < 0.001f && std::abs(a.y - b.y) < 0.001f; }
  bool Near(const std::optional<sf::Vector2f> &a, sf::Vector2f b) { return a && Near(*a, b); }

  const CharacterDrawFragment *FindFragment(const std::vector<CharacterDrawFragment> &fragments, std::string_view id) {
    const auto found = std::ranges::find(fragments, id, &CharacterDrawFragment::fragment);
    return found == fragments.end() ? nullptr : &*found;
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

  // Una carpeta Content propia con los catálogos de prueba pedidos: por defecto, el de las dos mitades.
  struct Content {
    TestSupport::TempWorkspace workspace;

    explicit Content(const char *prefix, std::initializer_list<const char *> roots = {"Halves"}) : workspace(prefix) {
      for (const char *root : roots) {
        fs::copy(FIXTURES / root, workspace.Content(), fs::copy_options::recursive | fs::copy_options::overwrite_existing);
      }
    }
    fs::path Path(const fs::path &relative) const { return workspace.Content() / relative; }
    std::shared_ptr<const CharacterCatalog2D> Load(const CharacterCatalogReference &reference, CharacterProblems &problems) const {
      return CharacterCatalog2D::Load(workspace.Content(), reference, problems);
    }
    // Cambia un JSON del catálogo y lo vuelve a escribir.
    void Edit(const fs::path &relative, const std::function<void(Json &)> &change) const {
      Json json = ReadJson(Path(relative));
      change(json);
      WriteJson(Path(relative), json);
    }
  };

  using Change = std::pair<fs::path, std::function<void(Json &)>>;

  // El catálogo de las dos mitades con cambios en su rig o en sus piezas; devuelve lo que diagnostica la carga.
  CharacterProblems Broken(std::initializer_list<Change> changes) {
    Content content("ae_characters_tracks_bad");
    for (const auto &[file, change] : changes) {
      content.Edit(file, change);
    }
    CharacterProblems problems;
    const auto catalog = content.Load(HALVES, problems);
    EXPECT_TRUE(catalog == nullptr && !problems.empty());
    return problems;
  }

  CharacterProblems Broken(const fs::path &file, const std::function<void(Json &)> &change) { return Broken({Change{file, change}}); }

  void TestLoad() {
    Content content("ae_characters_tracks_load", {"Halves", "A", "Common"});
    CharacterProblems problems;
    const auto halves = content.Load(HALVES, problems);
    const CharacterRig2D *rig = halves ? halves->FindRig("halves.v1") : nullptr;
    EXPECT_TRUE(rig && problems.empty());
    Print(problems);
    if (!rig) {
      return;
    }
    // Dos pistas: la principal, las piernas, y el torso unido a su pelvis; cada capa en una sola pista.
    EXPECT_TRUE(rig->tracks.size() == 2 && rig->tracks[0].id == "lower" && rig->tracks[0].anchorTrack.empty());
    EXPECT_TRUE(rig->tracks[1].id == "upper" && rig->tracks[1].anchorTrack == "lower" && rig->tracks[1].anchorSocket == "pelvis");
    EXPECT_TRUE(rig->TrackOfLayer("legs") == 0u && rig->TrackOfLayer("arm") == 1u && !rig->TrackOfLayer("cape") && rig->TrackIndex("upper") == 1u);
    EXPECT_TRUE(rig->tracks[0].Admits("kick") && !rig->tracks[1].Admits("kick") && rig->tracks[1].Admits("aim"));
    EXPECT_TRUE(rig->postures.size() == 1 && rig->postures[0].track == "lower" && rig->postures[0].Order(CharacterView::N, CharacterView::N) == nullptr);
    // Un rig de 5A, sin pistas, tiene una sola con todas sus capas y sin unión.
    const auto a = content.Load(A, problems);
    const CharacterRig2D *small = a ? a->FindRig("small.v1") : nullptr;
    EXPECT_TRUE(small && small->tracks.size() == 1 && small->tracks[0].id.empty() && small->tracks[0].layers == small->layers);
    EXPECT_TRUE(small && small->tracks[0].actions.empty() && small->tracks[0].anchorTrack.empty() && small->postures.empty());
  }

  void TestClocks() {
    Content content("ae_characters_tracks_clocks");
    CharacterProblems problems;
    const auto catalog = content.Load(HALVES, problems);
    AnimationManager animations;
    CharacterSprite2D agent(catalog, "agent", animations, GROUP);
    EXPECT_TRUE(agent.Valid() && agent.Tracks().size() == 2 && animations.Count() == 2); // un reloj por pista
    // Las dos pistas andan; luego el torso apunta y las piernas siguen andando.
    EXPECT_TRUE(agent.SetAction("walk") && agent.SetTrackAction("upper", "aim", &problems));
    EXPECT_TRUE(agent.Action() == "walk" && agent.TrackAction("lower") == "walk" && agent.TrackAction("upper") == "aim");
    EXPECT_TRUE(agent.TakeMarks() == (std::vector<CharacterMarkEvent>{{"aim", "raise", 0, true, 2, "upper"}}));
    // Cada reloj avanza a su ritmo: walk a 8 cuadros por segundo en bucle y aim a 6, una vez.
    animations.AdvanceGroup(GROUP, 0.25f);
    EXPECT_TRUE(agent.Frame() == 2 && agent.TrackFrame("lower") == 2 && agent.TrackFrame("upper") == 1);
    EXPECT_TRUE(agent.TakeMarks() == (std::vector<CharacterMarkEvent>{{"walk", "step", 1, false, 1, "lower"}}));
    animations.AdvanceGroup(GROUP, 0.25f);
    const std::vector<CharacterMarkEvent> marks = agent.TakeMarks();
    EXPECT_TRUE(marks.size() == 2 && std::ranges::find(marks, CharacterMarkEvent{"walk", "step", 3, false, 1, "lower"}) != marks.end() &&
                std::ranges::find(marks, CharacterMarkEvent{"aim", "steady", 2, false, 2, "upper"}) != marks.end());
    EXPECT_TRUE(agent.Frame() == 0 && agent.TrackFrame("upper") == 2 && agent.TrackFinished("upper") && !agent.Finished());
    // Pausar una pista detiene su reloj y no el de la otra.
    EXPECT_TRUE(agent.SetTrackAction("upper", "walk") && agent.SetTrackPaused("upper", true));
    animations.AdvanceGroup(GROUP, 0.25f);
    EXPECT_TRUE(agent.Frame() == 2 && agent.TrackFrame("upper") == 0);
    EXPECT_TRUE(agent.TakeMarks() == (std::vector<CharacterMarkEvent>{{"walk", "step", 1, false, 1, "lower"}}));
    EXPECT_TRUE(agent.SetTrackPaused("upper", false) && !agent.SetTrackPaused("arms", true));
    animations.AdvanceGroup(GROUP, 0.25f);
    EXPECT_TRUE(agent.Frame() == 0 && agent.TrackFrame("upper") == 2);
    // La pausa del grupo de la escena detiene las dos.
    animations.SetGroupPaused(GROUP, true);
    animations.AdvanceGroup(GROUP, 0.5f);
    EXPECT_TRUE(agent.Frame() == 0 && agent.TrackFrame("upper") == 2);
    animations.SetGroupPaused(GROUP, false);
    agent.TakeMarks();
    // kick es solo de las piernas: para todas no cambia nada y dice qué pista no la hace.
    problems.clear();
    EXPECT_FALSE(agent.SetAction("kick", &problems));
    EXPECT_TRUE(Has(problems, "unknown-action", "action", "track 'upper'") && agent.Action() == "walk" && agent.TrackAction("upper") == "walk");
    EXPECT_TRUE(agent.SetTrackAction("lower", "kick") && agent.Action() == "kick" && agent.TrackAction("upper") == "walk");
    problems.clear();
    EXPECT_FALSE(agent.SetTrackAction("upper", "kick", &problems) || agent.SetTrackAction("arms", "idle", &problems));
    EXPECT_TRUE(Has(problems, "unknown-action", "action", "does not play") && Has(problems, "unknown-track", "track", "no such track"));
    EXPECT_TRUE(agent.TrackAction("arms").empty() && agent.TrackFrame("arms") == 0 && !agent.TrackFinished("arms"));
    // Cambiar la acción de una pista descarta solo sus marcas pendientes.
    EXPECT_TRUE(agent.SetTrackAction("lower", "walk"));
    agent.TakeMarks();
    animations.AdvanceGroup(GROUP, 0.125f); // piernas al cuadro 1 y torso al 3: un paso en cada pista
    EXPECT_TRUE(agent.SetTrackAction("upper", "aim"));
    const std::vector<CharacterMarkEvent> kept = agent.TakeMarks();
    EXPECT_TRUE(kept.size() == 2 && kept[0].track == "lower" && kept[0].mark == "step" && kept[1].track == "upper" && kept[1].mark == "raise");
    // Reiniciar todo, o solo una pista.
    animations.AdvanceGroup(GROUP, 0.125f);
    EXPECT_TRUE(agent.Restart() && agent.Frame() == 0 && agent.TrackFrame("upper") == 0);
    animations.AdvanceGroup(GROUP, 0.125f);
    agent.TakeMarks();
    EXPECT_TRUE(agent.RestartTrack("upper") && agent.Frame() == 1 && agent.TrackFrame("upper") == 0 && !agent.RestartTrack("arms"));
    const std::vector<CharacterMarkEvent> restarted = agent.TakeMarks();
    EXPECT_TRUE(restarted.size() == 1 && restarted[0].track == "upper" && restarted[0].entry);
  }

  void TestUnion() {
    Content content("ae_characters_tracks_union");
    CharacterProblems problems;
    const auto catalog = content.Load(HALVES, problems);
    AnimationManager animations;
    CharacterSprite2D agent(catalog, "agent", animations, GROUP);
    EXPECT_TRUE(agent.SetAction("walk") && agent.SetTrackAction("upper", "aim"));
    agent.SetFeet({100.f, 200.f});
    // S, cuadro 0: la pelvis de las piernas está en (16,30) y la del torso apuntando en (16,32); el torso sube 2 para que coincidan.
    agent.SetView(CharacterView::S);
    EXPECT_TRUE(Near(agent.Socket("pelvis"), {100.f, 186.f}) && Near(agent.Socket("pelvis", "upper"), {100.f, 186.f}));
    EXPECT_TRUE(Near(agent.Socket("hand", "upper"), {106.f, 180.f}) && Near(agent.Socket("hand"), {104.f, 182.f})); // cada mano, la de su acción
    const std::vector<CharacterDrawFragment> south = agent.Fragments();
    const CharacterDrawFragment *torso = FindFragment(south, "torso");
    const CharacterDrawFragment *legs = FindFragment(south, "legs");
    EXPECT_TRUE(torso && Near(torso->position, {95.f, 175.f}) && torso->track == "upper" && !torso->flipped);
    EXPECT_TRUE(legs && Near(legs->position, {96.f, 187.f}) && legs->track == "lower");
    // W sale de E reflejada, en las dos pistas: la unión sigue con el espejo.
    agent.SetView(CharacterView::W);
    EXPECT_TRUE(agent.ResolvedView("upper") && agent.ResolvedView("upper")->from == CharacterView::E && agent.ResolvedView("upper")->mirror);
    EXPECT_TRUE(Near(agent.Socket("pelvis"), {98.f, 186.f}) && Near(agent.Socket("pelvis", "upper"), {98.f, 186.f}) && Near(agent.Socket("hand", "upper"), {90.f, 180.f}));
    const CharacterDrawFragment *west = FindFragment(agent.Fragments(), "torso");
    EXPECT_TRUE(west && west->flipped && Near(west->position, {93.f, 175.f}));
    // En cada vista y cuadro, con relojes que van a distinto ritmo, el torso sigue a la pelvis; también a escala 2.
    for (const float scale : {1.f, 2.f}) {
      agent.SetScale(scale);
      for (int step = 0; step < 8; ++step) {
        for (const CharacterView view : VIEWS) {
          agent.SetView(view);
          const std::optional<sf::Vector2f> pelvis = agent.Socket("pelvis");
          const CharacterDrawFragment *piece = FindFragment(agent.Fragments(), "torso");
          const bool joined = pelvis && Near(agent.Socket("pelvis", "upper"), *pelvis) && piece && Near(piece->position, *pelvis - sf::Vector2f(5.f, 11.f) * scale);
          EXPECT_TRUE(joined);
          if (!joined) {
            std::fprintf(stderr, "  sin unión: escala %.0f, paso %d, vista %s\n", scale, step, std::string(CharacterViewName(view)).c_str());
          }
        }
        animations.AdvanceGroup(GROUP, 0.125f);
      }
    }
    // Una pista que no existe no tiene sockets ni vista.
    EXPECT_FALSE(agent.Socket("pelvis", "arms").has_value() || agent.ResolvedView("arms").has_value());
    // Las piernas dan una patada que el torso no hace: cada pista resuelve su vista solo con sus capas y las dos se dibujan.
    agent.SetView(CharacterView::S);
    EXPECT_TRUE(agent.SetTrackAction("lower", "kick") && agent.ResolvedView().has_value() && agent.ResolvedView("upper").has_value());
    EXPECT_TRUE(FindFragment(agent.Fragments(), "legs") && FindFragment(agent.Fragments(), "torso") && Near(agent.Socket("pelvis", "upper"), *agent.Socket("pelvis")));
    Print(problems);
  }

  void TestPosture() {
    Content content("ae_characters_tracks_posture");
    CharacterProblems problems;
    const auto catalog = content.Load(HALVES, problems);
    AnimationManager animations;
    CharacterSprite2D agent(catalog, "agent", animations, GROUP);
    EXPECT_TRUE(agent.SetAction("walk") && agent.SetTrackAction("upper", "aim"));
    const auto depth = [&](std::string_view fragment) {
      const CharacterDrawFragment *found = FindFragment(agent.Fragments(), fragment);
      return found ? static_cast<int>(found->depth) : -1;
    };
    // De pie, el torso va delante de las piernas.
    agent.SetView(CharacterView::S);
    EXPECT_TRUE(depth("legs") == 0 && depth("torso") == 1 && depth("arm") == 2);
    // Tumbado, el torso pasa detrás; la postura la decide la acción de las piernas, aunque el torso siga apuntando.
    EXPECT_TRUE(agent.SetTrackAction("lower", "prone"));
    EXPECT_TRUE(depth("torso") == 0 && depth("arm") == 1 && depth("legs") == 2);
    EXPECT_TRUE(Near(agent.Socket("pelvis", "upper"), *agent.Socket("pelvis"))); // tumbado, sigue unido
    // W refleja E y usa su orden de postura; en N la postura no tiene orden y manda el de la vista.
    agent.SetView(CharacterView::W);
    EXPECT_TRUE(depth("torso") < depth("legs"));
    agent.SetView(CharacterView::N);
    EXPECT_TRUE(depth("arm") == 0 && depth("legs") == 1 && depth("torso") == 2);
    // Al levantarse vuelve delante; el torso tumbado con las piernas de pie no cambia el orden.
    agent.SetView(CharacterView::S);
    EXPECT_TRUE(agent.SetTrackAction("lower", "idle") && depth("torso") == 1 && depth("legs") == 0);
    EXPECT_TRUE(agent.SetTrackAction("upper", "prone") && depth("torso") == 1 && depth("legs") == 0);
    Print(problems);
  }

  void TestValidation() {
    // Capas: cada una en una sola pista, y ninguna sin pista.
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["tracks"][1]["layers"].push_back("legs"); }), "layer-in-two-tracks", "tracks[1].layers", "'lower'"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["tracks"][1]["layers"] = {"torso"}; }), "layer-without-track", "tracks"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["tracks"][1]["layers"] = Json::array(); }), "invalid-type", "tracks[1].layers", "at least one layer"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["tracks"][0]["layers"].push_back("cape"); }), "unknown-layer", "tracks[0].layers"));
    // Uniones: a una pista y un socket que existen, nunca desde la principal y sin ciclos.
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["tracks"][1]["anchor"]["track"] = "hips"; }), "unknown-track", "tracks[1].anchor.track"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["tracks"][1]["anchor"]["socket"] = "neck"; }), "unknown-socket", "tracks[1].anchor.socket"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["tracks"][0]["anchor"] = {{"track", "upper"}, {"socket", "pelvis"}}; }), "anchored-main-track", "tracks[0].anchor"));
    EXPECT_TRUE(Has(Broken(RIG,
                           [](Json &rig) {
                             rig["layers"].push_back("cape");
                             rig["tracks"][1]["anchor"]["track"] = "cape";
                             rig["tracks"].push_back({{"trackId", "cape"}, {"layers", {"cape"}}, {"anchor", {{"track", "upper"}, {"socket", "chest"}}}});
                           }),
                    "anchor-cycle", "tracks[1].anchor", "cycle"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["tracks"][1]["actions"].push_back("fly"); }), "unknown-action", "tracks[1].actions"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["tracks"][0]["speed"] = 2; }), "unknown-field", "tracks[0].speed"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["tracks"] = Json::array(); }), "invalid-type", "tracks", "1 to 8 tracks"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["tracks"][1]["trackId"] = "lower"; }), "duplicate-id", "tracks[1].trackId"));
    // Posturas: una pista que existe, acciones que esa pista hace y capas del rig en vistas válidas.
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["postures"][0]["track"] = "hips"; }), "unknown-track", "postures[0].track"));
    EXPECT_TRUE(Has(Broken(RIG,
                           [](Json &rig) {
                             rig["postures"][0]["track"] = "upper";
                             rig["postures"][0]["actions"] = {"kick"};
                           }),
                    "unknown-action", "postures[0].actions", "does not play"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["postures"][0]["order"]["S"] = {"torso", "cape"}; }), "unknown-layer", "postures[0].order.S"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["postures"][0]["order"]["UP"] = {"torso"}; }), "invalid-view", "postures[0].order.UP"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["postures"][0]["order"] = Json::object(); }), "invalid-type", "postures[0].order", "at least one view"));
    EXPECT_TRUE(Has(Broken(RIG, [](Json &rig) { rig["postures"][0]["actions"] = Json::array(); }), "invalid-type", "postures[0].actions"));
    // Cobertura por pista: al torso le falta su dibujo tumbado mirando al N, y el diagnóstico nombra la pista.
    EXPECT_TRUE(Has(Broken(TORSO, [](Json &part) { part["representations"]["2d"]["fragments"][0]["poses"]["prone"].erase("N"); }), "missing-coverage", "definitions.agent",
                    "track 'upper', action 'prone' (clip 'prone'), view N"));
    // Una capa que en S solo dibuja la postura tumbada también necesita su arte en S.
    EXPECT_TRUE(Has(Broken({Change{RIG, [](Json &rig) { rig["order"]["S"] = {"legs", "torso"}; }},
                            Change{TORSO,
                                   [](Json &part) {
                                     for (auto item : part["representations"]["2d"]["fragments"][1]["poses"].items()) {
                                       item.value().erase("S");
                                     }
                                   }}}),
                    "missing-coverage", "definitions.agent", "track 'upper', action 'idle' (clip 'idle'), view S"));
    // Sin la acción kick, la pista del torso no necesita su dibujo: quitarle aim, en cambio, sí falla.
    Content content("ae_characters_tracks_kick");
    CharacterProblems problems;
    EXPECT_TRUE(content.Load(HALVES, problems) != nullptr && problems.empty());
    Print(problems);
  }

  // Una pieza de las dos mitades con exactamente count regiones; las que sobran repiten un rectángulo.
  CharacterProblems Regions(std::size_t count, bool &loaded) {
    Content content("ae_characters_tracks_regions");
    content.Edit(LEGS, [count](Json &part) {
      Json &regions = part["representations"]["2d"]["regions"];
      for (std::size_t i = regions.size(); i < count; ++i) {
        regions["extra." + std::to_string(i)] = {{"page", "halves"}, {"rect", {0, 0, 8, 14}}, {"pivot", {4, 13}}};
      }
    });
    CharacterProblems problems;
    loaded = content.Load(HALVES, problems) != nullptr;
    return problems;
  }

  void TestRegionLimit() {
    // Hasta 16384 regiones por pieza (un cuerpo de noTrace con tres capas de 4544 cuadros cabe); una más se diagnostica.
    bool loaded = false;
    const CharacterProblems fits = Regions(CHARACTER_MAX_REGIONS, loaded);
    EXPECT_TRUE(loaded && fits.empty());
    Print(fits);
    const CharacterProblems over = Regions(CHARACTER_MAX_REGIONS + 1, loaded);
    EXPECT_TRUE(!loaded && Has(over, "invalid-type", "representations.2d.regions", "at most 16384 region IDs"));
  }

  // Un catálogo con la forma de noTrace sin su arte: 71 acciones de 8 cuadros en 8 vistas, piernas y torso unidos por la pelvis
  // y un cuerpo con tres capas de 4544 regiones cada una (04 §17, CH-05).
  void TestNoTraceShape() {
    TestSupport::TempWorkspace workspace("ae_characters_tracks_shape");
    const fs::path meta = workspace.Content() / "Characters/Shape/1.0.0";
    const fs::path texture = workspace.Content() / "Textures/Shape/1.0.0/page.png";
    fs::create_directories(texture.parent_path());
    EXPECT_TRUE(sf::Image({64, 64}, sf::Color(200, 80, 80)).saveToFile(texture));
    std::ifstream in(texture, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    constexpr int ACTIONS = 71;
    constexpr int FRAMES = 8;
    const std::array<std::string, 8> views = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    Json actions = Json::object();
    Json poses = Json::object();
    Json clips = Json::array();
    Json order = Json::object();
    for (const std::string &view : views) {
      order[view] = {"lower", "upper"};
    }
    // Cada capa con su región por acción, vista y cuadro: 4544 por capa, 13632 en el cuerpo.
    Json regions = Json::object();
    std::array<Json, 3> fragmentPoses = {Json::object(), Json::object(), Json::object()};
    const std::array<std::string, 3> layers = {"full", "lower", "upper"};
    for (int a = 0; a < ACTIONS; ++a) {
      const std::string action = "a" + std::to_string(a);
      actions[action] = action;
      clips.push_back("clips/" + action + ".json");
      WriteJson(meta / ("clips/" + action + ".json"),
                {{"clipId", action}, {"frames", FRAMES}, {"fps", 8}, {"mode", "loop"}, {"mirror", true}, {"entryMarks", Json::array()}, {"marks", Json::array()}});
      for (const std::string &view : views) {
        Json frames = Json::array();
        for (int f = 0; f < FRAMES; ++f) {
          frames.push_back({{"root", {96, 144}}, {"pelvis", {96 + f % 3, 105 + a % 7}}}); // la pelvis cambia con la acción y el cuadro
        }
        poses[action][view] = frames;
        for (std::size_t l = 0; l < layers.size(); ++l) {
          Json ids = Json::array();
          for (int f = 0; f < FRAMES; ++f) {
            const std::string id = layers[l] + "." + action + "." + view + "." + std::to_string(f);
            std::string lower = id;
            std::ranges::transform(lower, lower.begin(), [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
            regions[lower] = {{"page", "page"}, {"rect", {0, 0, 8, 8}}, {"pivot", {4, 7}}};
            ids.push_back(lower);
          }
          fragmentPoses[l][action][view] = ids;
        }
      }
    }
    WriteJson(meta / "rigs/shape.v1.json",
              {{"rigId", "shape.v1"}, {"revision", 1}, {"projection", "topdown"}, {"scale", 1}, {"canvas", {192, 192}}, {"root", {96, 144}}, {"directions", 8},
               {"sockets", {{{"socketId", "root"}}, {{"socketId", "pelvis"}, {"parent", "root"}}}},
               {"layers", {"full", "lower", "upper"}},
               {"order", order},
               {"actions", actions},
               {"poses", poses},
               {"tracks", {{{"trackId", "lower"}, {"layers", {"full", "lower"}}}, {{"trackId", "upper"}, {"layers", {"upper"}}, {"anchor", {{"track", "lower"}, {"socket", "pelvis"}}}}}}});
    Json fragments = Json::array();
    for (std::size_t l = 0; l < layers.size(); ++l) {
      fragments.push_back({{"fragmentId", layers[l]}, {"layer", layers[l]}, {"socket", l == 2 ? "pelvis" : "root"}, {"poses", fragmentPoses[l]}});
    }
    WriteJson(meta / "parts/body.json", {{"partId", "body"}, {"slot", "body"}, {"families", {"human.shape"}}, {"variants", {"standard"}}, {"channels", Json::array()},
                                         {"visibilityEditable", false},
                                         {"representations", {{"2d", {{"mirror", true}, {"hides", Json::array()}, {"regions", regions}, {"fragments", fragments}}}}}});
    WriteJson(meta / "definitions/agent.json", {{"definitionId", "agent"}, {"familyId", "human.shape"},
                                                {"slots", {{{"slot", "body"}, {"required", true}, {"fallback", "body"}, {"accepts", {"body"}}}}},
                                                {"representations", {{"2d", "shape.v1"}}}});
    WriteJson(meta / "catalog.json", {{"schemaVersion", 1}, {"catalogId", "shape"}, {"catalogVersion", "1.0.0"}, {"shared", false}, {"imports", Json::array()},
                                      {"definitions", {"definitions/agent.json"}}, {"parts", {"parts/body.json"}}, {"rigs2d", {"rigs/shape.v1.json"}},
                                      {"clips2d", clips},
                                      {"pages", {{{"pageId", "page"}, {"texture", "Shape/1.0.0/page.png"}, {"width", 64}, {"height", 64}, {"sha256", Sha256Hex(bytes)}}}},
                                      {"migrations", Json::array()}});
    CharacterProblems problems;
    const auto start = std::chrono::steady_clock::now();
    const auto catalog = CharacterCatalog2D::Load(workspace.Content(), SHAPE, problems);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const CharacterPart2D *body = catalog ? catalog->FindArt("body") : nullptr;
    EXPECT_TRUE(body && body->regions.size() == 3u * 4544u && body->fragments.size() == 3 && problems.empty());
    std::printf("  forma de noTrace: %zu regiones validadas en %.2f s\n", body ? body->regions.size() : 0, seconds);
    Print(problems);
    // El torso sigue a la pelvis de las piernas con acciones distintas, en cada vista y cuadro.
    AnimationManager animations;
    CharacterSprite2D agent(catalog, "agent", animations, GROUP);
    EXPECT_TRUE(agent.SetAction("a3") && agent.SetTrackAction("upper", "a40"));
    agent.SetScale(1.5f);
    for (int step = 0; step < FRAMES; ++step) {
      for (const CharacterView view : VIEWS) {
        agent.SetView(view);
        EXPECT_TRUE(agent.Socket("pelvis") && Near(agent.Socket("pelvis", "upper"), *agent.Socket("pelvis")));
      }
      animations.AdvanceGroup(GROUP, 0.125f);
    }
  }

  // Un actor de 5A, sin pistas, se usa igual: la pista única tiene ID vacío y sus marcas también.
  void TestCompatibility() {
    Content content("ae_characters_tracks_compat", {"A", "Common"});
    CharacterProblems problems;
    const auto a = content.Load(A, problems);
    AnimationManager animations;
    CharacterSprite2D settler(a, "settler", animations, GROUP);
    EXPECT_TRUE(settler.Valid() && settler.Tracks().size() == 1 && settler.Tracks()[0].id.empty() && animations.Count() == 1);
    EXPECT_TRUE(settler.SetTrackAction("", "walk") && settler.Action() == "walk" && settler.TrackAction("") == "walk");
    animations.AdvanceGroup(GROUP, 0.25f);
    EXPECT_TRUE(settler.TakeMarks() == (std::vector<CharacterMarkEvent>{{"walk", "step", 2, false, 1, ""}}));
    settler.SetView(CharacterView::E);
    EXPECT_TRUE(settler.Socket("hand.right") && Near(settler.Socket("hand.right", ""), *settler.Socket("hand.right")));
    EXPECT_TRUE(std::ranges::all_of(settler.Fragments(), [](const CharacterDrawFragment &fragment) { return fragment.track.empty(); }));
    Print(problems);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  TestLoad();
  TestClocks();
  TestUnion();
  TestPosture();
  TestValidation();
  TestRegionLimit();
  TestNoTraceShape();
  TestCompatibility();
  return TestSupport::Result();
}
