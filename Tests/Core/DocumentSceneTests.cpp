#include "Scene/Document/DocumentScene.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/RenderWindow.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

// Escena documental con ventana: carga, dibujo por capas con cámara, veinte entradas y salidas
// un disparador que se cruza, diagnósticos que dejan la pantalla del error y el nivel inicial de la plantilla scene-doc@1.
namespace {
  namespace fs = std::filesystem;
  using Doc = SceneDocument;

  // Lo que hacen los comportamientos y el juego de prueba.
  struct Counts {
    int starts = 0;
    int updates = 0;
    int enters = 0;
    int exits = 0;
    int sounds = 0;
    int rules = 0;
    int levelStarts = 0;
  };
  Counts counts;

  // Avanza su objeto step píxeles por actualización (el reloj del motor no corre en la prueba) y cuenta lo que le pasa.
  class Probe : public DocumentWorld::Behavior {
  private:
    DocumentScene &scene;
    double step;

  public:
    Probe(DocumentScene &scene, const DocumentWorld::Params &params) : scene(scene), step(std::get<double>(params.at("step"))) {}

    void Start(DocumentWorld &, DocumentWorld::Instance &) override { ++counts.starts; }

    void Update(DocumentWorld &, DocumentWorld::Instance &self, float) override {
      ++counts.updates;
      self.object.transform.position[0] += step;
    }

    void OnTriggerEnter(DocumentWorld &, DocumentWorld::Instance &, DocumentWorld::Instance &other) override {
      ++counts.enters;
      counts.sounds += scene.PlaySound(other.Id()) ? 1 : 0; // el audio de la meta
    }

    void OnTriggerExit(DocumentWorld &, DocumentWorld::Instance &, DocumentWorld::Instance &) override { ++counts.exits; }
  };

  // El PlayerController de la plantilla, sin lógica: basta con que el nivel inicial lo encuentre registrado.
  class Idle : public DocumentWorld::Behavior {
  public:
    Idle(DocumentScene &, const DocumentWorld::Params &) {}
  };

  // Un juego de nivel como el de la plantilla: registra sus comportamientos y cuenta niveles y reglas.
  class Game : public DocumentScene {
  public:
    Game(EngineContext &context, std::string project, std::string first) : DocumentScene(context, std::move(project), std::move(first)) {
      RegisterBehavior<Probe>("Probe", {{"step", DocumentWorld::ParameterType::Number, 0.0, -1000, 1000}});
      RegisterBehavior<Idle>("PlayerController", {{"speed", DocumentWorld::ParameterType::Number, 260.0, 0, 2000}});
    }

  protected:
    void OnLevelStart() override { ++counts.levelStarts; }
    void OnLevelUpdate() override { ++counts.rules; }
  };

  // Lo que hace el motor al salir de una escena (volver al menú o reiniciar): OnCleanup y después limpia lo suyo.
  void Leave(EngineContext &ctx, Scene &scene) {
    scene.OnCleanup();
    ctx.animations.Clear();
    ctx.input.Clear();
  }

  // La base de Content/ del motor que el contexto lee al construirse (el sonido de captura, entre otros); nunca Save.json,
  // Slots ni capturas.
  void CopyEngineBase(const fs::path &content) {
    const fs::path engine = AE_TEST_ENGINE_CONTENT;
    for (const char *folder : {"Fonts", "Themes", "Textures", "Shaders", "Sounds"}) {
      fs::copy(engine / folder, content / folder, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    }
    fs::copy_file(engine / "Config.json", content / "Config.json", fs::copy_options::overwrite_existing);
  }

  void Write(const fs::path &path, const std::string &text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
  }

  // Una textura de colores en Content/Textures/: un color a la izquierda y otro a la derecha.
  void Texture(const fs::path &content, const std::string &name, sf::Vector2u size, sf::Color left, sf::Color right) {
    sf::Image image(size, left);
    for (unsigned x = size.x / 2; x < size.x; ++x) {
      for (unsigned y = 0; y < size.y; ++y) {
        image.setPixel({x, y}, right);
      }
    }
    fs::create_directories((content / "Textures" / name).parent_path());
    EXPECT_TRUE(image.saveToFile(content / "Textures" / name));
  }

  // Un tono corto, guardado como WAV.
  void Tone(const fs::path &path, std::size_t samples) {
    std::vector<std::int16_t> wave(samples);
    for (std::size_t i = 0; i < wave.size(); ++i) {
      wave[i] = static_cast<std::int16_t>(std::sin(static_cast<double>(i) * 0.1) * 8000);
    }
    const sf::SoundBuffer buffer(wave.data(), wave.size(), 1, 44100, {sf::SoundChannel::Mono});
    fs::create_directories(path.parent_path());
    EXPECT_TRUE(buffer.saveToFile(path));
  }

  // Cámara de 200x200 en (100, 100), un suelo azul que la llena, una hoja animada encima, un bloque rojo en el centro,
  // una tapa negra en una capa oculta, una caja que avanza con Probe y una meta disparadora con su sonido, más música.
  const char *const MAIN = R"({
    "schemaVersion": 1, "name": "Main", "nextId": 9,
    "layers": [{"id": "fondo", "order": 0}, {"id": "mundo", "order": 10}, {"id": "oculta", "order": 20, "visible": false}],
    "objects": [
      {"id": 1, "name": "Camara", "layer": "mundo", "transform": {"position": [100, 100]},
       "components": [{"type": "camera", "size": [200, 200], "primary": true}]},
      {"id": 2, "name": "Bloque", "layer": "mundo", "transform": {"position": [100, 100]},
       "components": [{"type": "sprite", "texture": "Isla/Rojo.png", "origin": [16, 16]}]},
      {"id": 3, "name": "Suelo", "layer": "fondo", "transform": {"position": [100, 100], "scale": [6.25, 6.25]},
       "components": [{"type": "sprite", "texture": "Isla/Azul.png", "origin": [16, 16]}]},
      {"id": 4, "name": "Hoja", "layer": "fondo", "order": 5, "transform": {"position": [40, 100]},
       "components": [{"type": "sprite", "texture": "Isla/Hoja.png", "origin": [8, 8]},
                      {"type": "animation", "frames": 2, "fps": 4, "columns": 2, "frameSize": [16, 16]}]},
      {"id": 5, "name": "Tapa", "layer": "oculta", "transform": {"position": [100, 100]},
       "components": [{"type": "sprite", "texture": "Isla/Rojo.png", "origin": [16, 16], "color": [0, 0, 0, 255]}]},
      {"id": 6, "name": "Caja", "layer": "mundo", "transform": {"position": [20, 180]},
       "components": [{"type": "collider", "box": [-5, -5, 10, 10]}, {"type": "behavior", "id": "Probe", "params": {"step": 10}}]},
      {"id": 7, "name": "Meta", "layer": "mundo", "transform": {"position": [120, 180]},
       "components": [{"type": "collider", "box": [-20, -10, 40, 20], "trigger": true}, {"type": "marker", "kind": "goal"},
                      {"type": "audio", "sound": "Isla/Pitido.wav", "volume": 50}]},
      {"id": 8, "name": "Musica", "layer": "fondo",
       "components": [{"type": "audio", "sound": "Isla/Tema.wav", "channel": "music", "loop": true, "autoplay": true}]}
    ]})";

  const char *const SECOND = R"({
    "schemaVersion": 1, "name": "Second", "nextId": 2, "layers": [{"id": "mundo", "order": 0}],
    "objects": [{"id": 1, "name": "Solo", "layer": "mundo", "components": [{"type": "sprite", "texture": "Isla/Rojo.png"}]}]})";

  void PrepareContent(const fs::path &content) {
    CopyEngineBase(content);
    Texture(content, "Isla/Rojo.png", {32, 32}, sf::Color::Red, sf::Color::Red);
    Texture(content, "Isla/Azul.png", {32, 32}, sf::Color::Blue, sf::Color::Blue);
    Texture(content, "Isla/Hoja.png", {32, 16}, sf::Color::Green, sf::Color::Yellow); // dos cuadros: verde y amarillo
    Tone(content / "Sounds" / "Isla" / "Pitido.wav", 4410);
    Tone(content / "Musics" / "Isla" / "Tema.wav", 22050);
    const fs::path scenes = content / "Scenes" / "Isla";
    Write(scenes / "Main.json", MAIN);
    Write(scenes / "Second.json", SECOND);
    const auto level = [](const std::string &name, const std::string &object) {
      return R"({"schemaVersion": 1, "name": ")" + name + R"(", "nextId": 2, "layers": [{"id": "mundo", "order": 0}], "objects": [)" + object + "]}";
    };
    Write(scenes / "Ghost.json", level("Ghost", R"({"id": 1, "name": "X", "layer": "mundo", "components": [{"type": "behavior", "id": "Ghost"}]})"));
    Write(scenes / "Missing.json", level("Missing", R"({"id": 1, "name": "X", "layer": "mundo", "components": [{"type": "sprite", "texture": "Isla/Falta.png"}]})"));
    Write(scenes / "Case.json", level("Case", R"({"id": 1, "name": "X", "layer": "mundo", "components": [{"type": "sprite", "texture": "isla/rojo.png"}]})"));
    Write(scenes / "Silent.json", level("Silent", R"({"id": 1, "name": "X", "layer": "mundo", "components": [{"type": "audio", "sound": "Isla/Nada.wav"}]})"));
    Write(scenes / "Mismatch.json", level("Main", R"({"id": 1, "name": "X", "layer": "mundo"})"));
    Write(scenes / "Broken.json", "{\"schemaVersion\": 1, \"name\": ");
    // Prefabs: uno con un hijo con imagen, otro sin su textura, otro con el nombre de otro archivo y otro con dos raíces.
    const auto prefab = [](const std::string &name, const std::string &objects, int next) {
      return R"({"schemaVersion": 1, "name": ")" + name + R"(", "nextId": )" + std::to_string(next) +
             R"(, "layers": [{"id": "mundo", "order": 0}], "objects": [)" + objects + "]}";
    };
    const std::string tree = R"({"id": 1, "name": "Arbol", "layer": "mundo"}, {"id": 2, "name": "Copa", "parent": 1, "layer": "mundo",
      "transform": {"position": [0, -20]}, "components": [{"type": "sprite", "texture": "Isla/Rojo.png"}]})";
    Write(scenes / "Prefabs" / "Arbol.json", prefab("Arbol", tree, 3));
    Write(scenes / "Prefabs" / "Seco.json", prefab("Seco", R"({"id": 1, "name": "Seco", "layer": "mundo", "components": [{"type": "sprite", "texture": "Isla/Falta.png"}]})", 2));
    Write(scenes / "Prefabs" / "Otro.json", prefab("Arbol", R"({"id": 1, "name": "X", "layer": "mundo"})", 2));
    Write(scenes / "Prefabs" / "Dos.json", prefab("Dos", R"({"id": 1, "name": "A", "layer": "mundo"}, {"id": 2, "name": "B", "layer": "mundo"})", 3));
    // El nivel inicial de la plantilla, como lo publica ae-project create (no tiene marcadores que sustituir).
    std::ifstream in(AE_TEST_TEMPLATE_LEVEL, std::ios::binary);
    Write(content / "Scenes" / "Plantilla" / "Main.json", std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()));
  }

  bool Has(const Doc::Problems &problems, std::string_view code, std::string_view field) {
    return std::ranges::any_of(problems, [&](const Doc::Problem &problem) { return problem.code == code && problem.field == field; });
  }

  sf::Image Draw(const DocumentScene &scene, sf::Vector2u size) {
    sf::RenderTexture target(size);
    target.clear(sf::Color::Black);
    scene.DrawLevel(target);
    target.display();
    return target.getTexture().copyToImage();
  }

  // El nivel se dibuja por capas con su cámara; la capa oculta no se ve; dibujar dos veces no cambia nada.
  void TestDraw(EngineContext &ctx) {
    std::printf("draw by layers\n");
    Game game(ctx, "Isla", "Main");
    game.Start();
    EXPECT_TRUE(!game.Failed() && game.Level() == "Main" && !Doc::HasErrors(game.Problems()));
    const sf::View view = game.CameraView();
    EXPECT_TRUE(view.getCenter() == sf::Vector2f(100, 100) && view.getSize() == sf::Vector2f(200, 200));
    const sf::Image image = Draw(game, {200, 200});
    const sf::Color center = image.getPixel({100, 100});
    const sf::Color corner = image.getPixel({10, 10});
    const sf::Color leaf = image.getPixel({40, 100});
    EXPECT_TRUE(center == sf::Color::Red); // el bloque del mundo, encima del suelo y sin la tapa de la capa oculta
    EXPECT_TRUE(corner == sf::Color::Blue); // el suelo escalado llena la cámara
    EXPECT_TRUE(leaf == sf::Color::Green); // la hoja, encima del suelo en su capa, en su primer cuadro
    std::printf("  center %u,%u,%u corner %u,%u,%u leaf %u,%u,%u\n", center.r, center.g, center.b, corner.r, corner.g, corner.b, leaf.r,
                leaf.g, leaf.b);
    game.Render();
    game.Render();
    EXPECT_TRUE(Draw(game, {200, 200}).getPixel({100, 100}) == sf::Color::Red);
    EXPECT_TRUE(game.World().FindByName("Caja")->object.transform.position[0] == 20); // el dibujo no mueve nada
    Leave(ctx, game);
  }

  // Pausar, reanudar, reiniciar y volver al menú veinte veces deja los contadores como al principio.
  void TestCycles(EngineContext &ctx) {
    std::printf("twenty cycles\n");
    const std::size_t animators = ctx.animations.Count();
    const std::size_t sources = ctx.audio.Stats().sources;
    Game game(ctx, "Isla", "Main");
    bool counted = true;
    for (int cycle = 0; cycle < 20; ++cycle) {
      game.Start(); // entrar desde el menú
      counted = counted && !game.Failed() && ctx.animations.Count() == animators + 1 && ctx.audio.Stats().sources == sources + 2;
      game.Update();
      game.OnPause(true);
      const std::vector<AnimationInfo> paused = ctx.animations.Snapshot();
      counted = counted && !paused.empty() && std::ranges::all_of(paused, [](const AnimationInfo &info) { return info.groupPaused; });
      game.OnPause(false);
      Leave(ctx, game); // reiniciar: el motor sale y vuelve a entrar
      game.Start();
      game.Update();
      Leave(ctx, game); // volver al menú
      counted = counted && ctx.animations.Count() == animators && ctx.audio.Stats().sources == sources;
    }
    EXPECT_TRUE(counted);
    std::printf("  after 20 cycles: animators %zu (start %zu), sources %zu (start %zu)\n", ctx.animations.Count(), animators,
                ctx.audio.Stats().sources, sources);
  }

  // Cruzar un disparador entrega una entrada y una salida; la entrada hace sonar la meta.
  void TestTrigger(EngineContext &ctx) {
    std::printf("trigger crossing\n");
    counts = {};
    Game game(ctx, "Isla", "Main");
    game.Start();
    // 10 px por actualización desde x=20: la caja (ancho 10) se solapa con la meta (100..140) de x=100 a x=140.
    for (int step = 0; step < 25; ++step) {
      game.Update();
    }
    EXPECT_TRUE(counts.enters == 1 && counts.exits == 1 && counts.sounds == 1);
    EXPECT_TRUE(counts.updates == 25 && counts.rules == 25 && counts.levelStarts == 1 && counts.starts == 1);
    EXPECT_TRUE(game.World().FindByName("Caja")->object.transform.position[0] == 270);
    std::printf("  enters %d, exits %d, goal sounds %d, rules %d\n", counts.enters, counts.exits, counts.sounds, counts.rules);
    Leave(ctx, game);
  }

  // Un comportamiento desconocido o un recurso ausente se diagnostican y dejan la pantalla con el retorno al menú.
  void TestFailures(EngineContext &ctx) {
    std::printf("failures\n");
    const std::size_t animators = ctx.animations.Count();
    const std::size_t sources = ctx.audio.Stats().sources;
    struct Case {
      const char *level;
      const char *code;
      const char *field;
    };
    const Case cases[] = {
        {"Ghost", "unknown-behavior", "objects[0].components[0].id"},
        {"Missing", "missing-asset", "objects[0].components[0].texture"},
        {"Case", "missing-asset", "objects[0].components[0].texture"},
        {"Silent", "missing-asset", "objects[0].components[0].sound"},
        {"Mismatch", "name-mismatch", "name"},
        {"Broken", "invalid-json", ""},
        {"Nowhere", "missing-file", ""},
    };
    for (const Case &item : cases) {
      Game game(ctx, "Isla", item.level);
      game.Start();
      const bool diagnosed = game.Failed() && !game.World().Loaded() && Has(game.Problems(), item.code, item.field);
      const std::vector<std::string> &screen = game.FailureText();
      const bool menu = !screen.empty() && screen.back().find("M to return to the menu") != std::string::npos;
      EXPECT_TRUE(diagnosed);
      EXPECT_TRUE(menu);
      std::printf("  %s: %s\n", item.level, diagnosed && menu ? "diagnosed, with the way back to the menu" : "NOT DIAGNOSED");
      for (const std::string &line : screen) {
        std::printf("    | %s\n", line.c_str());
      }
      game.Update(); // en la pantalla del error no pasa nada
      game.Render();
      Leave(ctx, game);
      EXPECT_TRUE(!game.Failed() && game.FailureText().empty());
    }
    EXPECT_TRUE(ctx.animations.Count() == animators && ctx.audio.Stats().sources == sources);
  }

  // Un nivel que no se puede cargar no sustituye al que está en marcha; uno válido sí, al final de la actualización.
  void TestLevelChange(EngineContext &ctx) {
    std::printf("level change\n");
    counts = {};
    Game game(ctx, "Isla", "Main");
    game.Start();
    game.ChangeLevel("Ghost");
    game.Update();
    EXPECT_TRUE(game.Level() == "Main" && !game.Failed() && game.World().FindByName("Caja") && Has(game.Problems(), "unknown-behavior", "objects[0].components[0].id"));
    game.ChangeLevel("Second");
    EXPECT_TRUE(game.Level() == "Main"); // diferido
    game.Update();
    EXPECT_TRUE(game.Level() == "Second" && game.World().FindByName("Solo") && !game.World().FindByName("Caja") && counts.levelStarts == 2);
    EXPECT_TRUE(ctx.animations.Count() == 0 && ctx.audio.Stats().sources == 0); // el nivel anterior soltó su hoja y sus sonidos
    Leave(ctx, game);
  }

  // El dibujo compartido: el del editor, con un nivel quieto sin comportamientos ni animadores, da los mismos píxeles.
  void TestSharedDrawing(EngineContext &ctx) {
    std::printf("shared drawing\n");
    Game game(ctx, "Isla", "Main");
    game.Start();
    const sf::Image scene = Draw(game, {200, 200});
    Doc still = *Doc::Parse(MAIN, "Main.json").document;
    for (Doc::Object &object : still.objects) {
      std::erase_if(object.components, [](const Doc::Component &component) { return std::holds_alternative<Doc::Behavior>(component); });
    }
    DocumentWorld world(nullptr);
    Doc::Problems problems;
    EXPECT_TRUE(world.Load(still, "Main.json", problems));
    sf::RenderTexture target({200, 200});
    target.clear(sf::Color::Black);
    target.setView(game.CameraView());
    DocumentScene::DrawWorld(world, [&ctx](const DocumentWorld::Instance &instance) -> const sf::Texture * {
      const auto *sprite = instance.object.Find<Doc::Sprite>();
      return sprite ? ctx.resources.FetchTexture(sprite->texture) : nullptr;
    }, nullptr, target);
    target.display();
    const sf::Image editor = target.getTexture().copyToImage();
    int different = 0;
    for (unsigned y = 0; y < 200; ++y) {
      for (unsigned x = 0; x < 200; ++x) {
        different += scene.getPixel({x, y}) == editor.getPixel({x, y}) ? 0 : 1;
      }
    }
    EXPECT_TRUE(different == 0); // también la hoja animada: sin animador, el primer cuadro de su clip, como al empezar el juego
    std::printf("  different pixels: %d\n", different);
    Leave(ctx, game);
  }

  // La copia del editor: Start empieza por su nivel y lo lee de ella; su archivo no cambia; sin copia, vuelve al disco.
  void TestSnapshot(EngineContext &ctx) {
    std::printf("editor snapshot\n");
    const fs::path file = fs::path("Content") / "Scenes" / "Isla" / "Second.json";
    std::ifstream in(file, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    Doc copy = *Doc::Parse(SECOND, "Second.json").document;
    copy.objects.front().name = "Copia";
    Game game(ctx, "Isla", "Main");
    game.PlaySnapshot(copy);
    game.Start();
    EXPECT_TRUE(!game.Failed() && game.Level() == "Second" && game.World().FindByName("Copia") && !game.World().FindByName("Solo"));
    game.ChangeLevel("Main"); // otro nivel sale del disco
    game.Update();
    EXPECT_TRUE(game.Level() == "Main" && game.World().FindByName("Caja"));
    game.ChangeLevel("Second"); // y el de la copia, otra vez de la copia
    game.Update();
    EXPECT_TRUE(game.Level() == "Second" && game.World().FindByName("Copia"));
    Leave(ctx, game);
    std::ifstream after(file, std::ios::binary);
    EXPECT_TRUE(std::string((std::istreambuf_iterator<char>(after)), std::istreambuf_iterator<char>()) == bytes);
    // Una copia inválida tampoco se juega: pantalla del diagnóstico, como un archivo dañado.
    copy.objects.front().layer = "nada";
    game.PlaySnapshot(copy);
    game.Start();
    EXPECT_TRUE(game.Failed() && Has(game.Problems(), "unknown-layer", "objects[0].layer"));
    Leave(ctx, game);
    game.ClearSnapshot();
    EXPECT_TRUE(!game.Snapshot());
    game.Start();
    EXPECT_TRUE(!game.Failed() && game.Level() == "Main");
    Leave(ctx, game);
  }

  // El juego crea un prefab desde su archivo, con sus recursos; uno ausente, mal nombrado o sin su textura no crea nada y lo dice.
  void TestPrefabs(EngineContext &ctx) {
    std::printf("prefabs from files\n");
    Game game(ctx, "Isla", "Second");
    game.Start();
    EXPECT_TRUE(!game.Failed() && game.PrefabFile("Arbol") == "Content/Scenes/Isla/Prefabs/Arbol.json");
    EXPECT_TRUE(game.SpawnPrefab("Arbol", {50, 60}) == 2 && game.PrefabProblems().empty());
    const DocumentWorld::Instance *crown = game.World().Find(3);
    EXPECT_TRUE(crown && crown->object.name == "Copa" && crown->object.parent == std::optional<int>(2));
    EXPECT_TRUE(crown && crown->Position() == sf::Vector2f(50, 40));
    EXPECT_TRUE(game.SpawnPrefab("Arbol", {80, 60}) == 4 && game.World().Find(5)); // otra instancia, con ID nuevos
    EXPECT_TRUE(game.SpawnPrefab("Nada", {0, 0}) == 0 && Has(game.PrefabProblems(), "missing-file", ""));
    EXPECT_TRUE(game.SpawnPrefab("mal nombre", {0, 0}) == 0 && Has(game.PrefabProblems(), "invalid-name", ""));
    EXPECT_TRUE(game.SpawnPrefab("Seco", {0, 0}) == 0 && Has(game.PrefabProblems(), "missing-asset", "objects[0].components[0].texture"));
    EXPECT_TRUE(game.SpawnPrefab("Otro", {0, 0}) == 0 && Has(game.PrefabProblems(), "name-mismatch", "name"));
    EXPECT_TRUE(game.SpawnPrefab("Dos", {0, 0}) == 0 && Has(game.PrefabProblems(), "prefab-roots", "objects"));
    EXPECT_TRUE(game.World().Instances().size() == 5); // lo que falló no dejó nada
    // Se lee una vez por nivel: cambiarlo en el disco no cambia lo que crea este nivel; el siguiente lo vuelve a leer.
    const fs::path file = fs::path("Content") / "Scenes" / "Isla" / "Prefabs" / "Arbol.json";
    std::ifstream in(file, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    const std::string original = text;
    text.replace(text.find("Copa"), 4, "Rama");
    Write(file, text);
    const int cached = game.SpawnPrefab("Arbol", {0, 0});
    EXPECT_TRUE(cached != 0 && game.World().Find(cached + 1) && game.World().Find(cached + 1)->object.name == "Copa");
    game.ChangeLevel("Second");
    game.Update();
    const int fresh = game.SpawnPrefab("Arbol", {0, 0});
    EXPECT_TRUE(fresh == 2 && game.World().Find(3) && game.World().Find(3)->object.name == "Rama");
    Write(file, original);
    Leave(ctx, game);
  }

  // El nivel inicial de scene-doc@1 es un documento canónico que el motor carga y dibuja con la base de Content/.
  void TestTemplateLevel(EngineContext &ctx) {
    std::printf("template level\n");
    std::ifstream in(AE_TEST_TEMPLATE_LEVEL, std::ios::binary);
    std::string text(std::istreambuf_iterator<char>(in), (std::istreambuf_iterator<char>()));
    std::erase(text, '\r'); // el checkout puede traer CRLF
    const Doc::ReadResult read = Doc::Parse(text, "Main.json.in");
    EXPECT_TRUE(read && read.problems.empty() && read.document->ToText() == text);
    Game game(ctx, "Plantilla", "Main");
    game.Start();
    EXPECT_TRUE(!game.Failed() && game.World().FindByName("Jugador") && game.World().FindByMarker("goal").size() == 1);
    for (const Doc::Problem &problem : game.Problems()) {
      std::printf("  %s\n", Doc::Describe(problem).c_str());
    }
    const sf::Image image = Draw(game, {800, 800});
    const sf::Color goal = image.getPixel({600, 400});
    EXPECT_TRUE(goal.g > goal.r && goal.g > goal.b); // la meta, tintada de verde
    std::printf("  goal pixel %u,%u,%u\n", goal.r, goal.g, goal.b);
    Leave(ctx, game);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  // GetDefaultFont deja su archivo abierto hasta el final del proceso: se abre desde la base del motor (solo lectura) y
  // no desde el workspace, que si no quedaría sin borrar en %TEMP%.
  {
    const fs::path previous = fs::current_path();
    fs::current_path(fs::path(AE_TEST_ENGINE_CONTENT).parent_path());
    (void)GetDefaultFont();
    fs::current_path(previous);
  }
  TestSupport::TempWorkspace workspace("ae_document_scene");
  PrepareContent(workspace.Content());
  {
    // El contexto lee su base de Content/ al construirse; se destruye antes que el workspace, que no puede borrar
    // una música abierta.
    sf::RenderWindow window(sf::VideoMode({320, 240}), "core.document_scene", sf::Style::None);
    window.setVisible(false);
    EngineContext ctx(window);
    TestDraw(ctx);
    TestCycles(ctx);
    TestTrigger(ctx);
    TestFailures(ctx);
    TestLevelChange(ctx);
    TestTemplateLevel(ctx);
    TestSharedDrawing(ctx);
    TestSnapshot(ctx);
    TestPrefabs(ctx);
  }
  return TestSupport::Result();
}
