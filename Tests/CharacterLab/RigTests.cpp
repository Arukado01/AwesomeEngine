// Rig en edición (5D.2, 04 §12 y R46): esqueleto, poses y rangos con historial, su borrador, su comprobación y su publicación como rigs2d.
#include "CharacterLab/Publish.h"
#include "CharacterLab/RigDocument.h"
#include "CharacterLab/RigFile.h"
#include "CharacterLab/Strings.h"
#include "CharacterLab/Workbench.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Templates.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using Json = nlohmann::json;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // Tests/Fixtures/Characters: A, B, Common y Halves, cada uno con la forma de Content/
  const AeProject::CharacterCatalogRef FIXTURE_A{"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"};
  const CharacterCatalogReference HALVES{"fixture-halves", "1.0.0", "Characters/Halves/1.0.0/catalog.json"};
  const fs::path HALVES_RIG = "Characters/Halves/1.0.0/rigs/halves.v1.json";

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  bool AnyContains(const std::vector<std::string> &lines, const std::string &part) {
    return std::ranges::any_of(lines, [&](const std::string &line) { return Contains(line, part); });
  }

  void Print(const std::vector<std::string> &problems, const char *where) {
    for (const std::string &problem : problems) {
      std::fprintf(stderr, "%s: %s\n", where, problem.c_str());
    }
  }

  std::vector<AeProject::Descriptor> Games(const AeProject::Catalog &catalog, const fs::path &root) {
    std::vector<AeProject::Problem> problems;
    std::vector<AeProject::Descriptor> games;
    for (const AeProject::LoadedProject &project : AeProject::LoadProjects(catalog, root, {}, AeProject::ResolveMode::Plan, problems).projects) {
      games.push_back(project.descriptor);
    }
    for (const AeProject::Problem &problem : problems) {
      std::fprintf(stderr, "validate: %s\n", AeProject::Format(problem).c_str());
    }
    return games;
  }

  // Lo mismo como JSON, con las claves en cualquier orden y los números tal como se leen.
  bool SameJson(const nlohmann::ordered_json &a, const Json &b) { return Json::parse(a.dump()) == b; }

  const std::vector<CharacterPoint> *FrameOf(const RigDraft &rig, const char *action, CharacterView view, std::size_t frame) {
    const RigFrames *frames = rig.Pose(action, view);
    return frames != nullptr && frame < frames->size() ? &(*frames)[frame] : nullptr;
  }

  CharacterPoint At(const RigDraft &rig, const char *action, CharacterView view, std::size_t frame, const char *socket) {
    const std::vector<CharacterPoint> *points = FrameOf(rig, action, view, frame);
    const std::optional<std::size_t> index = rig.SocketIndex(socket);
    return points != nullptr && index ? (*points)[*index] : CharacterPoint{-9999, -9999};
  }

  // Una pierna recta en un cuadro: pelvis, cadera, rodilla y pie, cada uno movido solo.
  void StraightLeg(RigDocument &document, const char *action, CharacterView view, std::size_t frame) {
    (void)document.MoveSocket(action, view, frame, "foot", CharacterPoint{32, 56}, false);
    (void)document.MoveSocket(action, view, frame, "knee", CharacterPoint{32, 44}, false);
    (void)document.MoveSocket(action, view, frame, "hip", CharacterPoint{32, 32}, false);
    (void)document.MoveSocket(action, view, frame, "pelvis", CharacterPoint{32, 30}, false);
  }

  // La pierna de las pruebas, desde cero: cuatro sockets bajo la raíz, dos capas, reposo y andar de lado, W por espejo y la rodilla con su rango.
  void BuildLeg(RigDocument &document) {
    std::string problem;
    EXPECT_TRUE(document.AddSocket("pelvis", "root", problem) && document.AddSocket("hip", "pelvis", problem) && document.AddSocket("knee", "hip", problem) &&
                document.AddSocket("foot", "knee", problem));
    EXPECT_TRUE(document.AddLayer("thigh", problem) && document.AddLayer("shin", problem));
    EXPECT_TRUE(document.AddAction("idle", "idle", problem) && document.AddAction("walk", "walk", problem));
    EXPECT_TRUE(document.AuthorView("idle", CharacterView::E, 2, std::nullopt, problem));
    StraightLeg(document, "idle", CharacterView::E, 0);
    StraightLeg(document, "idle", CharacterView::E, 1);
    // Andar nace con el reposo: el primer cuadro dibujado del rig en cada uno de sus ocho cuadros.
    EXPECT_TRUE(document.AuthorView("walk", CharacterView::E, 8, std::nullopt, problem));
    EXPECT_TRUE(document.SetFallback(CharacterView::W, CharacterView::E, true, problem));
    EXPECT_TRUE(document.AddJoint("knee", "foot", problem));
    EXPECT_TRUE(document.SetLimits(0, CharacterView::E, std::array<double, 2>{0.0, 160.0}, problem));
    if (!problem.empty()) {
      std::fprintf(stderr, "BuildLeg: %s\n", problem.c_str());
    }
  }

  // El documento solo, sin raíz: esqueleto, poses, rangos que el arrastre respeta, transacciones y deshacer.
  void TestDocument() {
    std::string problem;
    // Un rig nuevo pide un ID válido, un lienzo de 1 a 512, los pies dentro, 4 u 8 direcciones y una proyección conocida.
    EXPECT_FALSE(RigDocument::Create("Leg", {64, 64}, {32, 63}, 4, "side-scroller", problem).has_value());
    EXPECT_FALSE(RigDocument::Create("leg.v1", {0, 64}, {0, 63}, 4, "side-scroller", problem).has_value());
    EXPECT_FALSE(RigDocument::Create("leg.v1", {600, 64}, {32, 63}, 4, "side-scroller", problem).has_value());
    EXPECT_FALSE(RigDocument::Create("leg.v1", {64, 64}, {32, 70}, 4, "side-scroller", problem).has_value());
    EXPECT_FALSE(RigDocument::Create("leg.v1", {64, 64}, {32, 63}, 6, "side-scroller", problem).has_value());
    EXPECT_FALSE(RigDocument::Create("leg.v1", {64, 64}, {32, 63}, 4, "oblique", problem).has_value());
    std::optional<RigDocument> made = RigDocument::Create("leg.v1", {64, 64}, {32, 63}, 4, "side-scroller", problem);
    EXPECT_TRUE(made && made->Rig().sockets.size() == 1 && made->Rig().sockets[0].id == "root" && !made->CanUndo());
    if (!made) {
      return;
    }
    RigDocument &document = *made;
    // Sockets: un ID válido, único y con un padre que existe.
    EXPECT_FALSE(document.AddSocket("Pelvis", "root", problem));
    EXPECT_FALSE(document.AddSocket("pelvis", "spine", problem));
    BuildLeg(document);
    const RigDraft &rig = document.Rig();
    EXPECT_FALSE(document.AddSocket("knee", "hip", problem) || !Contains(problem, "already has a socket 'knee'"));
    EXPECT_TRUE(rig.sockets.size() == 5 && rig.Children("hip") == (std::vector<std::string>{"knee"}) && rig.layers == (std::vector<std::string>{"thigh", "shin"}));
    // La vista nueva lleva el orden de capas; andar sale del reposo, con los mismos sockets en cada cuadro.
    EXPECT_TRUE(rig.order[static_cast<std::size_t>(CharacterView::E)] == std::optional<std::vector<std::string>>(std::vector<std::string>{"thigh", "shin"}));
    EXPECT_TRUE(rig.Pose("walk", CharacterView::E) && rig.Pose("walk", CharacterView::E)->size() == 8 && At(rig, "walk", CharacterView::E, 7, "knee") == (CharacterPoint{32, 44}));
    EXPECT_TRUE(!rig.Pose("walk", CharacterView::W) && rig.fallbacks.size() == 1 && rig.fallbacks[0].mirror && rig.fallbacks[0].from == CharacterView::E);
    // La rodilla, entre el hueso que llega de la cadera y el que sale hacia el pie: recta es 0 y su rango de lado, de 0 a 160 grados.
    EXPECT_TRUE(rig.joints.size() == 1 && rig.joints[0].from == "hip" && rig.joints[0].to == "foot");
    EXPECT_TRUE((rig.joints[0].limits[static_cast<std::size_t>(CharacterView::E)] == std::optional<std::array<double, 2>>(std::array<double, 2>{0.0, 160.0})));
    const std::optional<double> straight = JointBend(rig, rig.joints[0], *FrameOf(rig, "idle", CharacterView::E, 0));
    EXPECT_TRUE(straight && std::abs(*straight) < 1e-9 && RigViolations(rig).empty());
    // Un rango solo vale en una vista dibujada, de -180 a 180 y con el mínimo primero.
    EXPECT_FALSE(document.SetLimits(0, CharacterView::W, std::array<double, 2>{0.0, 10.0}, problem) || !Contains(problem, "mirrored"));
    EXPECT_FALSE(document.SetLimits(0, CharacterView::E, std::array<double, 2>{90.0, 10.0}, problem));
    EXPECT_FALSE(document.SetLimits(0, CharacterView::E, std::array<double, 2>{-200.0, 10.0}, problem));
    // R46: llevar el pie hacia atrás dobla la rodilla como debe; hacia delante la doblaría al revés y el arrastre se niega.
    EXPECT_TRUE(document.MoveSocket("walk", CharacterView::E, 2, "foot", CharacterPoint{28, 56}, false));
    EXPECT_TRUE(document.UndoLabel() == Strings::STEP_MOVE_SOCKET);
    problem.clear();
    EXPECT_FALSE(document.MoveSocket("walk", CharacterView::E, 3, "foot", CharacterPoint{36, 56}, false, &problem));
    EXPECT_TRUE(Contains(problem, "the joint 'knee' would leave its range in view E") && At(rig, "walk", CharacterView::E, 3, "foot") == (CharacterPoint{32, 56}));
    // Un arrastre entero es un paso: deshacerlo vuelve a antes de tomar el socket, y cancelarlo no deja nada.
    document.Begin(Strings::STEP_MOVE_SOCKET);
    for (int x = 33; x <= 35; ++x) {
      EXPECT_TRUE(document.MoveSocket("walk", CharacterView::E, 4, "knee", CharacterPoint{x, 44}, false));
    }
    document.End();
    EXPECT_TRUE(At(rig, "walk", CharacterView::E, 4, "knee") == (CharacterPoint{35, 44}));
    EXPECT_TRUE(document.Undo() && At(rig, "walk", CharacterView::E, 4, "knee") == (CharacterPoint{32, 44}) && document.CanRedo());
    // Y no deja pasos sueltos: el siguiente deshacer ya es el pie del cuadro 2, sin posiciones intermedias de la rodilla.
    EXPECT_TRUE(document.Undo() && At(rig, "walk", CharacterView::E, 2, "foot") == (CharacterPoint{32, 56}) &&
                At(rig, "walk", CharacterView::E, 4, "knee") == (CharacterPoint{32, 44}));
    EXPECT_TRUE(document.Redo() && document.Redo() && At(rig, "walk", CharacterView::E, 4, "knee") == (CharacterPoint{35, 44}) &&
                At(rig, "walk", CharacterView::E, 2, "foot") == (CharacterPoint{28, 56}));
    document.Begin(Strings::STEP_MOVE_SOCKET);
    EXPECT_TRUE(document.MoveSocket("walk", CharacterView::E, 5, "knee", CharacterPoint{34, 44}, false));
    document.Rollback();
    EXPECT_TRUE(At(rig, "walk", CharacterView::E, 5, "knee") == (CharacterPoint{32, 44}) && document.UndoLabel() == Strings::STEP_MOVE_SOCKET && !document.CanRedo());
    // Con sus hijos, la cadera arrastra rodilla y pie: la pierna no cambia de forma y la rodilla no sale de su rango.
    EXPECT_TRUE(document.MoveSocket("walk", CharacterView::E, 5, "hip", CharacterPoint{33, 32}, true));
    EXPECT_TRUE(At(rig, "walk", CharacterView::E, 5, "knee") == (CharacterPoint{33, 44}) && At(rig, "walk", CharacterView::E, 5, "foot") == (CharacterPoint{33, 56}) &&
                At(rig, "walk", CharacterView::E, 5, "pelvis") == (CharacterPoint{32, 30}));
    // Estrechar el rango deja cuadros fuera: se ven, y un arrastre puede acercarlos pero no alejarlos.
    EXPECT_TRUE(document.SetLimits(0, CharacterView::E, std::array<double, 2>{30.0, 160.0}, problem));
    const std::vector<RigViolation> outside = RigViolations(rig);
    EXPECT_TRUE(outside.size() == 10 && outside.front().action == "idle" && outside.front().view == CharacterView::E && outside.front().frame == 0 && outside.front().bend);
    EXPECT_FALSE(document.MoveSocket("idle", CharacterView::E, 0, "foot", CharacterPoint{36, 56}, false));
    EXPECT_TRUE(document.MoveSocket("idle", CharacterView::E, 0, "foot", CharacterPoint{30, 56}, false));
    EXPECT_TRUE(document.MoveSocket("idle", CharacterView::E, 0, "foot", CharacterPoint{24, 56}, false) && RigViolations(rig).size() == 9);
    EXPECT_TRUE(document.SetLimits(0, CharacterView::E, std::array<double, 2>{0.0, 160.0}, problem) && RigViolations(rig).empty());
    // El árbol no admite ciclos, una hoja con articulación no cambia de padre y solo se quitan hojas, con sus articulaciones.
    EXPECT_FALSE(document.SetParent("hip", "knee", problem) || !Contains(problem, "cycle"));
    EXPECT_FALSE(document.SetParent("foot", "pelvis", problem) || !Contains(problem, "remove it before"));
    EXPECT_FALSE(document.RemoveSocket("knee", problem) || !Contains(problem, "hang from 'knee'"));
    EXPECT_TRUE(document.RemoveSocket("foot", problem) && rig.joints.empty() && !rig.SocketIndex("foot") && FrameOf(rig, "walk", CharacterView::E, 0)->size() == 4);
    EXPECT_TRUE(document.Undo() && rig.joints.size() == 1 && At(rig, "walk", CharacterView::E, 2, "foot") == (CharacterPoint{28, 56}));
    // Renombrar lleva el nombre nuevo a los hijos y a las articulaciones.
    EXPECT_TRUE(document.RenameSocket("knee", "knee.left", problem) && rig.sockets[4].parent == "knee.left" && rig.joints[0].socket == "knee.left");
    EXPECT_TRUE(document.Undo() && rig.joints[0].socket == "knee");
    // El espejo solo empareja E y W, NE y NW, SE y SW; una vista dibujada no se repite y todas las de una acción tienen sus cuadros.
    EXPECT_FALSE(document.SetFallback(CharacterView::W, CharacterView::N, true, problem));
    EXPECT_FALSE(document.AuthorView("idle", CharacterView::E, 2, std::nullopt, problem));
    EXPECT_FALSE(document.AuthorView("walk", CharacterView::S, 3, std::nullopt, problem) || !Contains(problem, "have 8 frames"));
    EXPECT_FALSE(document.AuthorView("run", CharacterView::S, 3, std::nullopt, problem));
    EXPECT_TRUE(document.AuthorView("walk", CharacterView::S, 8, CharacterView::E, problem) && At(rig, "walk", CharacterView::S, 2, "foot") == (CharacterPoint{28, 56}));
    // Dibujar W desde su espejo empieza como se veía: reflejada sobre el lienzo de 64 (x -> 64 - x).
    EXPECT_TRUE(document.AuthorView("walk", CharacterView::W, 8, CharacterView::E, problem, true) && At(rig, "walk", CharacterView::W, 2, "foot") == (CharacterPoint{36, 56}));
    // Reflejada, la rodilla se dobla al otro lado: su rango en W es el de E con el signo cambiado. Quitar la vista quita su rango.
    EXPECT_TRUE(document.SetLimits(0, CharacterView::W, std::array<double, 2>{-160.0, 0.0}, problem) && RigViolations(rig).empty());
    EXPECT_TRUE(document.RemoveView("walk", CharacterView::W) && !rig.Pose("walk", CharacterView::W) && !rig.joints[0].limits[static_cast<std::size_t>(CharacterView::W)]);
    EXPECT_TRUE(document.RemoveAction("walk", problem) && !rig.Pose("walk", CharacterView::E) && !rig.actions.contains("walk"));
    EXPECT_TRUE(document.Undo() && rig.Pose("walk", CharacterView::E) && rig.Pose("walk", CharacterView::S) && !rig.Pose("walk", CharacterView::W));
    EXPECT_TRUE(document.Undo() && rig.Pose("walk", CharacterView::W)); // y antes de quitar W, estaba
  }

  // Lo que escribe CharacterLab es lo que lee el Character System: los rigs de los fixtures, ida y vuelta, y las pistas coherentes al editar.
  void TestFiles() {
    std::string problem;
    const std::array<fs::path, 3> files = {fs::path("A/Characters/FixtureA/1.0.0/rigs/small.v1.json"), fs::path("A/Characters/FixtureA/1.0.0/rigs/small8.v1.json"),
                                           fs::path("Halves") / HALVES_RIG};
    for (const fs::path &file : files) {
      const Json original = Json::parse(RootFixture::Read(FIXTURES / file));
      const std::optional<RigDraft> rig = ReadRig(nlohmann::ordered_json::parse(original.dump()), problem);
      EXPECT_TRUE(rig && SameJson(RigJson(*rig), original));
      if (rig) {
        const std::optional<RigDraft> again = ReadRig(nlohmann::ordered_json::parse(RigBytes(*rig)), problem);
        EXPECT_TRUE(again && *again == *rig && RigBytes(*again) == RigBytes(*rig));
        // Los enteros, sin decimales, como en los catálogos: comparar como JSON no lo ve, porque 10.0 y 10 valen lo mismo.
        EXPECT_TRUE(Contains(RigBytes(*rig), "\"hysteresis\": " + std::to_string(original["hysteresis"].get<int>()) + ",\n"));
      }
    }
    // La forma que no sabe editar se dice: un campo desconocido o un cuadro sin todos sus sockets.
    nlohmann::ordered_json halves = nlohmann::ordered_json::parse(RootFixture::Read(FIXTURES / "Halves" / HALVES_RIG));
    nlohmann::ordered_json extra = halves;
    extra["bones"] = 1;
    EXPECT_FALSE(ReadRig(extra, problem).has_value() || !Contains(problem, "'bones'"));
    nlohmann::ordered_json missing = halves;
    missing["poses"]["walk"]["S"][0].erase("hand");
    EXPECT_FALSE(ReadRig(missing, problem).has_value() || !Contains(problem, "place every socket"));

    // Con pistas (04 §17): una capa nueva va a la primera; renombrar la pelvis renombra la unión; quitar una acción no deja listas vacías.
    std::optional<RigDraft> draft = ReadRig(halves, problem);
    std::optional<RigDocument> document = draft ? RigDocument::FromDraft(*draft, problem) : std::nullopt;
    EXPECT_TRUE(document.has_value());
    if (!document) {
      return;
    }
    const RigDraft &rig = document->Rig();
    EXPECT_TRUE(document->AddLayer("cape", problem) && rig.tracks[0]["layers"] == nlohmann::ordered_json::array({"legs", "cape"}));
    {
      // El rig con la capa nueva sigue validando con el catálogo de las dos mitades.
      TestSupport::TempWorkspace workspace("ae_characterlab_rigs_halves");
      fs::copy(FIXTURES / "Halves", workspace.Content(), fs::copy_options::recursive | fs::copy_options::overwrite_existing);
      RootFixture::Write(workspace.Content() / HALVES_RIG, RigBytes(rig));
      CharacterProblems loading;
      const auto catalog = CharacterCatalog2D::Load(workspace.Content(), HALVES, loading);
      for (const CharacterProblem &item : loading) {
        std::fprintf(stderr, "halves: %s\n", DescribeCharacterProblem(item).c_str());
      }
      EXPECT_TRUE(catalog && catalog->FindRig("halves.v1") && catalog->FindRig("halves.v1")->layers.size() == 4);
    }
    EXPECT_TRUE(document->RenameSocket("pelvis", "hips", problem) && rig.tracks[1]["anchor"]["socket"] == "hips");
    EXPECT_TRUE(document->RemoveLayer("torso") && rig.tracks[1]["layers"] == nlohmann::ordered_json::array({"arm"}) &&
                rig.postures[0]["order"]["S"] == nlohmann::ordered_json::array({"arm", "legs"}));
    EXPECT_TRUE(document->RemoveAction("prone", problem) && rig.postures[0]["actions"] == nlohmann::ordered_json::array({"crawl"}));
    EXPECT_TRUE(document->RemoveAction("crawl", problem) && rig.postures.empty() && rig.tracks[1]["actions"] == nlohmann::ordered_json::array({"idle", "walk", "aim"}));
    EXPECT_TRUE(document->RemoveAction("idle", problem) && document->RemoveAction("walk", problem));
    EXPECT_FALSE(document->RemoveAction("aim", problem) || !Contains(problem, "plays only 'aim'"));
    // Una pista unida en un socket que se queda sin hijos no lo pierde.
    EXPECT_TRUE(document->SetParent("chest", "base", problem));
    EXPECT_FALSE(document->RemoveSocket("hips", problem) || !Contains(problem, "the track 'upper' joins at 'hips'"));
  }

  // La sesión con una raíz real: el borrador, su autoguardado, la comprobación con el Character System y la publicación como rigs2d.
  void TestSession() {
    const TestSupport::TempWorkspace workspace("ae_characterlab_rigs");
    const fs::path root = workspace.Root() / "Taller";
    const fs::path content = root / "Content";
    const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
    EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Feria", "--profile", "minimal@1", "--enable", "character-2d"}) == 0);
    for (const char *part : {"A", "Common"}) {
      fs::copy(FIXTURES / part, content, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    }
    const fs::path feria = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Feria"));
    RootFixture::Write(feria, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(feria), FIXTURE_A));

    Workbench bench;
    bench.Sync(root, Games(generator, root), 1);
    EXPECT_TRUE(bench.Select("Feria") && bench.Catalog().catalog && bench.RigDrafts().empty());
    std::string problem;
    // Un ID publicado, uno que Windows reserva o uno con mayúsculas no se crean.
    EXPECT_FALSE(bench.CreateRig("small.v1", {48, 64}, {24, 58}, 4, "topdown", problem) || !Contains(problem, "already has a rig 'small.v1'"));
    EXPECT_FALSE(bench.CreateRig("con.v2", {48, 64}, {24, 58}, 4, "topdown", problem) || !Contains(problem, "reserved by Windows"));
    EXPECT_FALSE(bench.CreateRig("Leg", {48, 64}, {24, 58}, 4, "topdown", problem));
    EXPECT_TRUE(bench.CreateRig("leg.v1", {64, 64}, {32, 63}, 4, "side-scroller", problem) && bench.Rig() && bench.RigDrafts() == (std::vector<std::string>{"leg.v1"}));
    EXPECT_TRUE(fs::exists(RigsFolder(root, "Feria") / "leg.v1.json") && !bench.RigDirty());
    EXPECT_FALSE(bench.CreateRig("leg.v1", {64, 64}, {32, 63}, 4, "side-scroller", problem));
    if (bench.Rig() == nullptr) {
      return;
    }
    // FAB-06: el esqueleto se arma desde la interfaz; aquí, con las mismas operaciones que llama el panel.
    BuildLeg(*bench.Rig());
    EXPECT_TRUE(bench.RigDirty());
    bench.Tick(10.0);
    bench.Tick(13.0);
    EXPECT_TRUE(!bench.RigDirty() && RootFixture::Read(RigsFolder(root, "Feria") / "leg.v1.json") == RigBytes(bench.Rig()->Rig()));
    // A mitad de un arrastre no se guarda; al soltar, sí.
    bench.Rig()->Begin(Strings::STEP_MOVE_SOCKET);
    EXPECT_TRUE(bench.Rig()->MoveSocket("walk", CharacterView::E, 1, "foot", CharacterPoint{30, 56}, false));
    bench.Tick(20.0);
    bench.Tick(30.0);
    EXPECT_TRUE(bench.RigDirty());
    bench.Rig()->End();
    bench.Tick(33.0);
    EXPECT_TRUE(!bench.RigDirty());

    // La comprobación pone el rig en un catálogo candidato fuera de Content/ y lo valida entero.
    EXPECT_TRUE(bench.CheckRig() && bench.RigCheckCurrent() && bench.RigChecked().catalog && bench.RigChecked().catalog->FindRig("leg.v1") &&
                bench.RigChecked().catalog->FindRig("leg.v1")->joints.size() == 1);
    Print(bench.RigChecked().problems, "check");
    EXPECT_TRUE(bench.Catalog().catalog->FindRig("leg.v1") == nullptr); // el catálogo del proyecto no cambia
    // Con el rango estrechado, el Character System dice qué cuadro sale y no se publica.
    EXPECT_TRUE(bench.Rig()->SetLimits(0, CharacterView::E, std::array<double, 2>{100.0, 160.0}, problem) && !bench.RigCheckCurrent());
    EXPECT_FALSE(bench.CheckRig());
    EXPECT_TRUE(AnyContains(bench.RigChecked().problems, "joint-out-of-range") && AnyContains(bench.RigChecked().problems, "view E, frame 0"));
    std::vector<std::string> problems;
    EXPECT_FALSE(bench.PlanRigPublish(problems).has_value() || !AnyContains(problems, "does not validate"));
    EXPECT_TRUE(bench.Rig()->Undo() && bench.CheckRig());

    // Publicar un rig nuevo es MINOR: la versión 1.1.0 lo cita en rigs2d y la 1.0.0 sigue igual.
    problems.clear();
    std::optional<PublishPlan> plan = bench.PlanRigPublish(problems);
    Print(problems, "plan");
    EXPECT_TRUE(plan && plan->rig == "leg.v1" && !plan->rigEdit && !plan->patch && plan->to.catalogVersion == "1.1.0" && plan->rigFile == "rigs/leg.v1.json" &&
                plan->users.empty());
    EXPECT_TRUE(plan && std::ranges::find(plan->created, std::string("Characters/FixtureA/1.1.0/rigs/leg.v1.json")) != plan->created.end());
    EXPECT_TRUE(plan && bench.PublishRig(generator, *plan).ok);
    bench.Sync(root, Games(generator, root), 2);
    const std::shared_ptr<const CharacterCatalog2D> widened = bench.Catalog().catalog;
    EXPECT_TRUE(widened && widened->Identity() == "fixture-a@1.1.0" && widened->FindRig("leg.v1") && widened->FindRig("leg.v1")->joints.size() == 1);
    EXPECT_TRUE(RootFixture::Read(content / "Characters/FixtureA/1.1.0/rigs/leg.v1.json") == RigBytes(bench.Rig()->Rig()));
    EXPECT_FALSE(fs::exists(content / "Characters/FixtureA/1.0.0/rigs/leg.v1.json"));

    // FAB-04: otra sesión reabre el borrador con los mismos datos y los mismos bytes que lo publicado.
    {
      Workbench other;
      other.Sync(root, Games(generator, root), 1);
      EXPECT_TRUE(other.Select("Feria") && other.RigDrafts() == (std::vector<std::string>{"leg.v1"}) && other.OpenRig("leg.v1", problem));
      EXPECT_TRUE(other.Rig() && other.Rig()->Rig() == bench.Rig()->Rig() && RigBytes(other.Rig()->Rig()) == RootFixture::Read(content / "Characters/FixtureA/1.1.0/rigs/leg.v1.json"));
      // Un borrador con el nombre de otro rig no se abre.
      RootFixture::Write(RigsFolder(root, "Feria") / "other.v1.json", RigBytes(bench.Rig()->Rig()));
      EXPECT_FALSE(other.OpenRig("other.v1", problem) || !Contains(problem, "holds the rig 'leg.v1'"));
      fs::remove(RigsFolder(root, "Feria") / "other.v1.json");
    }

    // Editar un rig publicado (04 §12.2): con el mismo rigId, PATCH si solo cambian poses y MINOR si añade; quitar es MAJOR.
    EXPECT_TRUE(bench.EditRig("small.v1", problem) && bench.Rig() && bench.Rig()->Rig().id == "small.v1" && fs::exists(RigsFolder(root, "Feria") / "small.v1.json"));
    problems.clear();
    EXPECT_FALSE(bench.PlanRigPublish(problems).has_value() || !AnyContains(problems, "nothing changes in the rig 'small.v1'"));
    EXPECT_TRUE(bench.Rig()->MoveSocket("idle", CharacterView::S, 0, "hand.right", CharacterPoint{16, 40}, false));
    problems.clear();
    plan = bench.PlanRigPublish(problems);
    Print(problems, "patch");
    EXPECT_TRUE(plan && plan->rigEdit && plan->patch && plan->to.catalogVersion == "1.1.1" && plan->users == (std::vector<std::string>{"settler"}) && plan->added.empty());
    std::string added;
    EXPECT_TRUE(bench.Rig()->AddSocket("back", "body", added));
    problems.clear();
    const std::optional<PublishPlan> minor = bench.PlanRigPublish(problems);
    EXPECT_TRUE(minor && !minor->patch && minor->to.catalogVersion == "1.2.0" && minor->added == (std::vector<std::string>{"socket back"}));
    EXPECT_TRUE(bench.Rig()->Undo() && bench.Rig()->RemoveSocket("hand.left", problem));
    problems.clear();
    EXPECT_FALSE(bench.PlanRigPublish(problems).has_value() || !AnyContains(problems, "removing the socket 'hand.left' is a MAJOR change"));
    EXPECT_TRUE(bench.Rig()->Undo());
    EXPECT_TRUE(plan && bench.PublishRig(generator, *plan).ok);
    bench.Sync(root, Games(generator, root), 3);
    const std::shared_ptr<const CharacterCatalog2D> patched = bench.Catalog().catalog;
    const CharacterRig2D *small = patched ? patched->FindRig("small.v1") : nullptr;
    const CharacterPoseFrames2D *idle = small != nullptr ? small->Pose("idle", CharacterView::S) : nullptr;
    EXPECT_TRUE(patched && patched->Identity() == "fixture-a@1.1.1" && idle && (*idle)[0][*small->SocketIndex("hand.right")] == (CharacterPoint{16, 40}) &&
                patched->FindRig("leg.v1") && patched->RigOf("settler") == small);
    // Cerrar guarda el borrador, que sigue en la lista del proyecto para la próxima sesión.
    EXPECT_TRUE(bench.CloseRig(problem) && bench.Rig() == nullptr && bench.RigDrafts() == (std::vector<std::string>{"leg.v1", "small.v1"}));
    const std::optional<RigDraft> kept = LoadRigDraft(RigsFolder(root, "Feria"), "small.v1", problem);
    EXPECT_TRUE(kept && At(*kept, "idle", CharacterView::S, 0, "hand.right") == (CharacterPoint{16, 40}));
  }
} // namespace

  // Huesos y movimiento (5E.1, 04 §18): se leen y se escriben como los lee el Character System, y siguen a los sockets, las acciones y las
  // vistas cuando el rig cambia.
  void TestMotion() {
    std::string problem;
    std::optional<RigDocument> made = RigDocument::Create("leg.v1", {64, 64}, {32, 63}, 4, "side-scroller", problem);
    EXPECT_TRUE(made.has_value());
    if (!made) {
      return;
    }
    BuildLeg(*made);
    nlohmann::ordered_json json = RigJson(made->Rig());
    EXPECT_FALSE(json.contains("bones") || json.contains("motion")); // sin declararlos, el rig se escribe como antes
    const auto bone = [](const char *socket, double low, double high) {
      nlohmann::ordered_json item;
      item["socket"] = socket;
      item["length"]["E"] = nlohmann::ordered_json::array({low, high});
      return item;
    };
    const auto support = [](const char *socket, int from, int to) {
      nlohmann::ordered_json item;
      item["socket"] = socket;
      item["from"] = from;
      item["to"] = to;
      return item;
    };
    json["bones"] = nlohmann::ordered_json::array({bone("knee", 11, 13), bone("foot", 9, 14.5)});
    json["motion"]["idle"]["support"] = nlohmann::ordered_json::array({support("foot", 0, 1)});
    json["motion"]["walk"]["advance"]["E"] = nlohmann::ordered_json::array({16, 0});
    json["motion"]["walk"]["support"] = nlohmann::ordered_json::array({support("foot", 0, 4)});
    json["motion"]["walk"]["silhouette"] = nlohmann::ordered_json::array({5, 2});
    const std::optional<RigDraft> read = ReadRig(json, problem);
    EXPECT_TRUE(read.has_value());
    if (!read) {
      std::fprintf(stderr, "TestMotion: %s\n", problem.c_str());
      return;
    }
    const std::size_t east = static_cast<std::size_t>(CharacterView::E);
    const CharacterSupport2D planted{"foot", 0, 4};
    EXPECT_TRUE(read->bones.size() == 2 && read->bones[0].socket == "knee" && read->bones[0].lengths[east] == (std::array<double, 2>{11.0, 13.0}) &&
                read->bones[1].lengths[east] == (std::array<double, 2>{9.0, 14.5}) && !read->bones[0].lengths[static_cast<std::size_t>(CharacterView::W)]);
    EXPECT_TRUE(read->motion.size() == 2 && read->motion.at("walk").advance[east] == (std::array<double, 2>{16.0, 0.0}) &&
                read->motion.at("walk").support == std::vector<CharacterSupport2D>{planted} && read->motion.at("walk").silhouette == (std::array<double, 2>{5.0, 2.0}) &&
                read->motion.at("idle").support.size() == 1 && !read->motion.at("idle").silhouette);
    // Ida y vuelta: los mismos datos, con los enteros sin decimales.
    EXPECT_TRUE(SameJson(RigJson(*read), Json::parse(json.dump())) && RigBytes(*read).find("\"length\"") != std::string::npos);
    // Lo que no tiene su forma se dice, y no se pierde en silencio al editar.
    const auto bad = [&](const std::function<void(nlohmann::ordered_json &)> &change, const char *expected) {
      nlohmann::ordered_json broken = json;
      change(broken);
      std::string cause;
      const bool refused = !ReadRig(broken, cause).has_value() && Contains(cause, expected);
      if (!refused) {
        std::fprintf(stderr, "TestMotion: expected '%s' and got '%s'\n", expected, cause.c_str());
      }
      return refused;
    };
    EXPECT_TRUE(bad([](nlohmann::ordered_json &rig) { rig["bones"] = 3; }, "'bones' must be a list of bones"));
    EXPECT_TRUE(bad([](nlohmann::ordered_json &rig) { rig["bones"][0].erase("length"); }, "each bone must have socket"));
    EXPECT_TRUE(bad([](nlohmann::ordered_json &rig) { rig["bones"][0]["length"]["E"] = 12; }, "the length of the bone 'knee'"));
    EXPECT_TRUE(bad([](nlohmann::ordered_json &rig) { rig["motion"] = nlohmann::ordered_json::array(); }, "'motion' must map each action"));
    EXPECT_TRUE(bad([](nlohmann::ordered_json &rig) { rig["motion"]["walk"]["speed"] = 2; }, "'motion.walk' must have"));
    EXPECT_TRUE(bad([](nlohmann::ordered_json &rig) { rig["motion"]["walk"]["advance"]["E"] = "fast"; }, "'motion.walk.advance'"));
    EXPECT_TRUE(bad([](nlohmann::ordered_json &rig) { rig["motion"]["walk"]["support"][0].erase("to"); }, "each support of 'motion.walk'"));
    EXPECT_TRUE(bad([](nlohmann::ordered_json &rig) { rig["motion"]["walk"]["silhouette"] = 5; }, "'motion.walk.silhouette'"));

    std::optional<RigDocument> document = RigDocument::FromDraft(*read, problem);
    EXPECT_TRUE(document.has_value());
    if (!document) {
      return;
    }
    const RigDraft &rig = document->Rig();
    // Renombrar un socket lleva su nombre a su hueso y a sus apoyos.
    EXPECT_TRUE(document->RenameSocket("foot", "sole", problem) && rig.bones[1].socket == "sole" && rig.motion.at("walk").support[0].socket == "sole" &&
                rig.motion.at("idle").support[0].socket == "sole");
    EXPECT_TRUE(document->Undo() && rig.bones[1].socket == "foot" && rig.motion.at("walk").support[0].socket == "foot");
    // Quitarlo se lleva su hueso y sus apoyos; el movimiento que ya no dice nada desaparece.
    EXPECT_TRUE(document->RemoveSocket("foot", problem) && rig.bones.size() == 1 && rig.bones[0].socket == "knee" && rig.motion.at("walk").support.empty() &&
                rig.motion.at("walk").silhouette.has_value() && !rig.motion.contains("idle"));
    EXPECT_TRUE(document->Undo() && rig.bones.size() == 2 && rig.motion.size() == 2);
    // Una vista que la acción deja de dibujar se lleva su avance; los huesos siguen midiendo mientras otra acción la dibuje.
    EXPECT_TRUE(document->AuthorView("walk", CharacterView::S, 8, CharacterView::E, problem));
    EXPECT_TRUE(document->RemoveView("walk", CharacterView::E) && !rig.motion.at("walk").advance[east] && rig.motion.at("walk").support.size() == 1 &&
                rig.bones.size() == 2 && rig.bones[0].lengths[east].has_value());
    EXPECT_TRUE(document->Undo() && rig.motion.at("walk").advance[east].has_value());
    // Quitar la acción quita su movimiento; y sin ninguna pose de lado, los rangos de lado no miden nada.
    EXPECT_TRUE(document->RemoveAction("walk", problem) && !rig.motion.contains("walk") && rig.motion.contains("idle") && rig.bones.size() == 2);
    EXPECT_TRUE(document->RemoveView("idle", CharacterView::E) && rig.bones.empty() && rig.motion.at("idle").support.size() == 1);
    EXPECT_TRUE(document->Undo() && document->Undo() && rig.bones.size() == 2 && rig.motion.size() == 2);
  }
int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  TestDocument();
  TestFiles();
  TestSession();
  TestMotion();
  return TestSupport::Result();
}
