// Herramientas del editor de niveles con ventana sobre LevelRoot.

#include "LevelEditorSupport.h"

#include "Editor/Panels/GamePanel.h"
#include "Isla.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTexture.hpp>

#include <algorithm>

namespace {
  using namespace LevelTest;

  const SceneDocument &Doc(const Levels::LevelEditor &levels) { return levels.Session().Edit().Document(); }

  // Aplica una orden en el bucle del editor.
  void Apply(Session &session, Levels::LevelEditor &levels, const std::function<Levels::Outcome(Levels::LevelEdit &)> &order) {
    session.Run([&] { EXPECT_TRUE(order(levels.Session().Edit())); }, 2);
  }

  // Crea un objeto desde la jerarquía y lo renombra.
  int Create(Session &session, Levels::LevelEditor &levels, const std::wstring &name, bool child = false) {
    if (!session.Click(child ? "level.hierarchy.create_child" : "level.hierarchy.create")) {
      return 0;
    }
    const int id = levels.Session().Edit().Primary();
    const std::string wanted(name.begin(), name.end()); // los nombres de esta prueba son ASCII
    const auto named = [&levels, id, &wanted] {
      const SceneDocument::Object *object = levels.Session().Edit().Document().Find(id);
      return object && object->name == wanted;
    };
    // Repite el doble clic hasta tres veces si se pierde.
    for (int attempt = 0; attempt < 3 && !named(); ++attempt) {
      if (session.DoubleClick("level.hierarchy." + std::to_string(id))) {
        session.Type(name);
        session.PressEnter();
        session.Frames(3);
      }
    }
    EXPECT_TRUE(named());
    return id;
  }

  // Añade un componente desde el inspector.
  bool Add(Session &session, const std::string &type) { return session.Click("level.inspector.add") && session.Click("level.inspector.add." + type); }

  // Pone un componente con valores exactos.
  void Put(Session &session, Levels::LevelEditor &levels, int id, SceneDocument::Component component) {
    Apply(session, levels, [&](Levels::LevelEdit &edit) { return edit.SetComponent(id, 0, component, "Inspector"); });
  }

  // La transformación local exacta de un objeto.
  void Pose(Session &session, Levels::LevelEditor &levels, int id, SceneDocument::Vector position, SceneDocument::Vector scale = {1, 1}) {
    Apply(session, levels, [&](Levels::LevelEdit &edit) {
      SceneDocument::Transform transform = edit.Document().Find(id)->transform;
      transform.position = position;
      transform.scale = scale;
      return edit.SetTransforms({{id, transform}}, "Inspector");
    });
  }

  int ChildOf(const Levels::LevelEditor &levels, int root) {
    for (const SceneDocument::Object &object : Doc(levels).objects) {
      if (object.parent == root) {
        return object.id;
      }
    }
    return 0;
  }

  // Busca un píxel así cerca del punto.
  bool AnyNear(const sf::Image &image, ImVec2 at, const std::function<bool(sf::Color)> &wanted, int radius = 3) {
    for (int dy = -radius; dy <= radius; ++dy) {
      for (int dx = -radius; dx <= radius; ++dx) {
        const int x = static_cast<int>(std::lround(at.x)) + dx;
        const int y = static_cast<int>(std::lround(at.y)) + dy;
        if (x >= 0 && y >= 0 && x < static_cast<int>(image.getSize().x) && y < static_cast<int>(image.getSize().y) &&
            wanted(image.getPixel({static_cast<unsigned>(x), static_cast<unsigned>(y)}))) {
          return true;
        }
      }
    }
    return false;
  }
} // namespace

int main() {
  const fs::path run = AE_TEST_EDITOR_RUN_DIR;
  TestSupport::TempWorkspace workspace("ae_level_tools");
  const fs::path root = workspace.Root() / "LevelRoot";
  fs::copy(AE_TEST_LEVEL_ROOT, root, fs::copy_options::recursive);
  // Textura propia de la raíz para arrastrar y retirar.
  const fs::path block = root / "Content" / "Textures" / PROJECT / "Bloque.png";
  fs::create_directories(block.parent_path());
  fs::copy_file(run / "Content" / "Textures" / "Icon.png", block);
  fs::current_path(run); // el motor lee Content/ de la carpeta del editor
  const RunCopies copies({run / "Content" / "Scenes" / PROJECT, run.parent_path() / "Content" / "Scenes" / PROJECT, run / "Content" / "Textures" / PROJECT,
                          run.parent_path() / "Content" / "Textures" / PROJECT});

  std::shared_ptr<Levels::LevelEditor> levels;
  std::unique_ptr<Session> session = OpenEditor(root, levels);
  EXPECT_TRUE(session && levels);
  if (!session || !levels) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(session->Click("level.new") && session->Click("level.dialog.accept"));
  EXPECT_TRUE(levels->Session().IsOpen() && levels->Session().Level() == "Nivel1");
  Levels::LevelEdit &edit = levels->Session().Edit();
  // El nivel nuevo llega a las copias sin reconfigurar.
  const std::string fresh = ReadBytes(Levels::LevelPath(root, PROJECT, "Nivel1"));
  EXPECT_TRUE(ReadBytes(Levels::LevelPath(run, PROJECT, "Nivel1")) == fresh && ReadBytes(Levels::LevelPath(run.parent_path(), PROJECT, "Nivel1")) == fresh);

  // Capa nueva «frente» delante y activa para lo nuevo.
  session->Run([&] { session->App().ShowPanel(AeEditor::LAYERS_PANEL); }, 4);
  EXPECT_TRUE(session->Click("layers.new"));
  session->Frames(2);
  session->Type(L"frente");
  session->PressEnter();
  session->Frames(4);
  EXPECT_TRUE(Doc(*levels).FindLayer("frente") && edit.LayersInDrawOrder().back() == "frente" && levels->ActiveLayer() == "frente");

  // «Torre» con imagen y caja, y su hija «Bandera».
  session->Run([&] { session->App().ShowPanel(AeEditor::HIERARCHY_PANEL); }, 4);
  const int tower = Create(*session, *levels, L"Torre");
  EXPECT_TRUE(Add(*session, "sprite") && Add(*session, "collider"));
  Pose(*session, *levels, tower, {400, 400}, {0.25, 0.25});
  const int flag = Create(*session, *levels, L"Bandera", true);
  EXPECT_TRUE(Add(*session, "sprite"));
  Pose(*session, *levels, flag, {0, -256});
  EXPECT_TRUE(Find(*levels, tower) && Find(*levels, tower)->name == "Torre" && Find(*levels, tower)->layer == "frente");
  EXPECT_TRUE(Find(*levels, flag) && Find(*levels, flag)->name == "Bandera" && Find(*levels, flag)->parent == tower);

  // Guardarlo como prefab con el nombre del objeto.
  session->Run([&] { session->App().ShowPanel(AeEditor::PREFABS_PANEL); }, 4);
  EXPECT_TRUE(session->Click("level.hierarchy." + std::to_string(tower)) && session->Click("prefabs.save"));
  session->Frames(2);
  EXPECT_TRUE(session->Click("prefabs.dialog.accept"));
  session->Frames(4);
  SceneDocument prefab;
  EXPECT_TRUE(Levels::ReadPrefab(root, PROJECT, "Torre", prefab) && prefab.objects.size() == 2 && prefab.objects[0].name == "Torre");
  EXPECT_TRUE(levels->Prefabs() == std::vector<std::string>{"Torre"});
  EXPECT_TRUE(ReadBytes(Levels::PrefabPath(run, PROJECT, "Torre")) == ReadBytes(Levels::PrefabPath(root, PROJECT, "Torre")));

  // Colocarlo con el botón y arrastrándolo a la vista.
  EXPECT_TRUE(session->Click("prefabs.list.Torre") && session->Click("prefabs.place"));
  session->Frames(3);
  const int first = edit.Primary();
  const std::optional<Canvas> canvas = CanvasOf(*session);
  const std::optional<AeEditor::UiRect> item = session->App().Probe().Find("prefabs.list.Torre");
  EXPECT_TRUE(canvas && item);
  if (canvas && item) {
    session->Drag(item->Center(), [&] { return Screen(*canvas, *levels, {608, 208}); });
    session->Frames(3);
  }
  const int second = edit.Primary();
  Trace("prefabs colocados", *levels);
  EXPECT_TRUE(first > flag && second > first + 1 && ChildOf(*levels, first) != 0 && ChildOf(*levels, second) != 0);
  EXPECT_TRUE(Find(*levels, second) && Find(*levels, second)->transform.position == (SceneDocument::Vector{608, 208}));
  EXPECT_TRUE(ChildOf(*levels, second) != 0 && Find(*levels, ChildOf(*levels, second))->name == "Bandera");

  // Cambiar el prefab no toca lo colocado y pregunta.
  const SceneDocument::Object placedChild = *Find(*levels, ChildOf(*levels, first));
  Apply(*session, *levels, [&](Levels::LevelEdit &target) { return target.Rename(flag, "Pendon"); });
  EXPECT_TRUE(session->Click("level.hierarchy." + std::to_string(tower)) && session->Click("prefabs.save"));
  session->Frames(2);
  EXPECT_TRUE(session->Click("prefabs.dialog.accept"));
  session->Frames(2);
  EXPECT_TRUE(levels->LastPrefabSave() == Levels::FileStatus::Exists && session->Click("prefabs.dialog.overwrite"));
  session->Frames(3);
  EXPECT_TRUE(Levels::ReadPrefab(root, PROJECT, "Torre", prefab) && prefab.objects.size() == 2 && prefab.objects[1].name == "Pendon");
  EXPECT_TRUE(*Find(*levels, ChildOf(*levels, first)) == placedChild && Find(*levels, ChildOf(*levels, second))->name == "Bandera");

  // Marcadores «Torre» y «Salida», zona disparadora y muro.
  session->Run([&] { edit.ClearSelection(); }, 1);
  const int spawn = Create(*session, *levels, L"Torre");
  EXPECT_TRUE(Add(*session, "marker"));
  Put(*session, *levels, spawn, SceneDocument::Marker{"aparicion", std::nullopt});
  Pose(*session, *levels, spawn, {704, 608});
  const int exitId = Create(*session, *levels, L"Salida");
  EXPECT_TRUE(Add(*session, "marker"));
  Put(*session, *levels, exitId, SceneDocument::Marker{"salida", SceneDocument::Rect{-32, -32, 64, 64}});
  Pose(*session, *levels, exitId, {176, 208});
  const int zone = Create(*session, *levels, L"Zona");
  EXPECT_TRUE(Add(*session, "collider"));
  Put(*session, *levels, zone, SceneDocument::Collider{{-48, -48, 96, 96}, true});
  Pose(*session, *levels, zone, {704, 608});
  const int wall = Create(*session, *levels, L"Muro");
  EXPECT_TRUE(Add(*session, "collider"));
  Put(*session, *levels, wall, SceneDocument::Collider{{-32, -16, 64, 32}, false});
  Pose(*session, *levels, wall, {560, 720});
  const auto markers = [&levels](const std::string &kind) {
    return std::ranges::count_if(Doc(*levels).objects, [&kind](const SceneDocument::Object &object) {
      const auto *marker = object.Find<SceneDocument::Marker>();
      return marker && marker->kind == kind;
    });
  };
  EXPECT_TRUE(markers("aparicion") == 1 && markers("salida") == 1);

  // La cámara primaria se agranda y se mueve.
  session->Run([&] {
    edit.ClearSelection();
    levels->camera.zoom *= 0.7f; // que las esquinas queden dentro de la vista
  }, 3);
  EXPECT_TRUE(Levels::CameraRect(*levels->Still().PrimaryCamera()) == sf::FloatRect({0, 0}, {800, 800}));
  DragWorld(*session, *levels, {800, 800}, {900, 900});
  session->Frames(2);
  const auto *lens = Find(*levels, 1) ? Find(*levels, 1)->Find<SceneDocument::Camera>() : nullptr;
  EXPECT_TRUE(lens && lens->size == (SceneDocument::Vector{992, 992}) && edit.UndoLabel() == "Resize camera");
  EXPECT_TRUE(session->Click("level.hierarchy.1") && session->Click("level.tool.move"));
  DragWorld(*session, *levels, {400, 400}, {464, 432});
  session->Frames(2);
  Trace("cámara", *levels);
  EXPECT_TRUE(Find(*levels, 1)->transform.position == (SceneDocument::Vector{464, 432}));

  // Las capas deciden orden, visibilidad y selección.
  session->Run([&] { session->App().ShowPanel(AeEditor::LAYERS_PANEL); }, 4);
  // Pulsa el nombre para no caer en el candado.
  const std::optional<AeEditor::UiRect> row = session->App().Probe().Find("layers.row.frente");
  EXPECT_TRUE(row.has_value());
  if (row) {
    session->Click(ImVec2(row->min.x + (row->max.y - row->min.y) * 0.5f, row->Center().y)); // a media altura de fila del borde izquierdo
  }
  EXPECT_TRUE(!Doc(*levels).FindLayer("frente")->locked && session->Click("layers.backward") && session->Click("layers.backward"));
  session->Frames(3);
  EXPECT_TRUE(edit.LayersInDrawOrder().front() == "frente" && levels->Still().DrawOrder().front()->object.layer == "frente");
  EXPECT_TRUE(session->Click("layers.forward") && session->Click("layers.forward"));
  session->Frames(3);
  EXPECT_TRUE(edit.LayersInDrawOrder().back() == "frente" && levels->Still().DrawOrder().back()->object.layer == "frente");
  EXPECT_TRUE(session->Click("layers.visible.frente"));
  session->Frames(3);
  const auto inFront = [](const DocumentWorld::Instance *instance) { return instance->object.layer == "frente"; };
  EXPECT_TRUE(!Doc(*levels).FindLayer("frente")->visible && std::ranges::none_of(levels->Still().DrawOrder(), inFront));
  EXPECT_TRUE(session->Click("layers.visible.frente") && session->Click("layers.lock.frente"));
  session->Frames(3);
  session->Run([&] { edit.ClearSelection(); }, 1);
  EXPECT_TRUE(session->Click("level.tool.select"));
  const std::optional<Canvas> view = CanvasOf(*session);
  if (view) {
    session->Click(Screen(*view, *levels, {608, 208}));
  }
  EXPECT_TRUE(Doc(*levels).FindLayer("frente")->locked && edit.Primary() == 0);
  EXPECT_TRUE(session->Click("layers.lock.frente"));
  session->Frames(3);
  if (view) {
    session->Click(Screen(*view, *levels, {608, 208}));
  }
  EXPECT_TRUE(edit.Primary() == second);

  // Soltar una textura crea un objeto con su imagen.
  session->Run([&] { session->App().ShowPanel("content"); }, 4);
  const std::optional<AeEditor::UiRect> asset = session->App().Probe().Find("content.asset.Textures/Isla/Bloque.png");
  EXPECT_TRUE(asset.has_value());
  if (asset && view) {
    session->Drag(asset->Center(), [&] { return Screen(*view, *levels, {176, 608}); });
    session->Frames(3);
  }
  const int dropped = edit.Primary();
  const SceneDocument::Object *image = Find(*levels, dropped);
  const auto *sprite = image ? image->Find<SceneDocument::Sprite>() : nullptr;
  EXPECT_TRUE(image && image->name == "Bloque" && sprite && sprite->texture == "Isla/Bloque.png" && sprite->origin == (SceneDocument::Vector{219, 219}));
  EXPECT_TRUE(image && image->transform.position == (SceneDocument::Vector{176, 608}) && !SceneDocument::HasErrors(Doc(*levels).Validate()));
  EXPECT_TRUE(levels->Texture("Isla/Bloque.png") != nullptr);

  // Retirar una textura usada muestra el sustituto y avisa.
  fs::remove(block);
  const auto missing = [&] {
    return std::ranges::any_of(levels->Problems(), [](const SceneDocument::Problem &problem) {
      return problem.code == "missing-asset" && problem.detail.find("Isla/Bloque.png") != std::string::npos;
    });
  };
  EXPECT_TRUE(WaitFor(*session, missing, 900));
  EXPECT_TRUE(levels->Texture("Isla/Bloque.png") == nullptr);
  const fs::path runBlock = run / "Content" / "Textures" / PROJECT / "Bloque.png";
  EXPECT_TRUE(!fs::exists(runBlock)); // tampoco queda la copia que el editor hizo al soltarla
  sf::RenderTexture standIn({64, 64});
  AeEditor::DrawLevelImage(*levels, standIn, sf::View({176, 608}, {64, 64}));
  standIn.display();
  const sf::Image stand = standIn.getTexture().copyToImage();
  int magenta = 0;
  int black = 0;
  for (unsigned y = 0; y < stand.getSize().y; ++y) {
    for (unsigned x = 0; x < stand.getSize().x; ++x) {
      const sf::Color color = stand.getPixel({x, y});
      magenta += color == sf::Color(255, 0, 255) ? 1 : 0;
      black += color == sf::Color::Black ? 1 : 0;
    }
  }
  std::printf("sustituto: %d píxeles magenta y %d negros de %u\n", magenta, black, stand.getSize().x * stand.getSize().y);
  EXPECT_TRUE(magenta > 0 && black > 0 && magenta + black == 64 * 64);
  EXPECT_TRUE(session->Frames(10));

  // Sin ella Jugar avisa, y al devolverla vuelve su copia.
  AeEditor::GameView *game = session->App().Game();
  session->Run([&] { edit.ClearSelection(); }, 1);
  EXPECT_TRUE(game && session->Click("level.play"));
  const auto gameMissing = [&] {
    const DocumentScene *scene = levels->GameScene();
    return scene && scene->Failed() && std::ranges::any_of(scene->Problems(), [](const SceneDocument::Problem &problem) {
             return problem.code == "missing-asset" && problem.detail.find("Isla/Bloque.png") != std::string::npos;
           });
  };
  EXPECT_TRUE(WaitFor(*session, gameMissing));
  EXPECT_TRUE(session->Click("level.stop"));
  session->Frames(6);
  fs::copy_file(run / "Content" / "Textures" / "Icon.png", block);
  EXPECT_TRUE(WaitFor(*session, [&] { return levels->Texture("Isla/Bloque.png") != nullptr; }, 900));
  EXPECT_TRUE(fs::exists(runBlock) && !missing());

  // Jugar usa la cámara, los marcadores, el prefab y la zona.
  session->Run([&] { edit.ClearSelection(); }, 1);
  const std::string beforePlay = Doc(*levels).ToText();
  EXPECT_TRUE(game && session->Click("level.play"));
  EXPECT_TRUE(game && WaitFor(*session, [&] { return game->Scene() == PROJECT && levels->Playing(); }));
  auto *isla = dynamic_cast<Isla::Game *>(levels->GameScene());
  EXPECT_TRUE(isla != nullptr);
  if (isla) {
    EXPECT_TRUE(WaitFor(*session, [&] { return isla->Entries() > 0; }, 120));
    const sf::View lensView = isla->CameraView();
    std::printf("jugando: cámara (%g, %g) de %gx%g, prefabs %d, entradas %d\n", lensView.getCenter().x, lensView.getCenter().y, lensView.getSize().x,
                lensView.getSize().y, isla->Spawned(), isla->Entries());
    EXPECT_TRUE(lensView.getCenter() == sf::Vector2f(464, 432) && lensView.getSize() == sf::Vector2f(992, 992));
    EXPECT_TRUE(isla->Spawned() == 1 && isla->Exit() && *isla->Exit() == sf::Vector2f(176, 208));
    DocumentWorld &world = isla->World();
    EXPECT_TRUE(world.FindByMarker("aparicion").size() == 1 && world.FindByMarker("salida").size() == 1);
    // El prefab creado jugando tiene ID nuevo y va al marcador.
    const int next = Doc(*levels).nextId;
    const DocumentWorld::Instance *created = nullptr;
    for (const auto &instance : world.Instances()) {
      created = instance->Id() >= next && instance->object.name == "Pendon" ? instance.get() : created;
    }
    EXPECT_TRUE(created && created->object.parent && *created->object.parent >= next);
    const DocumentWorld::Instance *owner = created && created->object.parent ? world.Find(*created->object.parent) : nullptr;
    EXPECT_TRUE(owner && owner->object.name == "Torre" && owner->Position() == sf::Vector2f(704, 608));
  }
  EXPECT_TRUE(session->Click("level.stop"));
  session->Frames(6);
  EXPECT_TRUE(!levels->Playing() && Doc(*levels).ToText() == beforePlay); // lo creado jugando no llega al nivel

  // La caja disparadora se ve roja y la sólida verde.
  const sf::Image shot = session->Screen("niveles-ayudas");
  const std::optional<Canvas> after = CanvasOf(*session);
  const ImVec2 origin = session->Origin();
  EXPECT_TRUE(after.has_value() && shot.getSize().x > 0);
  if (after && shot.getSize().x > 0) {
    const auto pixel = [&](sf::Vector2f world) {
      const ImVec2 at = Screen(*after, *levels, world);
      return ImVec2(at.x - origin.x, at.y - origin.y);
    };
    EXPECT_TRUE(AnyNear(shot, pixel({704, 560}), [](sf::Color c) { return c.r > 180 && c.g < 140 && c.b < 150; })); // borde de la zona
    EXPECT_TRUE(AnyNear(shot, pixel({560, 704}), [](sf::Color c) { return c.g > 150 && c.g > c.r + 30 && c.g > c.b + 30; })); // borde del muro
  }

  // Las copias de ejecución siguen los cambios de la raíz.
  const auto inRun = [&run](const std::function<fs::path(const fs::path &)> &pathIn) {
    return std::vector<bool>{fs::exists(pathIn(run)), fs::exists(pathIn(run.parent_path()))};
  };
  const auto level = [](const std::string &name) { return [name](const fs::path &folder) { return Levels::LevelPath(folder, PROJECT, name); }; };
  const std::vector<bool> both{true, true};
  const std::vector<bool> none{false, false};
  // Una copia vieja sin original se va al usarse.
  const fs::path stale = run / "Content" / "Textures" / PROJECT / "Vieja.png";
  fs::copy_file(run / "Content" / "Textures" / "Icon.png", stale);
  SceneDocument::Sprite old;
  old.texture = "Isla/Vieja.png";
  int oldId = 0;
  Apply(*session, *levels, [&](Levels::LevelEdit &target) { return target.Create("Vieja", "mundo", std::nullopt, {300, 300}, &oldId, {old}); });
  EXPECT_TRUE(WaitFor(*session, [&] { return !fs::exists(stale); }, 60));
  Apply(*session, *levels, [&](Levels::LevelEdit &target) { return target.Delete({oldId}); });
  session->Run([&] { session->App().ShowPanel(AeEditor::PREFABS_PANEL); }, 4);
  EXPECT_TRUE(inRun([](const fs::path &folder) { return Levels::PrefabPath(folder, PROJECT, "Torre"); }) == both);
  EXPECT_TRUE(session->Click("prefabs.list.Torre") && session->Click("prefabs.delete"));
  session->Frames(2);
  EXPECT_TRUE(session->Click("prefabs.dialog.accept"));
  session->Frames(3);
  EXPECT_TRUE(!fs::exists(Levels::PrefabPath(root, PROJECT, "Torre")) && levels->Prefabs().empty());
  EXPECT_TRUE(inRun([](const fs::path &folder) { return Levels::PrefabPath(folder, PROJECT, "Torre"); }) == none);
  session->Run([&] { session->App().ShowPanel(AeEditor::LEVELS_PANEL); }, 4);
  EXPECT_TRUE(session->Click("level.list.Nivel1") && session->Click("level.duplicate"));
  session->Frames(2);
  EXPECT_TRUE(session->Click("level.dialog.accept")); // propone «Nivel1Copia»
  session->Frames(3);
  EXPECT_TRUE(fs::exists(Levels::LevelPath(root, PROJECT, "Nivel1Copia")) && inRun(level("Nivel1Copia")) == both);
  EXPECT_TRUE(session->Click("level.rename"));
  session->Frames(2);
  session->Type(L"Nivel2");
  session->PressEnter();
  session->Frames(3);
  EXPECT_TRUE(fs::exists(Levels::LevelPath(root, PROJECT, "Nivel2")) && inRun(level("Nivel2")) == both && inRun(level("Nivel1Copia")) == none);
  EXPECT_TRUE(session->Click("level.delete"));
  session->Frames(2);
  EXPECT_TRUE(session->Click("level.dialog.accept"));
  session->Frames(3);
  EXPECT_TRUE(!fs::exists(Levels::LevelPath(root, PROJECT, "Nivel2")) && inRun(level("Nivel2")) == none && inRun(level("Nivel1")) == both);

  // Un número tecleado respeta los límites del arrastre.
  session->Run([&] { session->App().ShowPanel(AeEditor::HIERARCHY_PANEL); }, 4);
  const int runner = Create(*session, *levels, L"Corredor");
  session->Run([&] { session->App().ShowPanel(AeEditor::INSPECTOR_PANEL); }, 4);
  EXPECT_TRUE(Add(*session, "behavior")); // PlayerController, el único de Isla
  // Doble clic para escribir el número e Intro para aplicar.
  const auto typeNumber = [&session](const std::string &probe, const std::wstring &text, const std::function<bool()> &done) {
    for (int attempt = 0; attempt < 3 && !done(); ++attempt) {
      if (session->DoubleClick(probe)) {
        session->Type(text);
        session->PressEnter();
        session->Frames(3);
      }
    }
    return done();
  };
  const auto speedIs = [&](double wanted) {
    const SceneDocument::Object *object = Doc(*levels).Find(runner);
    const auto *behavior = object ? object->Find<SceneDocument::Behavior>() : nullptr;
    return behavior && behavior->params.contains("speed") && behavior->params.at("speed") == SceneDocument::Value(wanted);
  };
  EXPECT_TRUE(typeNumber("level.inspector.0.param.speed", L"5000", [&] { return speedIs(Isla::PLAYER_MAX_SPEED); }));
  EXPECT_TRUE(typeNumber("level.inspector.rotation", L"500", [&] {
    const SceneDocument::Object *object = Doc(*levels).Find(runner);
    return object && object->transform.rotation == 360;
  }));
  EXPECT_TRUE(Add(*session, "audio")); // segundo componente, volumen de 0 a 100
  const auto volumeIs = [&](double wanted) {
    const SceneDocument::Object *object = Doc(*levels).Find(runner);
    const auto *audio = object ? object->Find<SceneDocument::Audio>() : nullptr;
    return audio && audio->volume == wanted;
  };
  EXPECT_TRUE(typeNumber("level.inspector.1.volume", L"40", [&] { return volumeIs(40); })); // otro valor antes, el 100 no es el inicial
  EXPECT_TRUE(typeNumber("level.inspector.1.volume", L"500", [&] { return volumeIs(100); }));
  Apply(*session, *levels, [&](Levels::LevelEdit &target) { return target.Delete({runner}); });

  // Guardar.
  session->Run([&] { session->App().ShowPanel(AeEditor::LEVELS_PANEL); }, 4);
  EXPECT_TRUE(session->Click("level.save") && !levels->Session().Dirty());

  // La Vista de juego en Niveles sigue a Guardar, Jugar y Detener.
  session->Run([&] { session->App().ShowPanel(AeEditor::GAME_PANEL); }, 4);
  session->Run([&] { session->App().ShowPanel(AeEditor::LEVEL_VIEW_PANEL); }, 4);
  session->Run([&] { levels->RequestOpen("Main"); }, 30);
  EXPECT_TRUE(levels->Session().IsOpen() && levels->Session().Level() == "Main");
  session->Run([&] { session->App().ChooseScene(PROJECT); game->Play(); }, 4);
  EXPECT_TRUE(game && WaitFor(*session, [&] { return game->Scene() == PROJECT; }));
  DocumentScene *shown = levels->GameScene();
  const auto playerInGame = [&shown] {
    const SceneDocument::Object *player = shown && shown->World().Loaded() ? shown->World().Document().Find(4) : nullptr;
    return player ? player->transform.position : SceneDocument::Vector{};
  };
  EXPECT_TRUE(playerInGame() == (SceneDocument::Vector{200, 400})); // el juego enseña Main como está en el disco
  Pose(*session, *levels, 4, {320, 400}, {0.18, 0.18});
  EXPECT_TRUE(playerInGame() == (SceneDocument::Vector{200, 400})); // sin guardar, el juego no cambia
  session->Run([&] { session->App().ShowPanel(AeEditor::LEVELS_PANEL); }, 4);
  EXPECT_TRUE(session->Click("level.save"));
  EXPECT_TRUE(WaitFor(*session, [&] { return playerInGame() == SceneDocument::Vector{320, 400}; }, 60));
  EXPECT_TRUE(CanvasOf(*session).has_value()); // la vista del nivel sigue delante
  // Guardar un prefab reinicia el juego y el jugador vuelve.
  const auto playerAt = [&shown](SceneDocument::Vector wanted) {
    const DocumentWorld::Instance *player = shown ? shown->World().Find(4) : nullptr;
    return player && player->object.transform.position == wanted;
  };
  session->Run([&] {
    if (DocumentWorld::Instance *player = shown ? shown->World().Find(4) : nullptr) {
      player->object.transform.position = {111, 111};
    }
  });
  EXPECT_TRUE(playerAt({111, 111}));
  session->Run([&] { EXPECT_TRUE(levels->SavePrefab(4, "Corredor", false)); }, 2);
  EXPECT_TRUE(WaitFor(*session, [&] { return playerAt({320, 400}); }, 60));
  EXPECT_TRUE(session->Click("level.play"));
  EXPECT_TRUE(WaitFor(*session, [&] { return game->Scene() == PROJECT && levels->Playing(); }));
  session->Frames(4);
  EXPECT_TRUE(session->App().Probe().Find("game.view").has_value()); // imagen del juego en la vista delantera
  session->Capture("niveles-vista-de-juego");
  EXPECT_TRUE(session->Click("play.stop"));
  session->Frames(6);
  EXPECT_TRUE(!levels->Playing() && CanvasOf(*session).has_value());

  // Cerrar.
  EXPECT_TRUE(session->Close());
  return TestSupport::Result();
}
