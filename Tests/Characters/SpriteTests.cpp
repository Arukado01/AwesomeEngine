#include "Graphics/Characters/CharacterSprite2D.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

// Compositor y reloj del Character System (5A.3) sin ventana: un consumidor técnico que muestrea sin dibujar (CH-01, CH-03).
namespace {
  namespace fs = std::filesystem;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES;
  const CharacterCatalogReference A{"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"};
  const CharacterCatalogReference A101{"fixture-a", "1.0.1", "Characters/FixtureA/1.0.1/catalog.json"};
  constexpr AnimationGroup GROUP = 7; // grupo de animación de la escena de prueba

  void Print(const CharacterProblems &problems) {
    for (const CharacterProblem &problem : problems) {
      std::fprintf(stderr, "  %s\n", DescribeCharacterProblem(problem).c_str());
    }
  }

  // Un catálogo de prueba cargado en una carpeta Content propia: A con el paquete Common.
  struct Catalogs {
    TestSupport::TempWorkspace workspace{"ae_characters_sprite"};
    std::shared_ptr<const CharacterCatalog2D> a;
    std::shared_ptr<const CharacterCatalog2D> patch;

    Catalogs() {
      for (const char *root : {"A", "Common"}) {
        fs::copy(FIXTURES / root, workspace.Content(), fs::copy_options::recursive | fs::copy_options::overwrite_existing);
      }
      CharacterProblems problems;
      a = CharacterCatalog2D::Load(workspace.Content(), A, problems);
      patch = CharacterCatalog2D::Load(workspace.Content(), A101, problems);
      Print(problems);
    }
  };

  const CharacterDrawFragment *FindFragment(const std::vector<CharacterDrawFragment> &fragments, std::string_view id) {
    for (const CharacterDrawFragment &fragment : fragments) {
      if (fragment.fragment == id) {
        return &fragment;
      }
    }
    return nullptr;
  }

  bool Near(sf::Vector2f a, sf::Vector2f b) { return std::abs(a.x - b.x) < 0.001f && std::abs(a.y - b.y) < 0.001f; }

  // La apariencia por defecto con algo más en algunos slots.
  CharacterAppearance With(const CharacterSprite2D &sprite, std::initializer_list<std::pair<const char *, CharacterSelection>> slots) {
    CharacterAppearance appearance = sprite.Appearance();
    for (const auto &[slot, selection] : slots) {
      appearance.slots[slot] = selection;
    }
    return appearance;
  }

  const CharacterSelection LANTERN{"lantern01", "standard", {}, true};
  const CharacterSelection HAT{"common:hat01", "standard", {}, true};
  const CharacterSelection HAIR{"short02", "standard", {{"hair", CharacterColor{0x66, 0x44, 0x33, 0xFF}}}, true};
  const CharacterSelection FACE{"face01", "standard", {}, true};

  void TestSelector() {
    // Cuatro sectores de 90 grados desde N; un empate cae en el sentido de las agujas del reloj; sin historia empieza en S.
    CharacterDirectionSelector four(4, 0);
    EXPECT_TRUE(four.Current() == CharacterView::S);
    EXPECT_TRUE(four.Select(0.f) == CharacterView::N && four.Select(44.9f) == CharacterView::N && four.Select(45.f) == CharacterView::E);
    EXPECT_TRUE(four.Select(180.f) == CharacterView::S && four.Select(-90.f) == CharacterView::W && four.Select(720.f + 90.f) == CharacterView::E);
    // Vectores con x hacia E e y hacia S; el vector nulo y un ángulo no finito conservan el último rumbo.
    EXPECT_TRUE(four.Select(sf::Vector2f{0.f, -1.f}) == CharacterView::N && four.Select(sf::Vector2f{-2.f, 0.f}) == CharacterView::W);
    EXPECT_TRUE(four.Select(sf::Vector2f{0.f, 0.f}) == CharacterView::W && four.Select(std::numeric_limits<float>::quiet_NaN()) == CharacterView::W);
    // Histéresis de 10: desde E se conserva mientras la distancia al centro sea menor que 45 + 10; el límite exacto ya cuantiza.
    CharacterDirectionSelector sticky(4, 10);
    EXPECT_TRUE(sticky.Select(90.f) == CharacterView::E && sticky.Select(130.f) == CharacterView::E && sticky.Select(144.9f) == CharacterView::E);
    EXPECT_TRUE(sticky.Select(145.f) == CharacterView::S);
    // Al cambiar de cámara se olvida la histéresis de la anterior: 130 grados es E sin historia, aunque S lo conservaría.
    EXPECT_TRUE(sticky.Select(130.f) == CharacterView::S);
    sticky.ForgetHistory();
    EXPECT_TRUE(sticky.Select(130.f) == CharacterView::E);
    // Ocho sectores de 45 grados.
    CharacterDirectionSelector eight(8, 0);
    EXPECT_TRUE(eight.Select(22.4f) == CharacterView::N && eight.Select(22.5f) == CharacterView::NE && eight.Select(135.f) == CharacterView::SE);
    EXPECT_TRUE(eight.Select(225.f) == CharacterView::SW && eight.Select(337.5f) == CharacterView::N && eight.Select(-45.f) == CharacterView::NW);
    // Una histéresis fuera de rango se limita a menos de medio sector: el selector nunca deja de cuantizar.
    CharacterDirectionSelector clamped(4, 90);
    EXPECT_TRUE(clamped.Select(0.f) == CharacterView::N && clamped.Select(180.f) == CharacterView::S);
  }

  void TestLanternExample() {
    Catalogs catalogs;
    AnimationManager animations;
    CharacterProblems problems;
    CharacterSprite2D sprite(catalogs.a, "settler", animations, GROUP);
    EXPECT_TRUE(sprite.Valid() && sprite.ApplyAppearance(With(sprite, {{"tool.right", LANTERN}}), problems) && sprite.SetAction("walk"));
    // El ejemplo de 04 §4: walk, cuadro 2, vista E, pies en (200,150) a escala 1.
    sprite.SetView(CharacterView::E);
    sprite.SetFeet({200.f, 150.f});
    animations.AdvanceGroup(GROUP, 0.25f);
    EXPECT_TRUE(sprite.Frame() == 2);
    const std::optional<sf::Vector2f> grip = sprite.Socket("hand.right");
    EXPECT_TRUE(grip && Near(*grip, {207.f, 129.f}));
    const CharacterDrawFragment *lantern = FindFragment(sprite.Fragments(), "lantern");
    EXPECT_TRUE(lantern && Near(lantern->position, {204.f, 127.f}) && !lantern->flipped && lantern->rect == (CharacterRect{64, 32, 12, 16}));
    // A escala 2 la escala visual se aplica una sola vez: agarre en pies + 2·(socket − raíz) y esquina en agarre − 2·pivote.
    sprite.SetScale(2.f);
    const CharacterDrawFragment *scaled = FindFragment(sprite.Fragments(), "lantern");
    EXPECT_TRUE(scaled && Near(scaled->position, {208.f, 104.f}) && scaled->scale == 2.f);
    EXPECT_TRUE(sprite.Socket("hand.right") && Near(*sprite.Socket("hand.right"), {214.f, 108.f}));
    Print(problems);
  }

  void TestTwoActors() {
    Catalogs catalogs;
    AnimationManager animations;
    CharacterProblems problems;
    const std::size_t before = animations.Count();
    {
      // Dos actores comparten catálogo; cada uno tiene su reloj y su apariencia.
      CharacterSprite2D first(catalogs.a, "settler", animations, GROUP);
      CharacterSprite2D second(catalogs.a, "settler", animations, GROUP);
      EXPECT_TRUE(animations.Count() == before + 2);
      first.SetAction("walk");
      second.SetAction("attack");
      first.SetView(CharacterView::S);
      second.SetView(CharacterView::S);
      animations.AdvanceGroup(GROUP, 0.25f);
      const std::vector<CharacterDrawFragment> firstBefore = first.Fragments();
      const std::vector<CharacterMarkEvent> firstMarks = first.TakeMarks();
      // Cambiar solo el segundo no toca al primero: ni su apariencia, ni su dibujo, ni sus marcas.
      EXPECT_TRUE(second.ApplyAppearance(With(second, {{"head", HAT}, {"hair", HAIR}}), problems));
      EXPECT_TRUE(first.Fragments() == firstBefore && first.Appearance().slots.size() == 1 && second.Appearance().slots.size() == 3);
      EXPECT_TRUE(first.TakeMarks().empty() && firstMarks.size() == 1 && firstMarks[0].mark == "step");
      EXPECT_TRUE(first.Frame() == 2 && second.Frame() == 2 && first.Action() == "walk" && second.Action() == "attack");
      // Dibujar muchas veces no avanza nada: el mismo cuadro, los mismos fragmentos y ninguna marca nueva.
      for (int i = 0; i < 10; ++i) {
        (void)first.Fragments();
        (void)second.Fragments();
      }
      EXPECT_TRUE(first.Frame() == 2 && first.Fragments() == firstBefore && first.TakeMarks().empty());
    }
    // Un reloj por actor: al destruirlos, el contador de animadores vuelve a su valor inicial.
    EXPECT_TRUE(animations.Count() == before);
    Print(problems);
  }

  void TestMarks() {
    Catalogs catalogs;
    // Varias duraciones de actualización que suman el mismo tiempo alcanzan el mismo cuadro y la misma secuencia de marcas.
    std::vector<std::vector<CharacterMarkEvent>> sequences;
    std::vector<int> frames;
    for (const std::vector<float> &steps : {std::vector<float>{1.f}, std::vector<float>{0.25f, 0.75f}, std::vector<float>(10, 0.1f)}) {
      AnimationManager animations;
      CharacterSprite2D sprite(catalogs.a, "settler", animations, GROUP);
      sprite.SetAction("walk");
      for (const float step : steps) {
        animations.AdvanceGroup(GROUP, step);
      }
      sequences.push_back(sprite.TakeMarks());
      frames.push_back(sprite.Frame());
    }
    EXPECT_TRUE(sequences[0].size() == 2 && sequences[0][0].frame == 2 && sequences[0][1].frame == 6 && !sequences[0][0].entry);
    EXPECT_TRUE(sequences[1] == sequences[0] && sequences[2] == sequences[0] && frames[0] == 0 && frames[1] == 0 && frames[2] == 0);

    AnimationManager animations;
    CharacterSprite2D sprite(catalogs.a, "settler", animations, GROUP);
    // Once: la marca de entrada al empezar, la de cruce una vez, y el último cuadro se queda sin repetir nada.
    sprite.SetAction("attack");
    animations.AdvanceGroup(GROUP, 0.25f);
    animations.AdvanceGroup(GROUP, 1.f);
    animations.AdvanceGroup(GROUP, 1.f);
    std::vector<CharacterMarkEvent> marks = sprite.TakeMarks();
    EXPECT_TRUE(marks.size() == 2 && marks[0].mark == "swing" && marks[0].entry && marks[1].mark == "hit" && marks[1].frame == 2);
    EXPECT_TRUE(sprite.Finished() && sprite.Frame() == 3);
    // Pedir la misma acción no la reinicia; Restart sí, y vuelve a emitir su marca de entrada con otra generación.
    EXPECT_TRUE(sprite.SetAction("attack") && sprite.Finished() && sprite.TakeMarks().empty());
    EXPECT_TRUE(sprite.Restart() && sprite.Frame() == 0 && !sprite.Finished());
    marks = sprite.TakeMarks();
    EXPECT_TRUE(marks.size() == 1 && marks[0].entry && marks[0].generation > 1);
    // En pausa el grupo no avanza ni emite; al reanudar sigue donde estaba.
    animations.SetGroupPaused(GROUP, true);
    animations.AdvanceGroup(GROUP, 1.f);
    EXPECT_TRUE(sprite.Frame() == 0 && sprite.TakeMarks().empty());
    animations.SetGroupPaused(GROUP, false);
    animations.AdvanceGroup(GROUP, 0.25f);
    marks = sprite.TakeMarks();
    EXPECT_TRUE(sprite.Frame() == 2 && marks.size() == 1 && marks[0].mark == "hit");

    // Una interrupción (Hit, Death) descarta las marcas pendientes de la anterior y empieza otra generación; Death se queda al final.
    sprite.SetAction("walk");
    animations.AdvanceGroup(GROUP, 0.25f);
    const std::uint64_t walking = sprite.TakeMarks().front().generation;
    sprite.SetAction("attack");
    EXPECT_TRUE(sprite.SetAction("death"));
    animations.AdvanceGroup(GROUP, 2.f);
    marks = sprite.TakeMarks();
    EXPECT_TRUE(marks.size() == 1 && marks[0].action == "death" && marks[0].mark == "fall" && marks[0].generation == walking + 2);
    EXPECT_TRUE(sprite.Finished() && sprite.Frame() == 2);
    animations.AdvanceGroup(GROUP, 5.f);
    EXPECT_TRUE(sprite.Frame() == 2 && sprite.TakeMarks().empty());
    // Una acción que el rig no tiene se rechaza y deja la que había.
    CharacterProblems problems;
    EXPECT_FALSE(sprite.SetAction("fly", &problems));
    EXPECT_TRUE(sprite.Action() == "death" && !problems.empty() && problems.front().code == "unknown-action");
  }

  void TestMidAction() {
    Catalogs catalogs;
    AnimationManager animations;
    CharacterProblems problems;
    CharacterSprite2D sprite(catalogs.a, "settler", animations, GROUP);
    sprite.ApplyAppearance(With(sprite, {{"tool.right", LANTERN}, {"face", FACE}}), problems);
    sprite.SetFeet({200.f, 150.f});
    sprite.SetView(CharacterView::E);
    // Equipar a mitad de Attack conserva la fase y las marcas.
    sprite.SetAction("attack");
    animations.AdvanceGroup(GROUP, 0.25f);
    EXPECT_TRUE(sprite.Frame() == 2);
    EXPECT_TRUE(sprite.ApplyAppearance(With(sprite, {{"head", HAT}}), problems));
    EXPECT_TRUE(sprite.Frame() == 2 && sprite.Action() == "attack" && sprite.TakeMarks().size() == 2);
    // Orientar a mitad de la acción conserva el cuadro y la mano: en W, reflejo de E, la mano derecha sigue llevando la linterna.
    sprite.SetView(CharacterView::W);
    const std::optional<CharacterViewSource> source = sprite.ResolvedView();
    EXPECT_TRUE(source && source->mirror && source->from == CharacterView::E && sprite.Frame() == 2);
    EXPECT_TRUE(sprite.Socket("hand.right") && Near(*sprite.Socket("hand.right"), {193.f, 129.f}));
    const std::vector<CharacterDrawFragment> &west = sprite.Fragments();
    const CharacterDrawFragment *lantern = FindFragment(west, "lantern");
    const CharacterDrawFragment *body = FindFragment(west, "body");
    // La linterna no se refleja: usa su dibujo de W, en la geometría reflejada y detrás, como dice el orden de W.
    EXPECT_TRUE(lantern && !lantern->flipped && Near(lantern->position, {190.f, 127.f}) && lantern->rect == (CharacterRect{32, 0, 12, 16}));
    EXPECT_TRUE(lantern && body && body->flipped && lantern->depth < body->depth && &west.front() == lantern);
    // El torso reflejado ocupa el hueco simétrico respecto de los pies: en E va de 192 a 208, en W también (es simétrico).
    EXPECT_TRUE(body && Near(body->position, {192.f, 114.f}));
    // De espaldas no se dibuja el rostro; de frente, sí.
    sprite.SetView(CharacterView::N);
    EXPECT_TRUE(!FindFragment(sprite.Fragments(), "face") && FindFragment(sprite.Fragments(), "lantern"));
    sprite.SetView(CharacterView::S);
    EXPECT_TRUE(FindFragment(sprite.Fragments(), "face") != nullptr);
    // El sombrero tapa el pelo mientras se ve; si se oculta, el pelo vuelve.
    sprite.ApplyAppearance(With(sprite, {{"hair", HAIR}}), problems);
    EXPECT_TRUE(FindFragment(sprite.Fragments(), "hat") && !FindFragment(sprite.Fragments(), "hair"));
    CharacterAppearance hidden = sprite.Appearance();
    hidden.slots.at("head").visible = false;
    EXPECT_TRUE(sprite.ApplyAppearance(hidden, problems));
    EXPECT_TRUE(!FindFragment(sprite.Fragments(), "hat") && FindFragment(sprite.Fragments(), "hair"));
    // El pelo lleva su tinte; la linterna, sin canal, blanco.
    const CharacterDrawFragment *hair = FindFragment(sprite.Fragments(), "hair");
    EXPECT_TRUE(hair && hair->color == (CharacterColor{0x66, 0x44, 0x33, 0xFF}) && FindFragment(sprite.Fragments(), "lantern")->color == CharacterColor{});
    // El pivote del pelo no está centrado (5 de 12): en W, reflejo de E, pasa a 7 y el pelo cae en el hueco simétrico respecto de los pies.
    sprite.SetView(CharacterView::E);
    const CharacterDrawFragment *eastHair = FindFragment(sprite.Fragments(), "hair");
    EXPECT_TRUE(eastHair && !eastHair->flipped && Near(eastHair->position, {197.f, 108.f}));
    sprite.SetView(CharacterView::W);
    const CharacterDrawFragment *westHair = FindFragment(sprite.Fragments(), "hair");
    EXPECT_TRUE(westHair && westHair->flipped && Near(westHair->position, {191.f, 108.f}));
    Print(problems);
  }

  void TestHiddenLayer() {
    // El orden de capas de la vista decide qué se ve aunque la pieza tenga arte: en esta copia, N no dibuja la capa de la linterna.
    Catalogs catalogs;
    const fs::path rig = catalogs.workspace.Content() / "Characters/FixtureA/1.0.0/rigs/small.v1.json";
    nlohmann::json json;
    {
      std::ifstream in(rig);
      json = nlohmann::json::parse(in);
    }
    json["order"]["N"] = {"torso", "hair", "head.top"};
    std::ofstream(rig, std::ios::binary | std::ios::trunc) << json.dump(2) << "\n";
    CharacterProblems problems;
    const auto hidden = CharacterCatalog2D::Load(catalogs.workspace.Content(), A, problems);
    Print(problems);
    if (!hidden) {
      EXPECT_TRUE(false);
      return;
    }
    AnimationManager animations;
    CharacterSprite2D sprite(hidden, "settler", animations, GROUP);
    EXPECT_TRUE(sprite.ApplyAppearance(With(sprite, {{"tool.right", LANTERN}}), problems) && sprite.SetAction("idle"));
    sprite.SetView(CharacterView::N);
    EXPECT_TRUE(!FindFragment(sprite.Fragments(), "lantern") && FindFragment(sprite.Fragments(), "body"));
    sprite.SetView(CharacterView::S);
    EXPECT_TRUE(FindFragment(sprite.Fragments(), "lantern") != nullptr);
  }

  void TestEightDirections() {
    Catalogs catalogs;
    AnimationManager animations;
    CharacterSprite2D scout(catalogs.a, "scout", animations, GROUP);
    scout.SetAction("idle");
    // Rumbo de 135 grados: SE autorada; 225: SW, reflejo de SE, con el torso girado.
    scout.SetHeading(135.f);
    EXPECT_TRUE(scout.RequestedView() == CharacterView::SE && scout.ResolvedView() && scout.ResolvedView()->Authored());
    scout.SetHeading(225.f);
    const std::optional<CharacterViewSource> source = scout.ResolvedView();
    EXPECT_TRUE(scout.RequestedView() == CharacterView::SW && source && source->mirror && source->from == CharacterView::SE);
    const CharacterDrawFragment *body = FindFragment(scout.Fragments(), "body");
    EXPECT_TRUE(body && body->flipped);
    // Las ocho salidas se resuelven: cinco autoradas y tres por espejo.
    int mirrored = 0;
    for (std::size_t view = 0; view < CHARACTER_VIEW_COUNT; ++view) {
      scout.SetView(static_cast<CharacterView>(view));
      const std::optional<CharacterViewSource> resolved = scout.ResolvedView();
      EXPECT_TRUE(resolved.has_value() && !scout.Fragments().empty());
      mirrored += resolved && resolved->mirror ? 1 : 0;
    }
    EXPECT_TRUE(mirrored == 3);
  }

  void TestAppearanceRules() {
    Catalogs catalogs;
    AnimationManager animations;
    CharacterProblems problems;
    CharacterSprite2D sprite(catalogs.a, "settler", animations, GROUP);
    sprite.SetAction("idle");
    const CharacterAppearance before = sprite.Appearance();
    // Una apariencia inviable da su error y deja la anterior: de otro catálogo, de otra definición o con una pieza que no admite.
    CharacterAppearance foreign = before;
    foreign.catalogId = "fixture-b";
    EXPECT_FALSE(sprite.ApplyAppearance(foreign, problems));
    CharacterAppearance other = before;
    other.definition = "scout";
    EXPECT_FALSE(sprite.ApplyAppearance(other, problems));
    CharacterAppearance wrong = before;
    wrong.slots["hair"] = LANTERN;
    EXPECT_FALSE(sprite.ApplyAppearance(wrong, problems));
    EXPECT_TRUE(sprite.Appearance() == before && problems.size() == 3 && problems[0].code == "foreign-catalog" &&
                problems[1].code == "definition-change" && problems[2].code == "incompatible-part");
    // Una definición sin rig 2D o que no existe deja el actor sin validar y sin animador.
    const std::size_t count = animations.Count();
    CharacterSprite2D ghost(catalogs.a, "ghost", animations, GROUP);
    EXPECT_TRUE(!ghost.Valid() && animations.Count() == count && !ghost.SetAction("idle") && ghost.Fragments().empty());
  }

  void TestSaveAndRevisions() {
    Catalogs catalogs;
    AnimationManager animations;
    CharacterProblems problems;
    if (!catalogs.a || !catalogs.patch) {
      EXPECT_TRUE(false);
      return;
    }
    // Guardar y cargar conserva las selecciones: el actor reconstruido dibuja lo mismo en el mismo estado (CH-01).
    CharacterSprite2D original(catalogs.a, "settler", animations, GROUP);
    original.ApplyAppearance(With(original, {{"tool.right", LANTERN}, {"hair", HAIR}, {"face", FACE}}), problems);
    const std::string saved = original.Appearance().ToText();
    const std::optional<CharacterAppearance> loaded = CharacterAppearance::FromJson(nlohmann::json::parse(saved), "slot", problems);
    CharacterSprite2D restored(catalogs.a, "settler", animations, GROUP);
    EXPECT_TRUE(loaded && restored.ApplyAppearance(*loaded, problems));
    // La revisión compatible 1.0.1 recoloca las regiones; la apariencia migrada solo cambia su versión (REP-01).
    CharacterMigrationReport report;
    const std::optional<CharacterAppearance> migrated =
        MigrateCharacterAppearance(original.Appearance(), catalogs.patch->Migrations(), catalogs.patch->Model(), report, problems);
    CharacterSprite2D patched(catalogs.patch, "settler", animations, GROUP);
    EXPECT_TRUE(migrated && migrated->catalogVersion == "1.0.1" && patched.ApplyAppearance(*migrated, problems));
    for (CharacterSprite2D *sprite : {&original, &restored, &patched}) {
      sprite->SetAction("walk");
      sprite->SetFeet({100.f, 80.f});
    }
    animations.AdvanceGroup(GROUP, 0.5f);
    int relocated = 0;
    for (const CharacterView view : {CharacterView::E, CharacterView::W, CharacterView::N, CharacterView::S}) {
      for (CharacterSprite2D *sprite : {&original, &restored, &patched}) {
        sprite->SetView(view);
      }
      EXPECT_TRUE(original.Fragments() == restored.Fragments() && original.Frame() == 4);
      // Con la revisión nueva, los mismos fragmentos en el mismo sitio y con el mismo giro; solo cambian las regiones.
      const std::vector<CharacterDrawFragment> &before = original.Fragments();
      const std::vector<CharacterDrawFragment> &after = patched.Fragments();
      bool same = before.size() == after.size() && !before.empty();
      for (std::size_t i = 0; same && i < before.size(); ++i) {
        same = before[i].fragment == after[i].fragment && before[i].layer == after[i].layer && Near(before[i].position, after[i].position) &&
               before[i].flipped == after[i].flipped && before[i].color == after[i].color;
        relocated += before[i].rect == after[i].rect ? 0 : 1;
      }
      EXPECT_TRUE(same);
    }
    EXPECT_TRUE(relocated > 0);
    Print(problems);
  }} // namespace

int main() {
  TestSelector();
  TestLanternExample();
  TestTwoActors();
  TestMarks();
  TestMidAction();
  TestHiddenLayer();
  TestEightDirections();
  TestAppearanceRules();
  TestSaveAndRevisions();
  return TestSupport::Result();
}
