#include "Managers/AnimationManager.h"
#include "Scene/Document/DocumentWorld.h"
#include "TestSupport.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

// Nivel en ejecución sin ventana.
namespace {
  using Doc = SceneDocument;
  using World = DocumentWorld;

  std::vector<std::string> journal; // lo que hacen los comportamientos y las reglas, en orden

  void Note(std::string line) { journal.push_back(std::move(line)); }

  bool Logged(const std::vector<std::string> &expected) {
    if (journal == expected) {
      return true;
    }
    std::printf("  journal:");
    for (const std::string &line : journal) {
      std::printf(" [%s]", line.c_str());
    }
    std::printf("\n");
    return false;
  }

  // Anota cada llamada y, con watch, el cuadro.
  class Recorder : public World::Behavior {
  private:
    std::string watch;
    const AnimationManager *animations;

  public:
    Recorder(const World::Params &params, const AnimationManager *animations)
        : watch(std::get<std::string>(params.at("watch"))), animations(animations) {}

    void Start(World &, World::Instance &self) override { Note("start " + self.object.name); }

    void Update(World &world, World::Instance &self, float) override {
      std::string line = "update " + self.object.name;
      if (const World::Instance *watched = watch.empty() ? nullptr : world.FindByName(watch)) {
        const SpriteAnimator *animator = animations->Get(watched->animation);
        line += " sees frame " + std::to_string(animator ? animator->CurrentFrame(4) : -1);
      }
      Note(line);
    }

    void OnTriggerEnter(World &, World::Instance &self, World::Instance &other) override { Note("enter " + self.object.name + " " + other.object.name); }

    void OnTriggerExit(World &, World::Instance &self, World::Instance &other) override { Note("exit " + self.object.name + " " + other.object.name); }
  };

  // Mueve su objeto en x a velocidad constante.
  class Mover : public World::Behavior {
  private:
    double speed;

  public:
    explicit Mover(const World::Params &params) : speed(std::get<double>(params.at("speed"))) {}

    void Update(World &, World::Instance &self, float deltaTime) override { self.object.transform.position[0] += speed * deltaTime; }
  };

  // Pide alta, baja y cambio de nivel en su Update.
  class Director : public World::Behavior {
  private:
    std::string victim;
    bool done = false;

  public:
    explicit Director(const World::Params &params) : victim(std::get<std::string>(params.at("victim"))) {}

    void Update(World &world, World::Instance &, float) override {
      if (done) {
        return;
      }
      done = true;
      Doc::Object coin;
      coin.name = "Moneda";
      coin.layer = "mundo";
      coin.components.push_back(Doc::Behavior{"Recorder", {}});
      Doc::Problems problems;
      const int id = world.Spawn(coin, problems);
      Note("spawn " + std::to_string(id) + (world.Find(id) ? " now" : " later"));
      if (World::Instance *target = world.FindByName(victim)) {
        world.Destroy(target->Id());
        Note("destroy " + victim + (world.Find(target->Id()) ? " later" : " now"));
      }
      world.ChangeLevel("Second");
    }
  };

  // Crea un prefab en su primer Update.
  class Builder : public World::Behavior {
  private:
    const Doc &prefab;
    bool undo;
    bool done = false;

  public:
    Builder(const Doc &prefab, const World::Params &params) : prefab(prefab), undo(std::get<bool>(params.at("undo"))) {}

    void Update(World &world, World::Instance &, float) override {
      if (done) {
        return;
      }
      done = true;
      Doc::Problems problems;
      const int id = world.SpawnPrefab(prefab, "Torre.json", {300, 40}, std::nullopt, problems);
      Note("prefab " + std::to_string(id) + (world.Find(id) ? " now" : " later"));
      if (undo) {
        world.Destroy(id);
      }
    }
  };

  void RegisterAll(World &world, const AnimationManager *animations) {
    world.Register("Recorder", {{"watch", World::ParameterType::Text, std::string()}},
                   [animations](const World::Params &params) { return std::make_unique<Recorder>(params, animations); });
    world.Register("Mover", {{"speed", World::ParameterType::Number, 100.0, -1000, 1000}},
                   [](const World::Params &params) { return std::make_unique<Mover>(params); });
    world.Register("Director", {{"victim", World::ParameterType::Text, std::string()}},
                   [](const World::Params &params) { return std::make_unique<Director>(params); });
    world.Register("Counter", {{"lives", World::ParameterType::Integer, 3.0, 0, 9}, {"loud", World::ParameterType::Bool, false}},
                   [](const World::Params &) { return std::make_unique<World::Behavior>(); });
  }

  Doc Parse(const char *text) {
    const Doc::ReadResult read = Doc::Parse(text, "Level.json");
    for (const Doc::Problem &problem : read.problems) {
      std::printf("  %s\n", Doc::Describe(problem).c_str());
    }
    EXPECT_TRUE(read && read.document);
    return read.document.value_or(Doc{});
  }

  bool Has(const Doc::Problems &problems, std::string_view code, std::string_view field) {
    return std::ranges::any_of(problems, [&](const Doc::Problem &problem) { return problem.code == code && problem.field == field; });
  }

  // Nivel con grabadores, un sprite animado y un disparador.
  const char *const ORDER_LEVEL = R"({
    "schemaVersion": 1, "name": "Order", "nextId": 6,
    "layers": [{"id": "mundo", "order": 0}],
    "objects": [
      {"id": 1, "name": "A", "layer": "mundo", "components": [{"type": "behavior", "id": "Recorder", "params": {"watch": "Reloj"}}]},
      {"id": 2, "name": "B", "layer": "mundo", "components": [{"type": "behavior", "id": "Recorder"}]},
      {"id": 3, "name": "Reloj", "layer": "mundo", "components": [
        {"type": "sprite", "texture": "Reloj.png"},
        {"type": "animation", "frames": 4, "fps": 10, "columns": 4, "frameSize": [8, 8]}]},
      {"id": 4, "name": "Caja", "layer": "mundo", "transform": {"position": [0, 0]}, "components": [
        {"type": "collider", "box": [0, 0, 10, 10]},
        {"type": "behavior", "id": "Mover", "params": {"speed": 100}},
        {"type": "behavior", "id": "Recorder"}]},
      {"id": 5, "name": "Meta", "layer": "mundo", "transform": {"position": [25, 0]}, "components": [
        {"type": "collider", "box": [0, 0, 10, 10], "trigger": true},
        {"type": "behavior", "id": "Recorder"}]}
    ]})";

  // Orden fijo de una actualización.
  void TestUpdateOrder() {
    std::printf("update order\n");
    AnimationManager animations;
    World world(&animations, 7);
    RegisterAll(world, &animations);
    journal.clear();
    Doc::Problems problems;
    EXPECT_TRUE(world.Load(Parse(ORDER_LEVEL), "Level.json", problems) && !Doc::HasErrors(problems)); // avisos por Recorder sin "watch"
    EXPECT_TRUE(Logged({"start A", "start B", "start Caja", "start Meta"}));
    EXPECT_TRUE(animations.Count() == 1);

    // En el primer paso la caja aún no toca la meta.
    journal.clear();
    const auto rules = [&] {
      const SpriteAnimator *animator = animations.Get(world.FindByName("Reloj")->animation);
      Note("rules see frame " + std::to_string(animator ? animator->CurrentFrame(4) : -1));
    };
    world.Update(0.1f, rules);
    EXPECT_TRUE(Logged({"update A sees frame 0", "update B", "update Caja", "update Meta", "rules see frame 1"}));
    EXPECT_TRUE(world.TriggerEvents().empty());

    // En el segundo paso entra antes de las reglas.
    journal.clear();
    world.Update(0.1f, rules);
    EXPECT_TRUE(Logged({"update A sees frame 1", "update B", "update Caja", "update Meta", "enter Meta Caja", "enter Caja Meta", "rules see frame 2"}));
    EXPECT_TRUE((world.TriggerEvents() == std::vector<World::TriggerEvent>{{5, 4, true}}));
  }

  // Una entrada y una salida por cruce.
  void TestTriggers() {
    std::printf("triggers\n");
    AnimationManager animations;
    World world(&animations, 7);
    RegisterAll(world, &animations);
    const char *const level = R"({
      "schemaVersion": 1, "name": "Cross", "nextId": 4,
      "layers": [{"id": "mundo", "order": 0}],
      "objects": [
        {"id": 1, "name": "Caja", "layer": "mundo", "components": [
          {"type": "collider", "box": [0, 0, 10, 10]}, {"type": "behavior", "id": "Mover", "params": {"speed": 50}}]},
        {"id": 2, "name": "Meta", "layer": "mundo", "transform": {"position": [30, 0]}, "components": [
          {"type": "collider", "box": [0, 0, 20, 10], "trigger": true}, {"type": "behavior", "id": "Recorder"}]},
        {"id": 3, "name": "Zona", "layer": "mundo", "transform": {"position": [35, 0]}, "components": [
          {"type": "collider", "box": [0, 0, 5, 5], "trigger": true}]}
      ]})";
    Doc::Problems problems;
    EXPECT_TRUE(world.Load(Parse(level), "Level.json", problems));
    journal.clear();
    int enters = 0;
    int exits = 0;
    // La caja entra y sale de la meta a 50 px/s.
    for (int step = 0; step < 20; ++step) {
      world.Update(0.1f);
      for (const World::TriggerEvent &event : world.TriggerEvents()) {
        (event.entered ? enters : exits) += 1;
        EXPECT_TRUE(event.trigger == 2 || event.trigger == 3);
        EXPECT_TRUE(event.other == 1); // la zona y la meta no se notan entre sí
      }
    }
    EXPECT_TRUE(enters == 2 && exits == 2); // meta y zona, una vez cada una
    std::erase_if(journal, [](const std::string &line) { return line.starts_with("update"); }); // la meta anota cada paso
    EXPECT_TRUE(Logged({"enter Meta Caja", "exit Meta Caja"}));
    std::printf("  enters %d, exits %d\n", enters, exits);
  }

  // Altas, bajas y cambio de nivel se aplican al final.
  void TestDeferred() {
    std::printf("deferred changes\n");
    AnimationManager animations;
    World world(&animations, 7);
    RegisterAll(world, &animations);
    const char *const level = R"({
      "schemaVersion": 1, "name": "Deferred", "nextId": 10,
      "layers": [{"id": "mundo", "order": 0}],
      "objects": [
        {"id": 1, "name": "Jefe", "layer": "mundo", "components": [{"type": "behavior", "id": "Director", "params": {"victim": "Padre"}}]},
        {"id": 2, "name": "Padre", "layer": "mundo", "components": [{"type": "behavior", "id": "Recorder"}]},
        {"id": 3, "name": "Hijo", "parent": 2, "layer": "mundo", "components": [
          {"type": "sprite", "texture": "Hijo.png"},
          {"type": "animation", "frames": 2, "fps": 4, "columns": 2, "frameSize": [4, 4]},
          {"type": "behavior", "id": "Recorder"}]},
        {"id": 4, "name": "Otro", "layer": "mundo", "components": [{"type": "behavior", "id": "Recorder"}]}
      ]})";
    Doc::Problems problems;
    EXPECT_TRUE(world.Load(Parse(level), "Level.json", problems));
    EXPECT_TRUE(animations.Count() == 1);
    journal.clear();
    world.Update(0.1f, [&] { Note(std::string("rules: Padre ") + (world.FindByName("Padre") ? "still there" : "gone")); });
    // Altas y bajas esperan al final del frame.
    EXPECT_TRUE(Logged({"spawn 10 later", "destroy Padre later", "update Otro", "rules: Padre still there", "start Moneda"}));
    EXPECT_TRUE(!world.Find(2) && !world.Find(3) && world.Find(4) && world.Find(10));
    EXPECT_TRUE(animations.Count() == 0); // el animador del hijo se soltó con él
    EXPECT_TRUE(world.Instances().back()->object.name == "Moneda" && world.Document().nextId == 10);
    EXPECT_TRUE(world.TakeLevelChange() == std::optional<std::string>("Second") && !world.TakeLevelChange());

    // Fuera de una actualización, en el acto.
    journal.clear();
    Doc::Object extra;
    extra.name = "Extra";
    extra.layer = "mundo";
    extra.components.push_back(Doc::Behavior{"Recorder", {}});
    const int id = world.Spawn(extra, problems);
    EXPECT_TRUE(id == 11 && world.Find(id) && Logged({"start Extra"}));
    world.Destroy(id);
    EXPECT_TRUE(!world.Find(id));

    // Un alta inválida no entra y dice por qué.
    Doc::Object lost;
    lost.name = "Perdida";
    lost.layer = "cielo";
    lost.parent = 99;
    Doc::Problems why;
    EXPECT_TRUE(world.Spawn(lost, why) == 0);
    EXPECT_TRUE(Has(why, "unknown-layer", "objects[0].layer") && Has(why, "unknown-parent", "objects[0].parent"));
  }

  // Un nivel con errores no sustituye al cargado.
  void TestCheck() {
    std::printf("behaviors and parameters\n");
    AnimationManager animations;
    World world(&animations, 7);
    RegisterAll(world, &animations);
    Doc::Problems problems;
    EXPECT_TRUE(world.Load(Parse(ORDER_LEVEL), "Level.json", problems));
    const char *const wrong = R"({
      "schemaVersion": 1, "name": "Wrong", "nextId": 3,
      "layers": [{"id": "mundo", "order": 0}],
      "objects": [
        {"id": 1, "name": "X", "layer": "mundo", "components": [{"type": "behavior", "id": "Flyer"}]},
        {"id": 2, "name": "Y", "layer": "mundo", "components": [
          {"type": "behavior", "id": "Counter", "params": {"lives": 2.5, "loud": 1, "color": "red"}},
          {"type": "behavior", "id": "Mover", "params": {"speed": 5000}}]}
      ]})";
    Doc::Problems found;
    EXPECT_FALSE(world.Load(Parse(wrong), "Wrong.json", found));
    EXPECT_TRUE(Has(found, "unknown-behavior", "objects[0].components[0].id"));
    EXPECT_TRUE(Has(found, "invalid-parameter", "objects[1].components[0].params.lives"));
    EXPECT_TRUE(Has(found, "invalid-parameter", "objects[1].components[0].params.loud"));
    EXPECT_TRUE(Has(found, "unknown-parameter", "objects[1].components[0].params.color"));
    EXPECT_TRUE(Has(found, "out-of-range", "objects[1].components[1].params.speed"));
    for (const Doc::Problem &problem : found) {
      std::printf("  %s\n", Doc::Describe(problem).c_str());
    }
    EXPECT_TRUE(world.Document().name == "Order" && world.FindByName("Caja")); // el nivel cargado sigue

    // Un parámetro que falta toma su valor por defecto.
    const char *const quiet = R"({
      "schemaVersion": 1, "name": "Quiet", "nextId": 2,
      "layers": [{"id": "mundo", "order": 0}],
      "objects": [{"id": 1, "name": "Z", "layer": "mundo", "components": [{"type": "behavior", "id": "Mover"}]}]})";
    Doc::Problems warnings;
    EXPECT_TRUE(world.Load(Parse(quiet), "Quiet.json", warnings));
    EXPECT_TRUE(warnings.size() == 1 && warnings[0].warning && Has(warnings, "missing-parameter", "objects[0].components[0].params.speed"));
    world.Update(0.5f);
    EXPECT_NEAR(world.FindByName("Z")->object.transform.position[0], 50, 1e-9); // 100 px/s por defecto

    // El registro rechaza errores al construir el juego.
    bool repeated = false;
    try {
      world.Register("Mover", {}, [](const World::Params &) { return std::make_unique<World::Behavior>(); });
    } catch (const std::invalid_argument &) {
      repeated = true;
    }
    bool mismatched = false;
    try {
      world.Register("Bad", {{"lives", World::ParameterType::Integer, std::string("three")}}, [](const World::Params &) { return nullptr; });
    } catch (const std::invalid_argument &) {
      mismatched = true;
    }
    EXPECT_TRUE(repeated && mismatched);
    EXPECT_TRUE((world.Registered() == std::vector<std::string>{"Counter", "Director", "Mover", "Recorder"}));
    EXPECT_TRUE(world.Declaration("Mover") && world.Declaration("Mover")->front().name == "speed" && !world.Declaration("Flyer"));
  }

  // El hijo compone su transformación con la del padre.
  void TestTransforms() {
    std::printf("transforms\n");
    World world;
    RegisterAll(world, nullptr);
    const char *const level = R"({
      "schemaVersion": 1, "name": "Tree", "nextId": 3,
      "layers": [{"id": "mundo", "order": 0}],
      "objects": [
        {"id": 2, "name": "Hijo", "parent": 1, "layer": "mundo", "transform": {"position": [10, 0]}, "components": [
          {"type": "collider", "box": [-1, -1, 2, 2]}]},
        {"id": 1, "name": "Padre", "layer": "mundo", "transform": {"position": [100, 100], "rotation": 90, "scale": [2, 2]}}
      ]})";
    Doc::Problems problems;
    EXPECT_TRUE(world.Load(Parse(level), "Level.json", problems)); // Parse avisa del giro de la caja del hijo
    const World::Instance *child = world.Find(2);
    EXPECT_TRUE(child != nullptr);
    if (!child) {
      return;
    }
    // Un hijo girado 90 grados y escalado por 2.
    EXPECT_NEAR(child->Position().x, 100, 1e-3);
    EXPECT_NEAR(child->Position().y, 120, 1e-3);
    const std::optional<sf::FloatRect> box = child->Box();
    EXPECT_TRUE(box.has_value());
    if (box) {
      EXPECT_NEAR(box->position.x, 98, 1e-3);
      EXPECT_NEAR(box->position.y, 118, 1e-3);
      EXPECT_NEAR(box->size.x, 4, 1e-3);
      EXPECT_NEAR(box->size.y, 4, 1e-3);
    }
  }

  // Orden de dibujo, cámara y búsquedas.
  void TestQueries() {
    std::printf("draw order and queries\n");
    World world;
    RegisterAll(world, nullptr);
    const char *const level = R"({
      "schemaVersion": 1, "name": "Draw", "nextId": 7,
      "layers": [{"id": "mundo", "order": 10}, {"id": "fondo", "order": 0}, {"id": "oculta", "order": 5, "visible": false}],
      "objects": [
        {"id": 1, "name": "Delante", "layer": "mundo", "order": 1},
        {"id": 2, "name": "Detras", "layer": "mundo", "order": 0},
        {"id": 3, "name": "Cielo", "layer": "fondo"},
        {"id": 4, "name": "Fantasma", "layer": "oculta"},
        {"id": 5, "name": "Camara", "layer": "mundo", "components": [{"type": "camera", "size": [320, 240], "primary": true}]},
        {"id": 6, "name": "Salida", "layer": "mundo", "components": [{"type": "marker", "kind": "exit"}]}
      ]})";
    Doc::Problems problems;
    EXPECT_TRUE(world.Load(Parse(level), "Level.json", problems));
    std::vector<int> ids;
    for (const World::Instance *instance : world.DrawOrder()) {
      ids.push_back(instance->Id());
    }
    EXPECT_TRUE((ids == std::vector<int>{3, 2, 5, 6, 1}));
    EXPECT_TRUE(world.PrimaryCamera() && world.PrimaryCamera()->Id() == 5);
    EXPECT_TRUE(world.FindByName("Cielo") && world.FindByName("Cielo")->Id() == 3 && !world.FindByName("Nadie"));
    const std::vector<World::Instance *> exits = world.FindByMarker("exit");
    EXPECT_TRUE(exits.size() == 1 && exits[0]->Id() == 6 && world.FindByMarker("goal").empty());
  }

  // Prefab con un hijo antes que el padre.
  const char *const TOWER = R"({
    "schemaVersion": 1, "name": "Torre", "nextId": 4,
    "layers": [{"id": "mundo", "order": 0}, {"id": "techo", "order": 5}],
    "objects": [
      {"id": 3, "name": "Bandera", "parent": 2, "layer": "mundo", "transform": {"position": [5, 0]},
       "components": [{"type": "behavior", "id": "Recorder"}]},
      {"id": 1, "name": "Torre", "layer": "mundo", "transform": {"position": [0, 0], "scale": [2, 2]},
       "components": [{"type": "collider", "box": [-4, -4, 8, 8]}, {"type": "behavior", "id": "Recorder"}]},
      {"id": 2, "name": "Almena", "parent": 1, "layer": "techo", "transform": {"position": [0, -10]},
       "components": [{"type": "behavior", "id": "Recorder"}]}
    ]})";

  // Un prefab entra entero con IDs nuevos.
  void TestPrefabs() {
    std::printf("prefabs\n");
    AnimationManager animations;
    World world(&animations, 7);
    RegisterAll(world, &animations);
    const Doc tower = Parse(TOWER);
    world.Register("Builder", {{"undo", World::ParameterType::Bool, false}},
                   [&tower](const World::Params &params) { return std::make_unique<Builder>(tower, params); });
    EXPECT_TRUE(World::CheckPrefab(tower, "Torre.json").empty());
    const char *const level = R"({
      "schemaVersion": 1, "name": "Obra", "nextId": 5,
      "layers": [{"id": "mundo", "order": 0}],
      "objects": [
        {"id": 1, "name": "Obrero", "layer": "mundo", "components": [{"type": "behavior", "id": "Builder"}]},
        {"id": 4, "name": "Deshacedor", "layer": "mundo", "components": [{"type": "behavior", "id": "Builder", "params": {"undo": true}}]}
      ]})";
    Doc::Problems problems;
    EXPECT_TRUE(world.Load(Parse(level), "Level.json", problems));

    // Fuera de Update se crea en el acto.
    journal.clear();
    Doc::Problems found;
    const int first = world.SpawnPrefab(tower, "Torre.json", {100, 50}, std::nullopt, found);
    EXPECT_TRUE(first == 5 && world.Find(5) && world.Find(6) && world.Find(7) && world.Find(5)->object.name == "Torre");
    EXPECT_TRUE(world.Find(6)->object.parent == std::optional<int>(5) && world.Find(7)->object.parent == std::optional<int>(6));
    EXPECT_TRUE(world.Find(6)->object.layer == "mundo" && Has(found, "unknown-layer", "objects[2].layer") && !Doc::HasErrors(found));
    const sf::Vector2f flag = world.Find(7)->Position(); // (100, 50) + 2 x ((0, -10) + (5, 0))
    EXPECT_NEAR(flag.x, 110.0, 1e-4);
    EXPECT_NEAR(flag.y, 30.0, 1e-4);
    EXPECT_TRUE(Logged({"start Torre", "start Almena", "start Bandera"})); // cada hijo arranca con su padre ya en el nivel
    // Otra instancia con IDs nuevos.
    EXPECT_TRUE(world.SpawnPrefab(tower, "Torre.json", {200, 50}, std::nullopt, found) == 8 && world.Find(10) && world.Document().nextId == 5);

    // Dentro de Update, la baja descarta el prefab entero.
    journal.clear();
    world.Update(0.1f);
    EXPECT_TRUE(Logged({"prefab 11 later", "prefab 14 later", "update Torre", "update Almena", "update Bandera", "update Torre", "update Almena",
                        "update Bandera", "start Torre", "start Almena", "start Bandera"}));
    EXPECT_TRUE(world.Find(11) && world.Find(13) && world.Find(12)->object.parent == std::optional<int>(11));
    EXPECT_TRUE(!world.Find(14) && !world.Find(15) && !world.Find(16) && world.Instances().size() == 11);
    world.Destroy(5); // la raíz se lleva a sus hijos
    EXPECT_TRUE(!world.Find(5) && !world.Find(6) && !world.Find(7) && world.Find(8));

    // Bajo un padre la posición se compone.
    Doc::Problems why;
    const int child = world.SpawnPrefab(tower, "Torre.json", {10, 0}, 8, why);
    EXPECT_TRUE(child != 0 && world.Find(child) && world.Find(child)->object.parent == std::optional<int>(8));
    EXPECT_NEAR(world.Find(child)->Position().x, 220.0, 1e-4);

    // Lo que no es un prefab no crea nada.
    Doc twoRoots = tower;
    twoRoots.objects[0].parent.reset();
    why.clear();
    EXPECT_TRUE(world.SpawnPrefab(twoRoots, "Torre.json", {0, 0}, std::nullopt, why) == 0 && Has(why, "prefab-roots", "objects"));
    Doc withCamera = tower;
    withCamera.objects[1].components.push_back(Doc::Camera{{100, 100}, true});
    why.clear();
    EXPECT_TRUE(world.SpawnPrefab(withCamera, "Torre.json", {0, 0}, std::nullopt, why) == 0 &&
                Has(why, "prefab-primary-camera", "objects[1].components[2].primary"));
    Doc ghost = tower;
    ghost.objects[2].components.push_back(Doc::Behavior{"Ghost", {}});
    why.clear();
    const std::size_t before = world.Instances().size();
    EXPECT_TRUE(world.SpawnPrefab(ghost, "Torre.json", {0, 0}, std::nullopt, why) == 0 && Has(why, "unknown-behavior", "objects[2].components[1].id"));
    EXPECT_TRUE(world.Instances().size() == before);
    why.clear();
    EXPECT_TRUE(world.SpawnPrefab(tower, "Torre.json", {0, 0}, 99, why) == 0 && Has(why, "unknown-parent", ""));
    World empty(&animations, 8);
    why.clear();
    EXPECT_TRUE(empty.SpawnPrefab(tower, "Torre.json", {0, 0}, std::nullopt, why) == 0 && Has(why, "no-level", ""));
    world.Clear();
    EXPECT_TRUE(animations.Count() == 0);
    std::printf("  instances after the prefabs: %zu\n", before);
  }

  // Veinte cargas dejan el gestor como estaba.
  void TestCounters() {
    std::printf("counters\n");
    AnimationManager animations;
    World world(&animations, 7);
    RegisterAll(world, &animations);
    const Doc level = Parse(ORDER_LEVEL);
    for (int cycle = 0; cycle < 20; ++cycle) {
      Doc::Problems problems;
      EXPECT_TRUE(world.Load(level, "Level.json", problems));
      world.Update(0.016f);
      world.Clear();
    }
    EXPECT_TRUE(animations.Count() == 0 && world.Instances().empty() && !world.Loaded());
    std::printf("  animators after 20 loads: %zu\n", animations.Count());
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  TestUpdateOrder();
  TestTriggers();
  TestDeferred();
  TestCheck();
  TestTransforms();
  TestQueries();
  TestPrefabs();
  TestCounters();
  return TestSupport::Result();
}
