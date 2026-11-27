// Plantillas de clip (5E.3, 04 §13.2; FAB-08 en su parte de 5E): la caminata del personaje de prueba, hecha con la línea de tiempo, se guarda
// como plantilla de clip del catálogo y se deriva en otro personaje compatible, que tiene su propio rig con un socket más. La derivada
// reproduce la caminata, su cobertura se valida por definición y editarla no toca la plantilla ni el clip del primero.
#include "CharacterLab/ClipTemplate.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/Review.h"
#include "CharacterLab/RigDocument.h"
#include "CharacterLab/RigFile.h"
#include "CharacterLab/Workbench.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "WalkerFixture.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {
  using namespace WalkerFixture;
  using Catalog = std::shared_ptr<const CharacterCatalog2D>;

  // Dónde lleva la mano derecha el segundo personaje, vista desde su cuerpo: un socket que el primero no tiene.
  constexpr Local HAND{2, -5, 18};

  // El segundo personaje: la definición runner, con las mismas piezas y su propio rig, runner.v1, que tiene los sockets del primero y una
  // mano. Solo dibuja el reposo. Se añade a la versión de partida antes de abrirla.
  bool AddRunner(const fs::path &root, std::string &problem) {
    std::optional<RigDocument> made = RigDocument::Create("runner.v1", CANVAS, FEET, 8, "topdown", problem);
    if (!made) {
      return false;
    }
    RigDocument &document = *made;
    bool done = true;
    for (std::size_t s = 1; s < SOCKETS.size(); ++s) {
      done = done && document.AddSocket(SOCKETS[s], PARENTS[s], problem);
    }
    done = done && document.AddSocket("hand.right", "pelvis", problem);
    for (const char *layer : {"leg.left", "leg.right", "torso", "head"}) {
      done = done && document.AddLayer(layer, problem);
    }
    done = done && document.AddAction("idle", "idle", problem);
    for (const CharacterView view : VIEWS) {
      done = done && document.AuthorView("idle", view, 2, std::nullopt, problem);
      for (int frame = 0; frame < 2; ++frame) {
        std::vector<CharacterPoint> pose = PoseOf("idle", view, frame);
        pose.push_back(Project(view, HAND));
        (void)document.SetPose("idle", view, static_cast<std::size_t>(frame), pose);
      }
    }
    if (!done) {
      return false;
    }
    const fs::path folder = root / "Content" / "Characters" / "Walker" / "1.0.0";
    RootFixture::Write(folder / "rigs" / "runner.v1.json", RigBytes(document.Rig()));
    OrderedJson definition = OrderedJson::parse(RootFixture::Read(folder / "definitions" / "walker.json"));
    definition["definitionId"] = "runner";
    definition["representations"]["2d"] = "runner.v1";
    RootFixture::Write(folder / "definitions" / "runner.json", definition.dump(2) + "\n");
    OrderedJson manifest = OrderedJson::parse(RootFixture::Read(folder / "catalog.json"));
    manifest["definitions"].push_back("definitions/runner.json");
    manifest["rigs2d"].push_back("rigs/runner.v1.json");
    RootFixture::Write(folder / "catalog.json", manifest.dump(2) + "\n");
    return true;
  }

  // Lo que muestrea un actor del juego con un clip, paso a paso: su cuadro y las marcas que emite.
  std::vector<SampledStep> Played(const Catalog &catalog, const char *definition, const char *action, const std::vector<float> &steps) {
    AnimationManager animations;
    CharacterSprite2D actor(catalog, definition, animations, 5);
    std::vector<SampledStep> played;
    if (!actor.Valid() || !actor.SetAction(action)) {
      return played;
    }
    (void)actor.Restart();
    (void)actor.TakeMarks();
    (void)actor.Restart();
    for (const float step : steps) {
      animations.AdvanceGroup(5, step);
      SampledStep taken;
      taken.frame = actor.Frame();
      for (const CharacterMarkEvent &event : actor.TakeMarks()) {
        taken.marks.push_back(event.mark);
      }
      taken.finished = actor.Finished();
      played.push_back(std::move(taken));
    }
    return played;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_characterlab_cliptemplates");
  const fs::path root = workspace.Root() / "Hecho";
  const fs::path content = root / "Content";
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
  std::string problem;
  std::vector<std::string> problems;
  const bool seeded = Seed(root, problem) && AddRunner(root, problem);
  EXPECT_TRUE(seeded);
  if (!seeded) {
    std::fprintf(stderr, "seed: %s\n", problem.c_str());
    return TestSupport::Result();
  }
  const std::vector<ActionSpec> actions = Actions();
  const CharacterView east = CharacterView::E;

  Workbench bench;
  int revision = 1;
  bench.Sync(root, Games(generator, root), revision);
  EXPECT_TRUE(bench.Select("Pista") && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "walker-test@1.0.0");
  Catalog catalog = bench.Catalog().catalog;
  if (!catalog) {
    Print(bench.Catalog().problems, "catálogo de partida");
    return TestSupport::Result();
  }
  const auto reopen = [&](const char *version) {
    bench.Sync(root, Games(generator, root), ++revision);
    catalog = bench.Catalog().catalog;
    const bool same = catalog && catalog->Identity() == std::string("walker-test@") + version;
    EXPECT_TRUE(same);
    if (!same) {
      std::fprintf(stderr, "expected walker-test@%s and the catalog is %s\n", version, catalog ? catalog->Identity().c_str() : "missing");
      Print(bench.Catalog().problems, "catálogo");
    }
    return same;
  };

  // 1. La caminata del primer personaje, con la línea de tiempo, publicada: 1.1.0.
  EXPECT_TRUE(bench.EditRig("walker.v1", problem) && bench.Rig() != nullptr);
  if (bench.Rig() == nullptr) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(Animate(*bench.Rig(), actions[1], problem) && bench.CheckRig());
  std::optional<PublishPlan> plan = bench.PlanRigPublish(problems);
  Print(problems, "caminata");
  EXPECT_TRUE(plan && plan->to.catalogVersion == "1.1.0" && bench.PublishRig(generator, *plan).ok);
  if (!reopen("1.1.0")) {
    return TestSupport::Result();
  }

  // 2. Guardarla como plantilla de clip: una MINOR que la cita en clipTemplates, detrás de clips2d. Ni el rig ni el clip cambian.
  problems.clear();
  EXPECT_FALSE(bench.PlanClipTemplatePublish("walk", "Walk", problems).has_value() || !AnyWith(problems, {"a clip template ID uses lowercase"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanClipTemplatePublish("walk", "con.walk", problems).has_value() || !AnyWith(problems, {"reserved by Windows"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanClipTemplatePublish("jump", "jump.biped", problems).has_value() || !AnyWith(problems, {"choose one of its actions"}));
  problems.clear();
  plan = bench.PlanClipTemplatePublish("walk", "walk.biped", problems);
  Print(problems, "plantilla");
  EXPECT_TRUE(plan && plan->clipTemplate == "walk.biped" && !plan->patch && plan->to.catalogVersion == "1.2.0" && plan->rig.empty() && plan->files.size() == 1 &&
              plan->files[0].path == "cliptemplates/walk.biped.json" && plan->listed.size() == 1 && plan->listed[0].list == "clipTemplates");
  EXPECT_TRUE(plan && std::ranges::find(plan->created, std::string("Characters/Walker/1.2.0/cliptemplates/walk.biped.json")) != plan->created.end());
  const std::string expectedBytes = ClipTemplateBytes(bench.Rig()->Rig(), *bench.Clip("walk"), "walk", "walk.biped", {}, problem).value_or("");
  EXPECT_TRUE(plan && bench.PublishTemplate(generator, *plan).ok);
  if (!reopen("1.2.0")) {
    return TestSupport::Result();
  }
  const std::string templateBytes = RootFixture::Read(content / "Characters/Walker/1.2.0/cliptemplates/walk.biped.json");
  const CharacterClipTemplate2D *saved = catalog->FindClipTemplate("walk.biped");
  EXPECT_TRUE(!templateBytes.empty() && templateBytes == expectedBytes && saved != nullptr && catalog->ClipTemplates().size() == 1);
  if (saved == nullptr) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(saved->clip.frames == 8 && saved->clip.fps == 8.f && saved->clip.loop && saved->clip.entryMarks == (std::vector<std::string>{"walk.start"}) &&
              saved->clip.marks.size() == 2 && saved->rigRevision == 1 && saved->scale == 1 && saved->canvas == CANVAS && saved->root == FEET &&
              saved->sockets.size() == SOCKETS.size() && saved->motion.support.size() == 2 && saved->clip.templateId.empty());
  for (const CharacterView view : VIEWS) {
    const CharacterPoseFrames2D &frames = saved->poses[static_cast<std::size_t>(view)];
    bool same = frames.size() == 8;
    for (int frame = 0; same && frame < 8; ++frame) {
      same = frames[static_cast<std::size_t>(frame)] == PoseOf("walk", view, frame);
    }
    EXPECT_TRUE(same);
  }
  {
    const OrderedJson manifest = OrderedJson::parse(RootFixture::Read(content / "Characters/Walker/1.2.0/catalog.json"));
    std::vector<std::string> keys;
    for (const auto &item : manifest.items()) {
      keys.push_back(item.key());
    }
    const auto clips = std::ranges::find(keys, std::string("clips2d"));
    EXPECT_TRUE(manifest["clipTemplates"] == OrderedJson::array({"cliptemplates/walk.biped.json"}) && clips != keys.end() && clips + 1 != keys.end() &&
                *(clips + 1) == "clipTemplates");
    for (const char *file : {"clips/walk.json", "rigs/walker.v1.json", "parts/legs.json"}) {
      EXPECT_TRUE(RootFixture::Read(content / "Characters/Walker/1.2.0" / file) == RootFixture::Read(content / "Characters/Walker/1.1.0" / file));
    }
  }
  // Una plantilla publicada no cambia: otra con su ID no se publica.
  problems.clear();
  EXPECT_FALSE(bench.PlanClipTemplatePublish("walk", "walk.biped", problems).has_value() || !AnyWith(problems, {"already publishes the clip template 'walk.biped'"}));
  // Varias acciones a la vez (5E.5, 04 §19): cada una con su plantilla, en una sola versión. Sin acciones, con una que el rig no tiene o
  // con dos plantillas del mismo ID, no se prepara. Preparar no escribe nada: las versiones de abajo siguen igual.
  {
    std::vector<ClipTemplateRequest> requests(2);
    requests[0].action = "idle";
    requests[0].templateId = "idle.biped";
    requests[1].action = "walk";
    requests[1].templateId = "walk.again";
    problems.clear();
    const std::optional<PublishPlan> both = bench.PlanClipTemplatesPublish(requests, problems);
    Print(problems, "dos plantillas");
    EXPECT_TRUE(both && !both->patch && both->to.catalogVersion == "1.3.0" && both->clipTemplates == 2 && both->clipTemplate == "idle.biped" && both->files.size() == 2 &&
                both->listed.size() == 2 && both->files[1].path == "cliptemplates/walk.again.json");
    requests[1].templateId = "idle.biped";
    problems.clear();
    EXPECT_FALSE(bench.PlanClipTemplatesPublish(requests, problems).has_value() || !AnyWith(problems, {"the clip template 'idle.biped' is listed twice"}));
    requests[1].templateId = "jump.biped";
    requests[1].action = "jump";
    problems.clear();
    EXPECT_FALSE(bench.PlanClipTemplatesPublish(requests, problems).has_value() || !AnyWith(problems, {"'jump' is not one"}));
    problems.clear();
    EXPECT_FALSE(bench.PlanClipTemplatesPublish({}, problems).has_value() || !AnyWith(problems, {"choose at least one action"}));
  }
  // Lo que no es una plantilla: una acción sin ninguna vista dibujada, o un clip que no es el de la acción.
  {
    RigDraft bare = bench.Rig()->Rig();
    bare.poses.erase("walk");
    EXPECT_FALSE(ClipTemplateJson(bare, *bench.Clip("walk"), "walk", "walk.bare", {}, problem).has_value() || !Contains(problem, "has no drawn view"));
    EXPECT_FALSE(ClipTemplateJson(bench.Rig()->Rig(), *bench.Clip("idle"), "walk", "walk.other", {}, problem).has_value() || !Contains(problem, "that plays the clip 'idle'"));
    CharacterSource2D source;
    source.path = "Docs/Resources/pack/Walk.aseprite";
    source.sha256 = std::string(64, 'b');
    const std::optional<OrderedJson> sourced = ClipTemplateJson(bench.Rig()->Rig(), *bench.Clip("walk"), "walk", "walk.sourced", {source}, problem);
    EXPECT_TRUE(sourced && (*sourced)["sources"].size() == 1 && (*sourced)["sources"][0]["path"] == "Docs/Resources/pack/Walk.aseprite");
  }

  // 3. Derivarla en el segundo personaje (04 §13.2): en su rig nace la acción con un clip propio, que cita la plantilla y la versión del
  // catálogo que la publica. Sus poses son las de la plantilla, y la mano, que la plantilla no coloca, sigue a la pelvis como en reposo.
  EXPECT_TRUE(bench.EditRig("runner.v1", problem) && bench.Rig() != nullptr && bench.Rig()->Rig().id == "runner.v1");
  if (bench.Rig() == nullptr || bench.Rig()->Rig().id != "runner.v1") {
    return TestSupport::Result();
  }
  EXPECT_FALSE(bench.DeriveClip("nobody", "walk", "walk.runner", problem) || !Contains(problem, "publishes no clip template 'nobody'"));
  EXPECT_FALSE(bench.DeriveClip("walk.biped", "idle", "idle.runner", problem) || !Contains(problem, "already has the action 'idle'"));
  EXPECT_FALSE(bench.DeriveClip("walk.biped", "walk", "walk", problem) || !Contains(problem, "already has a clip 'walk'"));
  EXPECT_FALSE(bench.DeriveClip("walk.biped", "Walk", "walk.runner", problem) || !Contains(problem, "choose the action and the ID of its clip"));
  const RigDraft before = bench.Rig()->Rig();
  problem.clear();
  const bool derived = bench.DeriveClip("walk.biped", "walk", "walk.runner", problem);
  EXPECT_TRUE(derived);
  if (!derived) {
    std::fprintf(stderr, "derivar: %s\n", problem.c_str());
    return TestSupport::Result();
  }
  {
    const RigDraft &rig = bench.Rig()->Rig();
    const std::size_t hand = *rig.SocketIndex("hand.right");
    const auto clip = rig.clips.find("walk.runner");
    EXPECT_TRUE(rig.actions.contains("walk") && rig.actions.at("walk") == "walk.runner" && clip != rig.clips.end() && clip->second.templateId == "walk.biped" &&
                clip->second.templateVersion == "walker-test@1.2.0" && clip->second.frames == 8 && clip->second.marks.size() == 2);
    bool placed = true;
    for (const CharacterView view : VIEWS) {
      const RigFrames *frames = rig.Pose("walk", view);
      const std::vector<CharacterPoint> rest = PoseOf("idle", view, 0);
      const CharacterPoint offset{Project(view, HAND).x - rest[PELVIS].x, Project(view, HAND).y - rest[PELVIS].y};
      placed = placed && frames != nullptr && frames->size() == 8;
      for (std::size_t f = 0; placed && f < 8; ++f) {
        const std::vector<CharacterPoint> pose = PoseOf("walk", view, static_cast<int>(f));
        for (std::size_t s = 0; s < pose.size(); ++s) {
          placed = placed && (*frames)[f][s] == pose[s];
        }
        placed = placed && (*frames)[f][hand] == (CharacterPoint{pose[PELVIS].x + offset.x, pose[PELVIS].y + offset.y});
      }
    }
    EXPECT_TRUE(placed);
    EXPECT_TRUE(rig.motion.contains("walk") && rig.motion.at("walk") == saved->motion);
    // Es un solo paso: deshacerlo deja el rig como estaba, y rehacerlo lo devuelve.
    EXPECT_TRUE(bench.Rig()->Undo() && bench.Rig()->Rig() == before && bench.Rig()->Redo() && bench.Rig()->Rig().actions.contains("walk"));
  }
  EXPECT_TRUE(bench.CheckRig());
  if (!bench.RigChecked().catalog) {
    Print(bench.RigChecked().problems, "derivada");
  }
  problems.clear();
  plan = bench.PlanRigPublish(problems);
  Print(problems, "derivada");
  EXPECT_TRUE(plan && !plan->patch && plan->to.catalogVersion == "1.3.0" && plan->newClips == (std::vector<std::string>{"clips/walk.runner.json"}) && plan->files.size() == 1 &&
              plan->users == (std::vector<std::string>{"runner"}));
  EXPECT_TRUE(plan && bench.PublishRig(generator, *plan).ok);
  if (!reopen("1.3.0")) {
    return TestSupport::Result();
  }
  {
    const CharacterClip2D *clip = catalog->FindClip("walk.runner");
    const CharacterRig2D *runner = catalog->FindRig("runner.v1");
    const CharacterRig2D *walker = catalog->FindRig("walker.v1");
    CharacterProblems coverage;
    EXPECT_TRUE(clip != nullptr && clip->templateId == "walk.biped" && clip->templateVersion == "walker-test@1.2.0" && runner != nullptr && walker != nullptr &&
                catalog->ClipOf(*runner, "walk") == clip && catalog->Model().Covers("runner", "2d", coverage) && coverage.empty());
    // 4. La derivada reproduce la caminata: el actor del segundo personaje da los mismos cuadros y las mismas marcas que el del primero, y
    // sus sockets comunes están en el mismo sitio en cada cuadro.
    const std::vector<float> steps = {0.05f, 0.1f, 0.125f, 0.3f, 0.02f, 0.4f, 0.07f, 1.f, 0.0625f, 0.26f, 0.5f, 0.01f};
    const std::vector<SampledStep> first = Played(catalog, "walker", "walk", steps);
    const std::vector<SampledStep> second = Played(catalog, "runner", "walk", steps);
    EXPECT_TRUE(first.size() == steps.size() && first == second && clip != nullptr && SampleClip(*clip, steps) == first);
    bool same = runner != nullptr && walker != nullptr;
    for (const CharacterView view : VIEWS) {
      for (std::size_t f = 0; same && f < 8; ++f) {
        for (std::size_t s = 0; same && s < SOCKETS.size(); ++s) {
          same = (*runner->Pose("walk", view))[f][*runner->SocketIndex(SOCKETS[s])] == (*walker->Pose("walk", view))[f][s];
        }
      }
    }
    EXPECT_TRUE(same);
  }

  // 5. Editar la derivada no toca la plantilla ni el clip del primer personaje: su frecuencia pasa a 12 y es PATCH.
  {
    CharacterClip2D faster = *bench.Clip("walk.runner");
    faster.fps = 12.f;
    EXPECT_TRUE(bench.Rig()->SetClip(faster, problem) && bench.CheckRig());
    problems.clear();
    plan = bench.PlanRigPublish(problems);
    Print(problems, "editar la derivada");
    EXPECT_TRUE(plan && plan->patch && plan->to.catalogVersion == "1.3.1" && plan->files.size() == 1 && plan->files[0].path == "clips/walk.runner.json");
    EXPECT_TRUE(plan && bench.PublishRig(generator, *plan).ok);
    if (!reopen("1.3.1")) {
      return TestSupport::Result();
    }
    const CharacterClip2D *clip = catalog->FindClip("walk.runner");
    EXPECT_TRUE(clip != nullptr && clip->fps == 12.f && clip->templateId == "walk.biped" && clip->templateVersion == "walker-test@1.2.0" && catalog->FindClip("walk")->fps == 8.f &&
                catalog->FindClipTemplate("walk.biped")->clip.fps == 8.f);
    EXPECT_TRUE(RootFixture::Read(content / "Characters/Walker/1.3.1/cliptemplates/walk.biped.json") == templateBytes &&
                RootFixture::Read(content / "Characters/Walker/1.3.1/clips/walk.json") == RootFixture::Read(content / "Characters/Walker/1.1.0/clips/walk.json"));
  }

  // 6. Compatible es la misma revisión de rig, la misma escala y todos sus sockets (04 §13.2). Y derivar no salta los rangos del rig (R46):
  // si una pose saca una articulación del suyo, no cambia nada.
  {
    const CharacterClipTemplate2D *source = catalog->FindClipTemplate("walk.biped");
    RigDraft other = bench.Rig()->Rig();
    other.revision = 2;
    EXPECT_FALSE(CanDeriveClip(other, *source, problem) || !Contains(problem, "is for rigs of revision 1 and scale 1") || !Contains(problem, "has revision 2, scale 1"));
    other = bench.Rig()->Rig();
    other.scale = 2;
    EXPECT_FALSE(CanDeriveClip(other, *source, problem) || !Contains(problem, "has revision 1, scale 2"));
    std::optional<RigDocument> small = RigDocument::Create("small.v9", CANVAS, FEET, 8, "topdown", problem);
    EXPECT_TRUE(small && small->AddSocket("pelvis", "root", problem));
    if (small) {
      const RigDraft unchanged = small->Rig();
      EXPECT_FALSE(DeriveClip(*small, *source, "walker-test@1.3.1", "walk", "walk.small", problem) || !Contains(problem, "which the rig 'small.v9' does not have"));
      EXPECT_TRUE(small->Rig() == unchanged);
    }
    // El rig del segundo personaje como estaba antes de derivar, con la rodilla casi recta de lado: la caminata no cabe en ese rango.
    std::optional<RigDocument> stiff = RigDocument::FromDraft(before, problem);
    EXPECT_TRUE(stiff && stiff->AddJoint("knee.left", "foot.left", problem) && stiff->SetLimits(0, east, std::array<double, 2>{-1.0, 1.0}, problem));
    if (stiff) {
      const RigDraft limited = stiff->Rig();
      EXPECT_FALSE(DeriveClip(*stiff, *source, "walker-test@1.3.1", "stroll", "stroll", problem) || !Contains(problem, "the joint 'knee.left' would leave its range in view E"));
      EXPECT_TRUE(stiff->Rig() == limited && !stiff->Rig().actions.contains("stroll") && !stiff->Rig().clips.contains("stroll"));
    }
    // Los pies pueden estar en el borde de abajo del lienzo, como en un rig lateral con los pies en su última fila: se deriva igual.
    std::optional<RigDocument> edge = RigDocument::Create("edge.v1", CharacterPoint{16, 16}, CharacterPoint{8, 16}, 4, "side-scroller", problem);
    EXPECT_TRUE(edge && edge->AddSocket("pelvis", "root", problem));
    if (edge) {
      CharacterClipTemplate2D low;
      low.clip.id = "step";
      low.clip.frames = 2;
      low.clip.fps = 4.f;
      low.canvas = CharacterPoint{16, 16};
      low.root = CharacterPoint{8, 16};
      low.sockets = {"root", "pelvis"};
      std::vector<CharacterPoint> first;
      first.push_back(CharacterPoint{8, 16});
      first.push_back(CharacterPoint{8, 9});
      std::vector<CharacterPoint> second;
      second.push_back(CharacterPoint{8, 16});
      second.push_back(CharacterPoint{9, 8});
      CharacterPoseFrames2D &placed = low.poses[static_cast<std::size_t>(CharacterView::E)];
      placed.push_back(first);
      placed.push_back(second);
      problem.clear();
      EXPECT_TRUE(DeriveClip(*edge, low, "walker-test@1.3.1", "step", "step.edge", problem) && problem.empty());
      const RigFrames *frames = edge->Rig().Pose("step", CharacterView::E);
      EXPECT_TRUE(frames != nullptr && frames->size() == 2 && (*frames)[0] == first && (*frames)[1] == second);
    }
  }
  return TestSupport::Result();
}
