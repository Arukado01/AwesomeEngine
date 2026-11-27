// Biblioteca de recursos (5E.3, 04 §14.2 y la fila «Biblioteca» de 04 §7): un juego publica un paquete compartido con una pieza, una plantilla
// de rig y una de clip; otros dos juegos de la raíz insertan de él la pieza, por importación declarada, las plantillas, por copia con su
// procedencia, y una paleta. El paquete se actualiza y cada consumidor decide cuándo pasa a la versión nueva; los originales siguen legibles.
#include "CharacterLab/Library.h"
#include "CharacterLab/Palette.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/RigDocument.h"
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

  // Un juego consumidor: su catálogo es el de partida del personaje de prueba, con otro ID y en su propia carpeta.
  bool AddConsumer(const fs::path &root, const char *game, const char *catalogId, const char *owner) {
    if (RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", game, "--profile", "minimal@1", "--enable", "character-2d"}) != 0) {
      return false;
    }
    const fs::path content = root / "Content";
    const fs::path to = content / "Characters" / owner / "1.0.0";
    std::error_code error;
    fs::create_directories(to.parent_path(), error);
    fs::copy(content / "Characters" / "Walker" / "1.0.0", to, fs::copy_options::recursive, error);
    if (error) {
      return false;
    }
    OrderedJson manifest = OrderedJson::parse(RootFixture::Read(to / "catalog.json"));
    manifest["catalogId"] = catalogId;
    manifest["pages"][0]["texture"] = std::string(owner) + "/1.0.0/pieces.png";
    RootFixture::Write(to / "catalog.json", manifest.dump(2) + "\n");
    RootFixture::Write(content / "Textures" / owner / "1.0.0" / "pieces.png", RootFixture::Read(content / "Textures" / "Walker" / "1.0.0" / "pieces.png"));
    const AeProject::CharacterCatalogRef reference{catalogId, "1.0.0", std::string("Characters/") + owner + "/1.0.0/catalog.json"};
    const fs::path descriptor = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath(game));
    RootFixture::Write(descriptor, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(descriptor), reference));
    return true;
  }

  OrderedJson ManifestOf(const fs::path &content, const CharacterCatalog2D &catalog) {
    return OrderedJson::parse(RootFixture::Read(content / AeProject::Text::PathFromUtf8(catalog.Reference().manifest)), nullptr, false);
  }

  std::size_t Count(const std::vector<LibraryItem> &items, LibraryKind kind) {
    return static_cast<std::size_t>(std::ranges::count(items, kind, &LibraryItem::kind));
  }

  const LibraryItem *Find(const std::vector<LibraryItem> &items, LibraryKind kind, const char *id, const char *origin) {
    const auto found = std::ranges::find_if(items, [&](const LibraryItem &item) { return item.kind == kind && item.id == id && item.origin == origin; });
    return found != items.end() ? &*found : nullptr;
  }

  // Alguna página del catálogo es de ese catálogo exacto: las piezas importadas se resuelven con la versión declarada.
  bool HasPageOf(const CharacterCatalog2D &catalog, const char *identity) {
    return std::ranges::any_of(catalog.Pages(), [&](const CharacterPage2D &page) { return page.catalog == identity; });
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_characterlab_library");
  const fs::path root = workspace.Root() / "Hecho";
  const fs::path content = root / "Content";
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
  std::string problem;
  std::vector<std::string> problems;
  const bool seeded = Seed(root, problem) && AddConsumer(root, "Campo", "campo-test", "Campo") && AddConsumer(root, "Monte", "monte-test", "Monte");
  EXPECT_TRUE(seeded);
  if (!seeded) {
    std::fprintf(stderr, "seed: %s\n", problem.c_str());
    return TestSupport::Result();
  }
  const std::vector<ActionSpec> actions = Actions();

  Workbench bench;
  int revision = 1;
  Catalog catalog;
  // Abre un proyecto, o lo vuelve a leer después de publicar, y comprueba la versión de su catálogo.
  const auto open = [&](const char *project, const char *identity) {
    bench.Sync(root, Games(generator, root), ++revision);
    const bool selected = bench.Select(project);
    catalog = bench.Catalog().catalog;
    const bool same = selected && catalog && catalog->Identity() == identity;
    EXPECT_TRUE(same);
    if (!same) {
      std::fprintf(stderr, "expected %s in %s and the catalog is %s\n", identity, project, catalog ? catalog->Identity().c_str() : "missing");
      Print(bench.Catalog().problems, project);
    }
    return same;
  };
  // Publica un plan de la biblioteca o de plantilla y vuelve a abrir el proyecto en la versión que nace.
  const auto publish = [&](const char *project, const std::optional<PublishPlan> &plan, const char *identity, const char *what) {
    Print(problems, what);
    const bool planned = plan.has_value() && plan->to.catalogId + "@" + plan->to.catalogVersion == identity && !plan->patch;
    EXPECT_TRUE(planned);
    if (!planned) {
      std::fprintf(stderr, "%s: expected a plan for %s and it is %s\n", what, identity, plan ? (plan->to.catalogId + "@" + plan->to.catalogVersion).c_str() : "missing");
      return false;
    }
    const PublishResult result = bench.PublishTemplate(generator, *plan);
    EXPECT_TRUE(result.ok);
    if (!result.ok) {
      std::fprintf(stderr, "%s: %s\n", what, result.message.c_str());
      return false;
    }
    return open(project, identity);
  };

  // 1. El juego Pista hace la caminata, guarda su rig como plantilla y la caminata como plantilla de clip, y tiene una paleta.
  if (!open("Pista", "walker-test@1.0.0")) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(bench.EditRig("walker.v1", problem) && bench.Rig() != nullptr);
  if (bench.Rig() == nullptr) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(Animate(*bench.Rig(), actions[1], problem) && bench.CheckRig());
  {
    const std::optional<PublishPlan> plan = bench.PlanRigPublish(problems);
    Print(problems, "caminata");
    EXPECT_TRUE(plan && plan->to.catalogVersion == "1.1.0" && bench.PublishRig(generator, *plan).ok);
  }
  if (!open("Pista", "walker-test@1.1.0")) {
    return TestSupport::Result();
  }
  problems.clear();
  if (!publish("Pista", bench.PlanTemplatePublish("biped.base", problems), "walker-test@1.2.0", "plantilla de rig")) {
    return TestSupport::Result();
  }
  problems.clear();
  if (!publish("Pista", bench.PlanClipTemplatePublish("walk", "walk.biped", problems), "walker-test@1.3.0", "plantilla de clip")) {
    return TestSupport::Result();
  }
  Palette skin;
  skin.name = "skin";
  skin.colors = {Rgba{240, 200, 160, 255}, Rgba{200, 150, 110, 255}, Rgba{120, 80, 60, 255}};
  EXPECT_TRUE(bench.StorePalette(skin, problem));

  // 2. Publicar un paquete compartido con la cabeza y las dos plantillas (04 §14.2). Nace en su carpeta, valida solo y no cambia el juego.
  const fs::path pista = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Pista"));
  const std::string pistaBefore = RootFixture::Read(pista);
  const std::vector<std::string> head = {"head"};
  const std::vector<std::string> rigs = {"biped.base"};
  const std::vector<std::string> clips = {"walk.biped"};
  problems.clear();
  EXPECT_FALSE(bench.PlanPackage("Kit", "BipedKit", head, rigs, clips, problems).has_value() || !AnyWith(problems, {"a package ID uses lowercase"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanPackage("biped-kit", "kit-1", head, rigs, clips, problems).has_value() || !AnyWith(problems, {"the folder of a package uses ASCII letters and digits"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanPackage("biped-kit", "walker", head, rigs, clips, problems).has_value() || !AnyWith(problems, {"is the folder of the catalog of the game"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanPackage("biped-kit", "BipedKit", {}, {}, {}, problems).has_value() || !AnyWith(problems, {"choose at least one part or template"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanPackage("biped-kit", "BipedKit", {"nose", "head", "head"}, {"nobody"}, {"nothing"}, problems).has_value() ||
               !AnyWith(problems, {"has no part 'nose'"}) || !AnyWith(problems, {"the part 'head' is listed twice"}) || !AnyWith(problems, {"publishes no rig template 'nobody'"}) ||
               !AnyWith(problems, {"publishes no clip template 'nothing'"}));
  problems.clear();
  std::optional<PackagePlan> package = bench.PlanPackage("biped-kit", "BipedKit", head, rigs, clips, problems);
  Print(problems, "paquete");
  // Lleva la pieza con su página, las dos plantillas, los clips que nombra la de rig y su manifiesto. Prepararlo no escribe en Content/.
  EXPECT_TRUE(package && package->to.catalogId == "biped-kit" && package->to.catalogVersion == "1.0.0" && package->to.manifest == "Characters/BipedKit/1.0.0/catalog.json" &&
              package->clips == (std::vector<std::string>{"idle", "walk"}) && package->files.size() == 7 && !fs::exists(content / "Characters" / "BipedKit") &&
              !fs::exists(content / "Textures" / "BipedKit"));
  if (!package) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(bench.Packages().empty());
  EXPECT_TRUE(bench.PublishPackage(*package).ok);
  {
    const std::vector<SharedPackage> &packages = bench.Packages();
    EXPECT_TRUE(packages.size() == 1 && packages[0].reference.catalogId == "biped-kit" && packages[0].reference.catalogVersion == "1.0.0" && packages[0].catalog &&
                packages[0].problems.empty());
    const Catalog shared = packages.empty() ? nullptr : packages[0].catalog;
    EXPECT_TRUE(shared && shared->Shared() && shared->Model().FindPart("head") != nullptr && shared->FindArt("head") != nullptr && shared->FindRigTemplate("biped.base") != nullptr &&
                shared->FindClipTemplate("walk.biped") != nullptr && shared->Rigs().empty() && shared->Model().Definitions().empty() && shared->Clips().size() == 2 &&
                shared->Model().Parts().size() == 1);
    for (const char *file : {"parts/head.json", "templates/biped.base.json", "cliptemplates/walk.biped.json", "clips/walk.json"}) {
      EXPECT_TRUE(RootFixture::Read(content / "Characters/BipedKit/1.0.0" / file) == RootFixture::Read(content / "Characters/Walker/1.3.0" / file));
    }
    EXPECT_TRUE(RootFixture::Read(content / "Textures/BipedKit/1.0.0/pieces.png") == RootFixture::Read(content / "Textures/Walker/1.3.0/pieces.png"));
    EXPECT_TRUE(RootFixture::Read(pista) == pistaBefore && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "walker-test@1.3.0");
  }
  // Publicarlo otra vez con los mismos bytes no cambia nada; otro paquete no cabe en su carpeta.
  EXPECT_TRUE(bench.PublishPackage(*package).ok);
  problems.clear();
  EXPECT_FALSE(bench.PlanPackage("other-kit", "BipedKit", head, {}, {}, problems).has_value() || !AnyWith(problems, {"is not a version of the shared package 'other-kit'"}));
  const std::string packageManifest = RootFixture::Read(content / "Characters/BipedKit/1.0.0/catalog.json");

  // 3. La biblioteca de Pista: los nueve tipos, lo del proyecto antes que lo de los paquetes, y el filtro por tipo y por texto.
  {
    const std::vector<ProjectPalette> palettes = RootPalettes(root, {"Campo", "Monte", "Pista"});
    EXPECT_TRUE(palettes.size() == 1 && palettes[0].project == "Pista" && palettes[0].name == "skin");
    const std::vector<LibraryItem> items = LibraryItems(*catalog, bench.Packages(), "Pista", palettes);
    EXPECT_TRUE(items.size() == 12 && Count(items, LibraryKind::Anatomy) == 4 && Count(items, LibraryKind::Rig) == 2 && Count(items, LibraryKind::Clip) == 2 &&
                Count(items, LibraryKind::Palette) == 1 && Count(items, LibraryKind::Family) == 1 && Count(items, LibraryKind::Perspective) == 2);
    EXPECT_TRUE(items.size() == 12 && items[0].id == "head" && items[0].origin.empty() && items[1].id == "legs" && items[2].id == "torso" && items[3].id == "head" &&
                items[3].origin == "biped-kit@1.0.0" && items[3].package == "biped-kit" && items[3].tags == "head");
    EXPECT_TRUE(Find(items, LibraryKind::Rig, "biped.base", "") != nullptr && Find(items, LibraryKind::Rig, "biped.base", "biped-kit@1.0.0") != nullptr &&
                Find(items, LibraryKind::Clip, "walk.biped", "biped-kit@1.0.0") != nullptr && Find(items, LibraryKind::Palette, "skin", "") != nullptr &&
                Find(items, LibraryKind::Family, "walker", "") != nullptr && Find(items, LibraryKind::Family, "walker", "")->tags == "walker" &&
                Find(items, LibraryKind::Perspective, "topdown", "") != nullptr && Find(items, LibraryKind::Perspective, "topdown", "")->tags == "walker.v1, biped.base");
    EXPECT_TRUE(FilterLibrary(items, LibraryKind::Clip, "").size() == 2 && FilterLibrary(items, std::nullopt, "BIPED").size() == 7 &&
                FilterLibrary(items, LibraryKind::Anatomy, "kit").size() == 1 && FilterLibrary(items, std::nullopt, "legs").size() == 1 &&
                FilterLibrary(items, LibraryKind::Weapon, "").empty() && FilterLibrary(items, std::nullopt, "").size() == 12 && FilterLibrary(items, std::nullopt, "zzz").empty());
    // Cada pieza va a su tipo por su slot (04 §10.1).
    EXPECT_TRUE(PartKind("head") == LibraryKind::Anatomy && PartKind("legs") == LibraryKind::Anatomy && PartKind("armor") == LibraryKind::Clothing &&
                PartKind("helmet") == LibraryKind::Clothing && PartKind("weapon.right") == LibraryKind::Weapon && PartKind("shield.back") == LibraryKind::Weapon &&
                PartKind("tool.right") == LibraryKind::Weapon && PartKind("hat") == LibraryKind::Accessory && PartKind("backpack") == LibraryKind::Accessory);
  }

  // 4. El juego Campo inserta del paquete la plantilla de rig, la de clip, la pieza y la paleta.
  if (!open("Campo", "campo-test@1.0.0")) {
    return TestSupport::Result();
  }
  {
    // Desde Campo, la paleta es de otro proyecto y las plantillas solo están en el paquete.
    const std::vector<LibraryItem> items = LibraryItems(*catalog, bench.Packages(), "Campo", RootPalettes(root, {"Campo", "Monte", "Pista"}));
    EXPECT_TRUE(Find(items, LibraryKind::Palette, "skin", "Pista") != nullptr && Find(items, LibraryKind::Rig, "biped.base", "") == nullptr &&
                Find(items, LibraryKind::Rig, "biped.base", "biped-kit@1.0.0") != nullptr && Count(items, LibraryKind::Anatomy) == 4);
  }
  problems.clear();
  EXPECT_FALSE(bench.PlanTemplateCopy("nowhere", TemplateKind::Rig, "biped.base", problems).has_value() || !AnyWith(problems, {"the root has no shared package 'nowhere'"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanTemplateCopy("biped-kit", TemplateKind::Clip, "biped.base", problems).has_value() || !AnyWith(problems, {"publishes no clip template 'biped.base'"}));
  // La plantilla de rig se copia con su procedencia y con el clip de la caminata, que nombra y Campo no tiene.
  problems.clear();
  std::optional<PublishPlan> plan = bench.PlanTemplateCopy("biped-kit", TemplateKind::Rig, "biped.base", problems);
  EXPECT_TRUE(plan && plan->copiedTemplate == "biped.base" && plan->package == "biped-kit@1.0.0" && plan->listed.size() == 1 && plan->listed[0].list == "rigTemplates" &&
              plan->listed[0].file == "templates/biped.base.json" && plan->newClips == (std::vector<std::string>{"clips/walk.json"}) && plan->files.size() == 2);
  if (!publish("Campo", plan, "campo-test@1.1.0", "copiar la plantilla de rig")) {
    return TestSupport::Result();
  }
  {
    const CharacterRigTemplate2D *copied = catalog->FindRigTemplate("biped.base");
    const std::string original = RootFixture::Read(content / "Characters/BipedKit/1.0.0/templates/biped.base.json");
    EXPECT_TRUE(copied != nullptr && copied->rig.sockets.size() == SOCKETS.size() && copied->rig.actions.size() == 2 && copied->sources.size() == 1 &&
                copied->sources[0].path == "biped-kit@1.0.0/templates/biped.base.json" && copied->sources[0].sha256 == Sha256Hex(original) && catalog->FindClip("walk") != nullptr &&
                catalog->FindRig("biped.base") == nullptr);
  }
  problems.clear();
  EXPECT_FALSE(bench.PlanTemplateCopy("biped-kit", TemplateKind::Rig, "biped.base", problems).has_value() || !AnyWith(problems, {"already publishes the rig template 'biped.base'"}));
  problems.clear();
  plan = bench.PlanTemplateCopy("biped-kit", TemplateKind::Clip, "walk.biped", problems);
  EXPECT_TRUE(plan && plan->listed.size() == 1 && plan->listed[0].list == "clipTemplates" && plan->files.size() == 1 && plan->newClips.empty());
  if (!publish("Campo", plan, "campo-test@1.2.0", "copiar la plantilla de clip")) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(catalog->FindClipTemplate("walk.biped") != nullptr && catalog->FindClipTemplate("walk.biped")->sources.size() == 1 &&
              catalog->FindClipTemplate("walk.biped")->sources[0].path == "biped-kit@1.0.0/cliptemplates/walk.biped.json");
  // De la copia se deriva: la caminata en el rig de Campo, con un clip suyo, y el dibujo de sus piezas en cada cuadro.
  EXPECT_TRUE(bench.EditRig("walker.v1", problem) && bench.Rig() != nullptr);
  if (bench.Rig() == nullptr) {
    return TestSupport::Result();
  }
  EXPECT_FALSE(bench.DeriveClip("walk.biped", "walk", "walk", problem) || !Contains(problem, "already has a clip 'walk'"));
  problem.clear();
  EXPECT_TRUE(bench.DeriveClip("walk.biped", "walk", "walk.campo", problem));
  if (!problem.empty()) {
    std::fprintf(stderr, "derivar: %s\n", problem.c_str());
  }
  for (const CharacterView view : VIEWS) {
    for (const Piece &piece : Pieces()) {
      EXPECT_TRUE(bench.Rig()->SetPieceFrames(piece.part, piece.fragment, "walk", view, DrawingsOf(piece, actions[1], view), problem));
    }
  }
  EXPECT_TRUE(bench.CheckRig());
  if (!bench.RigChecked().catalog) {
    Print(bench.RigChecked().problems, "derivada");
  }
  {
    problems.clear();
    const std::optional<PublishPlan> derived = bench.PlanRigPublish(problems);
    Print(problems, "derivada");
    EXPECT_TRUE(derived && derived->to.catalogVersion == "1.3.0" && bench.PublishRig(generator, *derived).ok);
  }
  if (!open("Campo", "campo-test@1.3.0")) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(catalog->FindClip("walk.campo") != nullptr && catalog->FindClip("walk.campo")->templateId == "walk.biped" &&
              catalog->FindClip("walk.campo")->templateVersion == "campo-test@1.2.0" && catalog->FindRig("walker.v1")->Pose("walk", CharacterView::E) != nullptr);

  // La pieza se importa: el manifiesto declara el paquete con su alias, su versión exacta y lo que toma de él.
  problems.clear();
  EXPECT_FALSE(bench.PlanPartImport("biped-kit", "Kit", "head", problems).has_value() || !AnyWith(problems, {"choose a part of the package and the alias"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanPartImport("biped-kit", "kit", "nose", problems).has_value() || !AnyWith(problems, {"the package biped-kit@1.0.0 has no part 'nose'"}));
  // Un juego no importa del catálogo de otro juego: solo de un paquete compartido.
  problems.clear();
  EXPECT_FALSE(PlanPartImport(root, "Campo", bench.Selected()->catalog, AeProject::CharacterCatalogRef{"walker-test", "1.3.0", "Characters/Walker/1.3.0/catalog.json"}, "pista",
                              "head", problems)
                   .has_value() ||
               !AnyWith(problems, {"walker-test@1.3.0 is the catalog of a game, not a shared package"}));
  problems.clear();
  plan = bench.PlanPartImport("biped-kit", "kit", "head", problems);
  EXPECT_TRUE(plan && plan->imported == "kit:head" && plan->package == "biped-kit@1.0.0" && plan->files.empty() && plan->listed.empty());
  if (!publish("Campo", plan, "campo-test@1.4.0", "importar la pieza")) {
    return TestSupport::Result();
  }
  {
    const OrderedJson manifest = ManifestOf(content, *catalog);
    const OrderedJson expected = OrderedJson::parse(R"([{"alias": "kit", "catalogId": "biped-kit", "catalogVersion": "1.0.0", "manifest": "Characters/BipedKit/1.0.0/catalog.json",
                                                         "exports": ["head"]}])");
    EXPECT_TRUE(manifest.is_object() && manifest["imports"] == expected && catalog->Model().FindPart("kit:head") != nullptr && catalog->FindArt("kit:head") != nullptr &&
                HasPageOf(*catalog, "biped-kit@1.0.0"));
    const std::optional<DeclaredImport> declared = ImportOf(root, bench.Selected()->catalog, "biped-kit");
    EXPECT_TRUE(declared && declared->alias == "kit" && declared->version == "1.0.0" && declared->exports == (std::vector<std::string>{"head"}) &&
                !ImportOf(root, bench.Selected()->catalog, "other-kit"));
  }
  problems.clear();
  EXPECT_FALSE(bench.PlanPartImport("biped-kit", "kit", "head", problems).has_value() || !AnyWith(problems, {"already imports 'kit:head'"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanPartImport("biped-kit", "other", "head", problems).has_value() || !AnyWith(problems, {"already imports biped-kit@1.0.0 with the alias 'kit'"}));
  // Admitirla en el slot es cosa de la definición, como cualquier pieza (5C.1); después un actor del juego la lleva.
  {
    SlotChange accept;
    accept.slot = "head";
    accept.accepts = {"head", "kit:head"};
    problems.clear();
    const std::optional<PublishPlan> accepted = bench.PlanDefinitionPublish("walker", std::vector<SlotChange>(1, accept), problems);
    Print(problems, "admitir la pieza");
    EXPECT_TRUE(accepted && accepted->to.catalogVersion == "1.5.0" && bench.PublishDefinition(generator, *accepted).ok);
  }
  if (!open("Campo", "campo-test@1.5.0")) {
    return TestSupport::Result();
  }
  {
    CharacterProblems appearanceProblems;
    std::optional<CharacterAppearance> appearance = catalog->Model().DefaultAppearance("walker", appearanceProblems);
    EXPECT_TRUE(appearance.has_value());
    if (appearance) {
      appearance->slots["head"].part = "kit:head";
      AnimationManager animations;
      CharacterSprite2D actor(catalog, "walker", animations, 3);
      EXPECT_TRUE(actor.Valid() && actor.ApplyAppearance(*appearance, appearanceProblems) && actor.SetAction("walk"));
      actor.SetView(CharacterView::E);
      // Su cabeza se dibuja con la página del paquete, en su versión exacta.
      bool fromPackage = false;
      for (const CharacterDrawFragment &fragment : actor.Fragments()) {
        fromPackage = fromPackage || (fragment.part == "kit:head" && fragment.page < catalog->Pages().size() && catalog->Pages()[fragment.page].catalog == "biped-kit@1.0.0" &&
                                      catalog->Pages()[fragment.page].texture == "BipedKit/1.0.0/pieces.png");
      }
      EXPECT_TRUE(fromPackage && actor.Fragments().size() == 6);
    }
  }
  // La paleta de Pista se copia a Campo; no pisa una que ya tenga.
  EXPECT_TRUE(CopyPalette(root, "Pista", "Campo", "skin").empty());
  bench.RefreshPalettes();
  EXPECT_TRUE(std::ranges::any_of(bench.Palettes(), [&](const Palette &palette) { return palette.name == "skin" && palette.colors == skin.colors; }));
  EXPECT_TRUE(Contains(CopyPalette(root, "Pista", "Campo", "skin"), "already has a palette named 'skin'") &&
              Contains(CopyPalette(root, "Campo", "Campo", "skin"), "already belongs to this project") && !CopyPalette(root, "Pista", "Campo", "nothing").empty());

  // 5. El juego Monte inserta lo mismo con otro alias. Ningún juego cita al otro: cada uno carga con su carpeta y la del paquete, y sin el
  // paquete que declara no carga.
  if (!open("Monte", "monte-test@1.0.0")) {
    return TestSupport::Result();
  }
  problems.clear();
  if (!publish("Monte", bench.PlanTemplateCopy("biped-kit", TemplateKind::Rig, "biped.base", problems), "monte-test@1.1.0", "Monte: plantilla de rig")) {
    return TestSupport::Result();
  }
  problems.clear();
  if (!publish("Monte", bench.PlanTemplateCopy("biped-kit", TemplateKind::Clip, "walk.biped", problems), "monte-test@1.2.0", "Monte: plantilla de clip")) {
    return TestSupport::Result();
  }
  problems.clear();
  if (!publish("Monte", bench.PlanPartImport("biped-kit", "base", "head", problems), "monte-test@1.3.0", "Monte: pieza")) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(CopyPalette(root, "Pista", "Monte", "skin").empty() && catalog->Model().FindPart("base:head") != nullptr && catalog->Model().FindPart("kit:head") == nullptr);
  {
    const fs::path alone = workspace.Root() / "Solo" / "Content";
    for (const char *folder : {"Characters/Campo", "Characters/BipedKit", "Textures/Campo", "Textures/BipedKit"}) {
      fs::create_directories((alone / folder).parent_path());
      fs::copy(content / folder, alone / folder, fs::copy_options::recursive);
    }
    CharacterProblems loading;
    const CharacterCatalogReference campo{"campo-test", "1.5.0", "Characters/Campo/1.5.0/catalog.json"};
    EXPECT_TRUE(CharacterCatalog2D::Load(alone, campo, loading) != nullptr && loading.empty());
    fs::remove_all(alone / "Characters" / "BipedKit");
    loading.clear();
    EXPECT_TRUE(CharacterCatalog2D::Load(alone, campo, loading) == nullptr && !loading.empty());
    for (const char *game : {"Campo/1.5.0", "Monte/1.3.0"}) {
      const std::string text = RootFixture::Read(content / "Characters" / game / "catalog.json");
      EXPECT_TRUE(Contains(text, "biped-kit") && !Contains(text, "walker-test") && !Contains(text, std::string(game).starts_with("Campo") ? "monte-test" : "campo-test"));
    }
  }

  // 6. Actualizar el paquete (04 §14.2): Pista publica su versión siguiente, ahora también con el torso. La anterior sigue en su sitio, byte a
  // byte, y los consumidores siguen con ella hasta que cada uno decide.
  if (!open("Pista", "walker-test@1.3.0")) {
    return TestSupport::Result();
  }
  problems.clear();
  package = bench.PlanPackage("biped-kit", "BipedKit", {"head", "torso"}, rigs, clips, problems);
  Print(problems, "paquete 1.1.0");
  EXPECT_TRUE(package && package->to.catalogVersion == "1.1.0" && package->to.manifest == "Characters/BipedKit/1.1.0/catalog.json" && bench.PublishPackage(*package).ok);
  EXPECT_TRUE(bench.Packages().size() == 1 && bench.Packages()[0].reference.catalogVersion == "1.1.0" && bench.Packages()[0].catalog &&
              bench.Packages()[0].catalog->Model().FindPart("torso") != nullptr && RootFixture::Read(content / "Characters/BipedKit/1.0.0/catalog.json") == packageManifest);
  if (!open("Campo", "campo-test@1.5.0")) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(HasPageOf(*catalog, "biped-kit@1.0.0") && !HasPageOf(*catalog, "biped-kit@1.1.0") && catalog->Model().FindPart("kit:torso") == nullptr);
  // Lo nuevo del paquete no se toma con la versión vieja declarada: primero se actualiza la importación, que es otra publicación de Campo.
  problems.clear();
  EXPECT_FALSE(bench.PlanPartImport("biped-kit", "kit", "torso", problems).has_value() || !AnyWith(problems, {"already imports biped-kit@1.0.0", "update that import to 1.1.0 first"}));
  problems.clear();
  plan = bench.PlanImportUpdate("biped-kit", problems);
  EXPECT_TRUE(plan && plan->movedImport == "kit" && plan->package == "biped-kit@1.1.0" && plan->files.empty());
  if (!publish("Campo", plan, "campo-test@1.6.0", "actualizar la importación")) {
    return TestSupport::Result();
  }
  {
    const OrderedJson manifest = ManifestOf(content, *catalog);
    EXPECT_TRUE(manifest["imports"].size() == 1 && manifest["imports"][0]["catalogVersion"] == "1.1.0" && manifest["imports"][0]["manifest"] == "Characters/BipedKit/1.1.0/catalog.json" &&
                manifest["imports"][0]["exports"] == OrderedJson::array({"head"}) && HasPageOf(*catalog, "biped-kit@1.1.0") && !HasPageOf(*catalog, "biped-kit@1.0.0") &&
                catalog->Model().FindPart("kit:head") != nullptr);
    // La versión anterior de Campo sigue legible, con la del paquete que declaraba.
    CharacterProblems loading;
    const Catalog previous = CharacterCatalog2D::Load(content, CharacterCatalogReference{"campo-test", "1.5.0", "Characters/Campo/1.5.0/catalog.json"}, loading);
    EXPECT_TRUE(previous && HasPageOf(*previous, "biped-kit@1.0.0") && loading.empty());
  }
  problems.clear();
  EXPECT_FALSE(bench.PlanImportUpdate("biped-kit", problems).has_value() || !AnyWith(problems, {"already imports biped-kit@1.1.0"}));
  problems.clear();
  if (!publish("Campo", bench.PlanPartImport("biped-kit", "kit", "torso", problems), "campo-test@1.7.0", "importar el torso")) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(catalog->Model().FindPart("kit:torso") != nullptr && ManifestOf(content, *catalog)["imports"][0]["exports"] == OrderedJson::array({"head", "torso"}));

  // 7. Una dependencia ausente bloquea al consumidor (04 §14.2): la versión siguiente del paquete ya no lleva la cabeza y Monte, que la
  // importa, no puede pasar a ella. Sigue cargando con la que declara.
  if (!open("Pista", "walker-test@1.3.0")) {
    return TestSupport::Result();
  }
  problems.clear();
  package = bench.PlanPackage("biped-kit", "BipedKit", {"torso"}, rigs, clips, problems);
  Print(problems, "paquete 1.2.0");
  EXPECT_TRUE(package && package->to.catalogVersion == "1.2.0" && bench.PublishPackage(*package).ok);
  if (!open("Monte", "monte-test@1.3.0")) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(catalog->Model().FindPart("base:head") != nullptr && HasPageOf(*catalog, "biped-kit@1.0.0"));
  problems.clear();
  EXPECT_FALSE(bench.PlanImportUpdate("biped-kit", problems).has_value() ||
               !AnyWith(problems, {"the package biped-kit@1.2.0 no longer has the part 'head'", "which the catalog imports as 'base:head'"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanImportUpdate("nowhere", problems).has_value() || !AnyWith(problems, {"the root has no shared package 'nowhere'"}));
  if (!open("Pista", "walker-test@1.3.0")) {
    return TestSupport::Result();
  }
  problems.clear();
  EXPECT_FALSE(bench.PlanImportUpdate("biped-kit", problems).has_value() || !AnyWith(problems, {"does not import biped-kit"}));
  return TestSupport::Result();
}
