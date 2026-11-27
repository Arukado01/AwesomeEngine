// Los maniquíes de prueba del motor (5E.6, 04 §19, R47; CH-08). El guion los monta desde cero en una raíz vacía: los dibuja con las formas del
// editor, arma sus esqueletos y sus diez acciones con las operaciones del panel Rig y de la línea de tiempo, guarda sus plantillas y publica
// el paquete compartido. Aquí se comprueba que el Character System valida los dos con las comprobaciones de 04 §18; que el lateral lleva
// seis piezas y espejo, y el de ocho direcciones, piernas y torso unidos por la pelvis con una acción por mitad; que cada cuadro de cada
// vista se compone dentro de su lienzo; que las plantillas del paquete se derivan; que montarlos dos veces da los mismos bytes, y que esos
// bytes son los del paquete que viaja con el motor; y que otro juego de la raíz monta un maniquí igual solo con lo que trae el paquete.
// Con AE_TEST_MANNEQUIN_PACKS, además, compara cada cuadro con las imágenes de una carpeta.
#include "CharacterLab/ClipTemplate.h"
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/Review.h"
#include "CharacterLab/RigDocument.h"
#include "CharacterLab/RigFile.h"
#include "CharacterLab/Workbench.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"
#include "Mannequins/Mannequins.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Templates.h"
#include "ProjectGenerator/Text.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using namespace AeMannequins;
  using Catalog = std::shared_ptr<const CharacterCatalog2D>;

  void Print(const std::vector<std::string> &lines, const char *where) {
    for (std::size_t i = 0; i < lines.size() && i < 16; ++i) {
      std::fprintf(stderr, "%s: %s\n", where, lines[i].c_str());
    }
  }

  void Print(const CharacterProblems &problems, const char *where) {
    for (std::size_t i = 0; i < problems.size() && i < 16; ++i) {
      std::fprintf(stderr, "%s: %s\n", where, DescribeCharacterProblem(problems[i]).c_str());
    }
  }

  std::string ViewText(CharacterView view) { return std::string(CharacterViewName(view)); }

  Catalog Load(const fs::path &content, const char *id, const char *version, const std::string &manifest, CharacterProblems &problems) {
    CharacterCatalogReference reference;
    reference.catalogId = id;
    reference.catalogVersion = version;
    reference.manifest = manifest;
    return CharacterCatalog2D::Load(content, reference, problems);
  }

  // Lo que pinta una imagen: de la primera a la última fila y columna con algo opaco.
  struct Box {
    int left = 0;
    int top = 0;
    int right = -1;
    int bottom = -1;

    bool Any() const { return right >= left; }
  };

  Box Painted(const Bitmap &image) {
    Box box;
    for (int y = 0; y < image.Height(); ++y) {
      for (int x = 0; x < image.Width(); ++x) {
        if (image.At(x, y).a == 0) {
          continue;
        }
        box.left = box.Any() ? std::min(box.left, x) : x;
        box.top = box.Any() ? std::min(box.top, y) : y;
        box.right = std::max(box.right, x);
        box.bottom = std::max(box.bottom, y);
      }
    }
    return box;
  }

  Bitmap Flip(const Bitmap &image) {
    Bitmap flipped(image.Width(), image.Height());
    for (int y = 0; y < image.Height(); ++y) {
      for (int x = 0; x < image.Width(); ++x) {
        flipped.Set(image.Width() - 1 - x, y, image.At(x, y));
      }
    }
    return flipped;
  }

  // Recortada a lo que pinta, con lo transparente sin color: dos cuadros iguales dan lo mismo aunque su lienzo sea otro.
  Bitmap Trimmed(const Bitmap &image) {
    const Box box = Painted(image);
    Bitmap cut(box.Any() ? box.right - box.left + 1 : 0, box.Any() ? box.bottom - box.top + 1 : 0);
    for (int y = 0; y < cut.Height(); ++y) {
      for (int x = 0; x < cut.Width(); ++x) {
        const Rgba pixel = image.At(box.left + x, box.top + y);
        cut.Set(x, y, pixel.a == 0 ? TRANSPARENT_PIXEL : pixel);
      }
    }
    return cut;
  }

  std::string Key(const Bitmap &image) {
    std::string key = std::to_string(image.Width()) + "x" + std::to_string(image.Height()) + ":";
    key.append(reinterpret_cast<const char *>(image.Bytes()), image.Pixels().size() * 4);
    return key;
  }

  // El cuadro aparece tal cual dentro de la imagen, con su esquina en (left, top): los mismos píxeles, y transparente donde él lo es.
  bool Sits(const Bitmap &image, const Bitmap &frame, int left, int top) {
    if (left < 0 || top < 0 || left + frame.Width() > image.Width() || top + frame.Height() > image.Height()) {
      return false;
    }
    for (int y = 0; y < frame.Height(); ++y) {
      for (int x = 0; x < frame.Width(); ++x) {
        const Rgba mine = frame.At(x, y);
        const Rgba other = image.At(left + x, top + y);
        if (mine.a == 0 ? other.a != 0 : !(mine == other)) {
          return false;
        }
      }
    }
    return true;
  }

  // CH-08, solo en la QA: cada cuadro de los dos maniquíes, y su reflejo, frente a todas las imágenes PNG de una carpeta. Un cuadro de un
  // paquete es un trozo de una de sus imágenes, así que se busca cada cuadro de maniquí, recortado a lo que pinta, en cualquier posición de
  // cada imagen. Su primera fila empieza por un píxel del color del contorno: una imagen sin ese color exacto no puede contenerlo.
  void CompareWithPacks(const fs::path &folder, const std::map<std::string, Bitmap> &frames) {
    std::map<std::string, Bitmap> distinct; // por contenido
    for (const auto &[name, frame] : frames) {
      for (const Bitmap &image : {Trimmed(frame), Trimmed(Flip(frame))}) {
        distinct.emplace(Key(image), image);
      }
    }
    // De cada cuadro, la columna de su primer píxel opaco en la primera fila, y su color.
    struct Probe {
      const Bitmap *frame = nullptr;
      int column = 0;
    };
    std::map<std::array<std::uint8_t, 4>, std::vector<Probe>> probes; // por el color de ese píxel
    for (const auto &[key, frame] : distinct) {
      for (int x = 0; x < frame.Width(); ++x) {
        const Rgba pixel = frame.At(x, 0);
        if (pixel.a != 0) {
          Probe probe;
          probe.frame = &frame;
          probe.column = x;
          probes[std::array<std::uint8_t, 4>{pixel.r, pixel.g, pixel.b, pixel.a}].push_back(probe);
          break;
        }
      }
    }
    std::size_t files = 0;
    std::size_t images = 0;
    std::size_t unreadable = 0;
    std::size_t tinted = 0; // imágenes con algún píxel de un color de partida
    std::size_t tried = 0; // posiciones comprobadas píxel a píxel
    std::size_t matches = 0;
    std::map<std::string, std::size_t> others; // lo que no es PNG, por extensión
    std::error_code error;
    for (auto it = fs::recursive_directory_iterator(folder, error); !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
      std::error_code kind;
      if (!it->is_regular_file(kind)) {
        continue;
      }
      ++files;
      const std::string extension = AeProject::Text::Lower(AeProject::Text::PathToUtf8(it->path().extension()));
      if (extension != ".png") {
        ++others[extension];
        continue;
      }
      std::string problem;
      const std::optional<Bitmap> image = ReadPng(it->path(), problem);
      if (!image) {
        ++unreadable;
        std::fprintf(stderr, "packs: %s: %s\n", AeProject::Text::PathToUtf8(it->path()).c_str(), problem.c_str());
        continue;
      }
      ++images;
      bool any = false;
      for (int y = 0; y < image->Height(); ++y) {
        for (int x = 0; x < image->Width(); ++x) {
          const Rgba pixel = image->At(x, y);
          const auto found = pixel.a != 0 ? probes.find(std::array<std::uint8_t, 4>{pixel.r, pixel.g, pixel.b, pixel.a}) : probes.end();
          if (found == probes.end()) {
            continue;
          }
          any = true;
          for (const Probe &probe : found->second) {
            ++tried;
            if (Sits(*image, *probe.frame, x - probe.column, y)) {
              ++matches;
              std::fprintf(stderr, "packs: a mannequin frame of %dx%d is drawn in %s at (%d, %d)\n", probe.frame->Width(), probe.frame->Height(),
                           AeProject::Text::PathToUtf8(it->path()).c_str(), x - probe.column, y);
            }
          }
        }
      }
      tinted += any ? 1 : 0;
    }
    std::string rest;
    for (const auto &[extension, count] : others) {
      rest += (rest.empty() ? "" : ", ") + std::to_string(count) + " " + (extension.empty() ? std::string("(none)") : extension);
    }
    const auto count = [](std::size_t value) { return std::to_string(value); };
    const std::string summary = "packs: " + count(frames.size()) + " composed frames of the two mannequins, " + count(distinct.size()) + " distinct drawings with their mirrors\n" +
                                "packs: " + count(files) + " files under the folder; " + count(images) + " PNG images read, " + count(unreadable) + " unreadable; not PNG: " +
                                (rest.empty() ? std::string("none") : rest) + "\npacks: " + count(tinted) +
                                " images have a pixel of the colour a mannequin drawing starts with; " + count(tried) + " placements compared pixel by pixel; " + count(matches) +
                                " matches\n";
    std::fputs(summary.c_str(), stdout);
    EXPECT_TRUE(!error && images > 0 && unreadable == 0 && matches == 0);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_characterlab_mannequins");
  const fs::path root = workspace.Root() / "Taller";
  const fs::path content = root / "Content";
  const std::vector<ActionSpec> &actions = Actions();
  const std::vector<Kind> &kinds = Kinds();

  // 1. El guion monta la raíz de trabajo desde cero, sin ningún problema.
  std::vector<std::string> problems;
  std::vector<std::string> notes;
  const bool built = Build(root, RootFixture::CATALOG, problems, &notes);
  EXPECT_TRUE(built && problems.empty());
  if (!built) {
    Print(problems, "build");
    return TestSupport::Result();
  }
  // No se monta encima de nada: una carpeta con algo se deja como está.
  {
    std::vector<std::string> refused;
    EXPECT_FALSE(Build(root, RootFixture::CATALOG, refused) || refused.size() != 1 || refused[0].find("is not empty") == std::string::npos);
  }
  EXPECT_TRUE(kinds.size() == 2 && kinds[0].lateral && !kinds[1].lateral && actions.size() == 10 && actions[0].id == "idle");

  // 2. El Character System valida el catálogo de trabajo entero: las piezas, los rigs, las acciones y, con ellas, las comprobaciones de
  // 04 §18 (uniones, articulaciones, huesos, apoyos, avance y silueta) en cada cuadro.
  CharacterProblems loading;
  const Catalog catalog = Load(content, WORKSHOP_CATALOG, WORKSHOP_VERSION, std::string("Characters/") + WORKSHOP + "/" + WORKSHOP_VERSION + "/catalog.json", loading);
  EXPECT_TRUE(catalog && loading.empty());
  if (!catalog) {
    Print(loading, "workshop");
    return TestSupport::Result();
  }
  EXPECT_TRUE(catalog->Model().Definitions().size() == 2 && catalog->Rigs().size() == 2 && catalog->Clips().size() == 10 && catalog->RigTemplates().size() == 2 &&
              catalog->ClipTemplates().size() == 20 && catalog->Pages().size() == 2);
  for (const Kind &kind : kinds) {
    const CharacterRig2D *rig = catalog->RigOf(kind.definition);
    EXPECT_TRUE(rig != nullptr && rig->id == kind.rig && rig->projection == kind.projection && rig->canvas == kind.canvas && rig->root == kind.root &&
                rig->directions == kind.directions && rig->actions.size() == actions.size() && rig->sockets.size() == 16 && rig->layers.size() == 6);
    if (rig == nullptr) {
      continue;
    }
    // Sus acciones, con los cuadros y el ritmo de su clip, posadas en cada vista dibujada y en ninguna más.
    for (const ActionSpec &action : actions) {
      const CharacterClip2D *clip = catalog->ClipOf(*rig, action.id);
      EXPECT_TRUE(clip != nullptr && clip->id == ClipId(action.id) && clip->frames == action.frames && clip->fps == action.fps && clip->loop == action.loop && clip->mirror);
      for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
        const CharacterView view = static_cast<CharacterView>(v);
        const bool drawn = std::ranges::find(kind.drawn, view) != kind.drawn.end();
        const CharacterPoseFrames2D *frames = rig->Pose(action.id, view);
        EXPECT_TRUE(drawn ? frames != nullptr && frames->size() == static_cast<std::size_t>(action.frames) : frames == nullptr);
      }
    }
    // Lo que no se dibuja sale por espejo; de lado, de frente y de espaldas se usa la misma vista.
    EXPECT_TRUE(rig->fallbacks.size() == 3 && std::ranges::count_if(rig->fallbacks, [](const CharacterFallback2D &fallback) { return fallback.mirror; }) == (kind.lateral ? 1 : 3));
    for (const CharacterFallback2D &fallback : rig->fallbacks) {
      EXPECT_TRUE(fallback.mirror ? MirrorCharacterView(fallback.from) == fallback.view : kind.lateral && fallback.from == CharacterView::E);
    }
    // 04 §18: rodillas y codos con su rango en las vistas que enseñan un costado, los quince huesos medidos, y el movimiento de cada acción.
    EXPECT_TRUE(rig->joints.size() == 4 && rig->bones.size() == 15);
    for (const CharacterJoint2D &joint : rig->joints) {
      for (const CharacterView view : kind.drawn) {
        const bool sideways = kind.lateral || view == CharacterView::NE || view == CharacterView::E || view == CharacterView::SE;
        const std::array<double, 2> *range = joint.Range(view);
        EXPECT_TRUE(sideways ? range != nullptr && (*range)[1] - (*range)[0] == 200.0 : range == nullptr);
      }
    }
    for (const ActionSpec &action : actions) {
      const CharacterMotion2D *motion = rig->Motion(action.id);
      if (action.stride != 0) {
        // Andar y correr avanzan lo que retrocede el pie apoyado, en cada vista dibujada, y su silueta está acotada.
        EXPECT_TRUE(motion != nullptr && motion->support.size() == 2 && motion->silhouette.has_value());
        for (const CharacterView view : kind.drawn) {
          const auto &advance = motion != nullptr ? motion->advance[static_cast<std::size_t>(view)] : std::optional<std::array<double, 2>>();
          EXPECT_TRUE(advance.has_value() && ((*advance)[0] != 0.0 || (*advance)[1] != 0.0));
        }
      } else if (action.id == "idle" || action.id == "land" || action.id == "crouch" || action.id == "hit") {
        EXPECT_TRUE(motion != nullptr && motion->support.size() == 2 && motion->support[0].from == 0 && motion->support[0].to == action.frames - 1);
      } else {
        EXPECT_TRUE(motion == nullptr);
      }
    }
    {
      const CharacterMotion2D *walk = rig->Motion("walk");
      const CharacterMotion2D *run = rig->Motion("run");
      const std::size_t east = static_cast<std::size_t>(CharacterView::E);
      EXPECT_TRUE(walk != nullptr && run != nullptr && walk->advance[east] == (std::array<double, 2>{32.0, 0.0}) && run->advance[east] == (std::array<double, 2>{64.0, 0.0}));
      const CharacterClip2D *clip = catalog->FindClip("mannequin.walk");
      EXPECT_TRUE(clip != nullptr && clip->marks.size() == 2 && clip->marks[0].id == "step.left" && clip->marks[0].frame == 0 && clip->marks[1].id == "step.right" &&
                  clip->marks[1].frame == 4);
    }
    // Sus piezas, dibujadas para su proyección y con permiso de espejo, cada una obligatoria en su slot.
    const CharacterDefinition *definition = catalog->Model().FindDefinition(kind.definition);
    EXPECT_TRUE(definition != nullptr && definition->family == "mannequin" && definition->slots.size() == kind.parts.size());
    for (const std::string &part : kind.parts) {
      const CharacterPart2D *art = catalog->FindArt(part);
      EXPECT_TRUE(art != nullptr && art->projection == kind.projection && art->mirror && !art->regions.empty());
      EXPECT_TRUE(definition != nullptr && std::ranges::any_of(definition->slots, [&](const CharacterSlot &slot) {
        return slot.required && slot.fallback == part && slot.accepts == std::vector<std::string>{part} && part == kind.name + "." + slot.id;
      }));
    }
    CharacterProblems coverage;
    EXPECT_TRUE(catalog->Model().Covers(kind.definition, "2d", coverage) && coverage.empty());
  }
  // El lateral: seis piezas, cuatro salidas y una sola pista. El de ocho direcciones: piernas y torso, con el torso unido a la pelvis.
  {
    const CharacterRig2D *side = catalog->FindRig(kinds[0].rig);
    const CharacterRig2D *iso = catalog->FindRig(kinds[1].rig);
    EXPECT_TRUE(side != nullptr && kinds[0].parts.size() == 6 && side->tracks.size() == 1 && side->tracks[0].id.empty() && side->Outputs().size() == 4);
    EXPECT_TRUE(iso != nullptr && kinds[1].parts.size() == 2 && iso->tracks.size() == 2 && iso->Outputs().size() == 8);
    if (iso != nullptr && iso->tracks.size() == 2) {
      EXPECT_TRUE(iso->tracks[0].id == "lower" && iso->tracks[0].layers == (std::vector<std::string>{"leg.left", "leg.right"}) && iso->tracks[0].anchorTrack.empty());
      EXPECT_TRUE(iso->tracks[1].id == "upper" && iso->tracks[1].layers == (std::vector<std::string>{"arm.left", "torso", "head", "arm.right"}) &&
                  iso->tracks[1].anchorTrack == "lower" && iso->tracks[1].anchorSocket == "pelvis");
      EXPECT_TRUE(iso->canvas == (CharacterPoint{48, 64}) && iso->root == (CharacterPoint{24, 56}));
    }
  }

  // 3. Cada cuadro de cada acción en cada vista que da, compuesto por el motor: pinta algo, cabe en su lienzo y, en reposo, pisa el suelo.
  std::map<std::string, Bitmap> frames; // «side/walk/E/3»
  {
    PageImages pages(content);
    for (const Kind &kind : kinds) {
      for (const ActionSpec &action : actions) {
        for (const CharacterView view : kind.outputs) {
          for (int frame = 0; frame < action.frames; ++frame) {
            std::string problem;
            const std::optional<Bitmap> drawn = ComposeFrame(catalog, pages, kind.definition, action.id, view, frame, problem);
            const Box box = drawn ? Painted(*drawn) : Box();
            const bool inside = drawn && box.Any() && box.left > 0 && box.top > 0 && box.right < kind.canvas.x - 1 && box.bottom < kind.canvas.y - 1;
            EXPECT_TRUE(inside);
            if (!inside) {
              std::fprintf(stderr, "%s %s %s %d: %s\n", kind.name.c_str(), action.id.c_str(), ViewText(view).c_str(), frame, problem.c_str());
              continue;
            }
            if (action.id == "idle") {
              EXPECT_TRUE(box.bottom >= kind.root.y - 1 && box.bottom <= kind.root.y + 3 && box.bottom - box.top + 1 >= 40);
            }
            frames.emplace(kind.name + "/" + action.id + "/" + ViewText(view) + "/" + std::to_string(frame), *drawn);
          }
        }
      }
    }
    EXPECT_TRUE(frames.size() == 46 * 2 + 46 * 8);
    const auto frame = [&frames](const std::string &key) { return frames.contains(key) ? frames.at(key) : Bitmap(); };
    // La vista contraria es el reflejo de la dibujada, cuadro a cuadro.
    for (const char *key : {"side/walk/W/3", "side/death/W/8", "iso/run/W/2", "iso/walk/SW/5", "iso/crouch/NW/4", "iso/idle/W/0"}) {
      std::string source = key;
      const std::size_t view = source.rfind('/', source.rfind('/') - 1) + 1;
      const std::string name = source.substr(view, source.rfind('/') - view);
      source.replace(view, name.size(), name == "W" ? "E" : (name == "SW" ? "SE" : "NE"));
      EXPECT_TRUE(!frame(key).Empty() && frame(key) == Flip(frame(source)) && !(frame(key) == frame(source)));
    }
    // Las cinco vistas dibujadas son cinco dibujos distintos, y de espaldas no es de frente: el visor y la marca del pecho dicen hacia dónde mira.
    std::set<std::string> views;
    for (const CharacterView view : kinds[1].drawn) {
      views.insert(Key(frame("iso/idle/" + ViewText(view) + "/0")));
    }
    EXPECT_TRUE(views.size() == 5);
    // Y las acciones se mueven: cada cuadro de andar y de correr es distinto del siguiente.
    for (const Kind &kind : kinds) {
      for (const char *action : {"walk", "run"}) {
        for (int at = 0; at < 8; ++at) {
          EXPECT_FALSE(frame(kind.name + "/" + action + "/E/" + std::to_string(at)) == frame(kind.name + "/" + action + "/E/" + std::to_string((at + 1) % 8)));
        }
      }
    }
    // De lado, de frente y de espaldas se usa la vista dibujada.
    std::string problem;
    const std::optional<Bitmap> front = ComposeFrame(catalog, pages, kinds[0].definition, "walk", CharacterView::S, 2, problem);
    EXPECT_TRUE(front && *front == frame("side/walk/E/2"));
  }

  // 4. Las dos mitades (04 §17): las piernas andan mientras el torso recibe un golpe, y el torso sigue a la pelvis cuadro a cuadro.
  {
    AnimationManager animations;
    CharacterSprite2D actor(catalog, kinds[1].definition, animations, 5);
    EXPECT_TRUE(actor.Valid() && actor.Tracks().size() == 2);
    actor.SetView(CharacterView::SE);
    EXPECT_TRUE(actor.SetTrackAction("lower", "walk") && actor.SetTrackAction("upper", "hit"));
    const CharacterRig2D *rig = catalog->FindRig(kinds[1].rig);
    const CharacterPoseFrames2D *hit = rig != nullptr ? rig->Pose("hit", CharacterView::SE) : nullptr;
    const std::optional<std::size_t> pelvis = rig != nullptr ? rig->SocketIndex("pelvis") : std::nullopt;
    const std::optional<std::size_t> head = rig != nullptr ? rig->SocketIndex("head") : std::nullopt;
    std::set<int> walked;
    for (int step = 0; step < 8 && hit != nullptr && pelvis && head; ++step) {
      animations.AdvanceGroup(5, 0.03f);
      const std::optional<sf::Vector2f> lower = actor.Socket("pelvis", "lower");
      const std::optional<sf::Vector2f> upper = actor.Socket("pelvis", "upper");
      const std::optional<sf::Vector2f> top = actor.Socket("head", "upper");
      const std::size_t at = static_cast<std::size_t>(actor.TrackFrame("upper"));
      EXPECT_TRUE(actor.TrackAction("lower") == "walk" && actor.TrackAction("upper") == "hit" && at < hit->size());
      EXPECT_TRUE(lower && upper && top && *lower == *upper);
      if (lower && top && at < hit->size()) {
        // La cabeza está donde la pone el golpe, medida desde la pelvis de las piernas, que anda.
        EXPECT_TRUE(top->x - lower->x == static_cast<float>((*hit)[at][*head].x - (*hit)[at][*pelvis].x) &&
                    top->y - lower->y == static_cast<float>((*hit)[at][*head].y - (*hit)[at][*pelvis].y));
      }
      walked.insert(actor.TrackFrame("lower"));
      const std::vector<CharacterDrawFragment> &fragments = actor.Fragments();
      EXPECT_TRUE(std::ranges::count_if(fragments, [](const CharacterDrawFragment &fragment) { return fragment.track == "lower"; }) == 4 &&
                  std::ranges::count_if(fragments, [](const CharacterDrawFragment &fragment) { return fragment.track == "upper"; }) == 6);
    }
    EXPECT_TRUE(walked.size() >= 2 && actor.TrackFinished("upper") && !actor.TrackFinished("lower"));
  }

  // 5. El paquete compartido: valida solo, sin el proyecto, y lleva las ocho piezas, las dos plantillas de rig, las veinte de clip y los
  // diez clips que nombran, con sus dos páginas.
  const std::map<std::string, std::string> package = PackageFiles(root);
  const std::string packageManifest = std::string("Characters/") + PACKAGE_FOLDER + "/" + PACKAGE_VERSION + "/catalog.json";
  EXPECT_TRUE(package.size() == 43 && package.contains(packageManifest) && package.contains(std::string("Textures/") + PACKAGE_FOLDER + "/" + PACKAGE_VERSION + "/side.png") &&
              package.contains(std::string("Textures/") + PACKAGE_FOLDER + "/" + PACKAGE_VERSION + "/iso.png"));
  CharacterProblems sharing;
  const Catalog shared = Load(content, PACKAGE, PACKAGE_VERSION, packageManifest, sharing);
  EXPECT_TRUE(shared && sharing.empty());
  if (!shared) {
    Print(sharing, "package");
    return TestSupport::Result();
  }
  EXPECT_TRUE(shared->Shared() && shared->Model().Definitions().empty() && shared->Rigs().empty() && shared->RigTemplates().size() == 2 && shared->ClipTemplates().size() == 20 &&
              shared->Clips().size() == 10 && shared->Pages().size() == 2);
  // Sus plantillas se derivan (04 §12.2 y §13.2): de la de rig nace un rig con todo lo suyo, y cada plantilla de clip deja en él una acción
  // con las mismas poses que la del maniquí.
  for (const Kind &kind : kinds) {
    for (const std::string &part : kind.parts) {
      EXPECT_TRUE(shared->FindArt(part) != nullptr);
    }
    AeProject::CharacterCatalogRef reference;
    reference.catalogId = PACKAGE;
    reference.catalogVersion = PACKAGE_VERSION;
    reference.manifest = packageManifest;
    std::string file;
    std::string problem;
    const std::optional<nlohmann::ordered_json> json = PublishedTemplate(content, reference, kind.rigTemplate, file, problem);
    std::optional<RigDraft> base = json ? ReadTemplate(*json, problem) : std::nullopt;
    std::optional<RigDocument> derived = base ? RigDocument::Derive(*base, "trainee.v1", kind.rigTemplate, problem) : std::nullopt;
    EXPECT_TRUE(derived.has_value());
    if (!derived) {
      std::fprintf(stderr, "derive %s: %s\n", kind.rigTemplate.c_str(), problem.c_str());
      continue;
    }
    EXPECT_TRUE(derived->Rig().templateId == kind.rigTemplate && derived->Rig().actions.size() == actions.size() && derived->Rig().joints.size() == 4 &&
                derived->Rig().tracks.is_array() == !kind.lateral);
    for (const ActionSpec &action : actions) {
      const CharacterClipTemplate2D *source = shared->FindClipTemplate(ClipTemplateId(kind, action.id));
      EXPECT_TRUE(source != nullptr && source->clip.frames == action.frames && source->clip.fps == action.fps && source->sockets.size() == 16);
      if (source == nullptr) {
        continue;
      }
      const std::string again = "again." + action.id;
      const bool done = CanDeriveClip(derived->Rig(), *source, problem) && DeriveClip(*derived, *source, shared->Identity(), again, again, problem);
      EXPECT_TRUE(done);
      if (!done) {
        std::fprintf(stderr, "derive %s: %s\n", ClipTemplateId(kind, action.id).c_str(), problem.c_str());
        continue;
      }
      for (const CharacterView view : kind.drawn) {
        const RigFrames *original = derived->Rig().Pose(action.id, view);
        const RigFrames *copy = derived->Rig().Pose(again, view);
        EXPECT_TRUE(original != nullptr && copy != nullptr && *original == *copy);
      }
      EXPECT_TRUE(derived->Rig().clips.contains(again) && derived->Rig().clips.at(again).templateId == ClipTemplateId(kind, action.id) &&
                  derived->Rig().clips.at(again).templateVersion == std::string(PACKAGE) + "@" + PACKAGE_VERSION);
    }
  }

  // 6. Montarlos otra vez da los mismos bytes, archivo a archivo: el paquete y todo el contenido de la raíz.
  {
    const fs::path again = workspace.Root() / "Otra";
    std::vector<std::string> second;
    EXPECT_TRUE(Build(again, RootFixture::CATALOG, second) && second.empty());
    Print(second, "second build");
    EXPECT_TRUE(PackageFiles(again) == package && ContentFiles(again / "Content") == ContentFiles(content) && !ContentFiles(content).empty());
  }

  // 7. Y son los del paquete que viaja con el motor, junto al guion. Sus archivos de texto pueden llegar con otro fin de línea.
  {
    const fs::path shipped = AeProject::Text::PathFromUtf8(AE_TEST_MANNEQUINS_DIR) / "Content";
    const std::vector<std::string> differences = Differences(package, ContentFiles(shipped));
    EXPECT_TRUE(differences.empty());
    Print(differences, "shipped package");
    // La comparación distingue lo que falta, lo que sobra y lo que cambia.
    std::map<std::string, std::string> other = package;
    other.erase(packageManifest);
    other["Characters/extra.json"] = "{}";
    other[std::string("Textures/") + PACKAGE_FOLDER + "/" + PACKAGE_VERSION + "/side.png"] += "x";
    EXPECT_TRUE(Differences(package, other) ==
                (std::vector<std::string>{"missing: " + packageManifest, "different: Textures/" + std::string(PACKAGE_FOLDER) + "/" + PACKAGE_VERSION + "/side.png", "unexpected: Characters/extra.json"}));
    std::map<std::string, std::string> windows = package;
    for (auto &[path, bytes] : windows) {
      if (path.ends_with(".json")) {
        std::string converted;
        for (const char c : bytes) {
          converted += c == '\n' ? std::string("\r\n") : std::string(1, c);
        }
        bytes = converted;
      }
    }
    EXPECT_TRUE(Differences(package, windows).empty() && !(windows == package));
  }

  // 8. La revisión visual (04 §18): una hoja de contacto por maniquí y vista, con una fila por acción.
  {
    const fs::path sheets = workspace.Root() / "Hojas";
    std::vector<std::string> exporting;
    EXPECT_TRUE(ExportSheets(root, sheets, 2, exporting) && exporting.empty());
    Print(exporting, "sheets");
    std::size_t count = 0;
    std::error_code error;
    for (const fs::directory_entry &entry : fs::directory_iterator(sheets, error)) {
      count += entry.path().extension() == ".png" ? 1 : 0;
    }
    std::string problem;
    const std::optional<Bitmap> sheet = ReadPng(sheets / "iso-SW.png", problem);
    // Diez filas de 64 px a escala 2, con un píxel entre una y otra; nueve cuadros de 48 px en la más larga.
    EXPECT_TRUE(count == 10 && sheet && sheet->Height() == 10 * 64 * 2 + 9 && sheet->Width() == (9 * 48 + 8) * 2);
    EXPECT_FALSE(ExportSheets(root, sheets, 9, exporting) || exporting.empty());
  }

  // 9. Otro juego de la raíz monta un maniquí con lo que trae el paquete, sin nada del taller: copia la plantilla de rig, que llega con sus
  // diez clips, deriva de ella su rig, importa las seis piezas con un alias y las admite en una definición nueva. Se dibuja igual.
  {
    const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
    const bool created = RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Guest", "--profile", "minimal@1", "--enable", "character-2d"}) == 0;
    EXPECT_TRUE(created);
    // Su catálogo de partida no tiene nada: ni definiciones, ni piezas, ni rigs.
    nlohmann::ordered_json empty;
    empty["schemaVersion"] = 1;
    empty["catalogId"] = "guest";
    empty["catalogVersion"] = "1.0.0";
    empty["shared"] = false;
    for (const char *list : {"imports", "definitions", "parts", "rigs2d", "clips2d", "pages", "migrations"}) {
      empty[list] = nlohmann::ordered_json::array();
    }
    RootFixture::Write(content / "Characters" / "Guest" / "1.0.0" / "catalog.json", empty.dump(2) + "\n");
    AeProject::CharacterCatalogRef start;
    start.catalogId = "guest";
    start.catalogVersion = "1.0.0";
    start.manifest = "Characters/Guest/1.0.0/catalog.json";
    const fs::path descriptor = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Guest"));
    RootFixture::Write(descriptor, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(descriptor), start));

    Workbench bench;
    int revision = 0;
    Catalog guest;
    const auto reopen = [&](const std::string &version) {
      std::vector<AeProject::Problem> found;
      std::vector<AeProject::Descriptor> games;
      for (const AeProject::LoadedProject &project : AeProject::LoadProjects(generator, root, {}, AeProject::ResolveMode::Plan, found).projects) {
        games.push_back(project.descriptor);
      }
      bench.Sync(root, games, ++revision);
      if (revision == 1) {
        (void)bench.Select("Guest");
      }
      guest = bench.Catalog().catalog;
      const bool same = guest && guest->Identity() == "guest@" + version;
      EXPECT_TRUE(same);
      if (!same) {
        std::fprintf(stderr, "expected guest@%s and the catalog is %s\n", version.c_str(), guest ? guest->Identity().c_str() : "missing");
        Print(bench.Catalog().problems, "guest");
      }
      return same;
    };
    std::vector<std::string> causes;
    const auto publish = [&](std::optional<PublishPlan> plan, const std::string &version, const char *what) {
      Print(causes, what);
      const bool done = plan && plan->to.catalogVersion == version && bench.PublishTemplate(generator, *plan).ok;
      EXPECT_TRUE(done);
      causes.clear();
      return done && reopen(version);
    };
    const Kind &side = kinds[0];
    bool done = created && reopen("1.0.0") && bench.Package(PACKAGE) != nullptr;
    EXPECT_TRUE(done);
    // La plantilla de rig, con los diez clips que nombra y que este catálogo no tenía.
    std::optional<PublishPlan> plan = done ? bench.PlanTemplateCopy(PACKAGE, TemplateKind::Rig, side.rigTemplate, causes) : std::nullopt;
    EXPECT_TRUE(plan && plan->newClips.size() == actions.size());
    done = done && publish(std::move(plan), "1.1.0", "copy the rig template") && guest->Clips().size() == actions.size() && guest->FindRigTemplate(side.rigTemplate) != nullptr;
    // Su rig, derivado de la copia y publicado tal cual.
    std::string problem;
    done = done && bench.DeriveRig(side.rigTemplate, "guest.side.v1", problem) && bench.Rig() != nullptr && bench.CheckRig();
    EXPECT_TRUE(done);
    if (!done) {
      std::fprintf(stderr, "derive the rig: %s\n", problem.c_str());
      Print(bench.RigChecked().problems, "derived rig");
    } else {
      const std::optional<PublishPlan> rig = bench.PlanRigPublish(causes);
      Print(causes, "publish the derived rig");
      done = rig && rig->to.catalogVersion == "1.2.0" && bench.PublishRig(generator, *rig).ok && reopen("1.2.0");
      EXPECT_TRUE(done);
      causes.clear();
    }
    // Las seis piezas, con un solo alias, y la definición que las admite.
    std::vector<SlotChange> slots;
    std::string version = "1.2.0";
    for (std::size_t p = 0; done && p < side.parts.size(); ++p) {
      version = NextVersion(version);
      done = publish(bench.PlanPartImport(PACKAGE, "dummy", side.parts[p], causes), version, "import a part");
      SlotChange slot;
      slot.slot = side.parts[p].substr(side.name.size() + 1);
      slot.accepts = {"dummy:" + side.parts[p]};
      slot.fallback = "dummy:" + side.parts[p];
      slot.required = true;
      slots.push_back(std::move(slot));
    }
    done = done && publish(bench.PlanDefinitionCreate("guest.hero", "mannequin", "guest.side.v1", slots, causes), "1.9.0", "create the definition");
    EXPECT_TRUE(done);
    if (done) {
      const CharacterRig2D *own = guest->RigOf("guest.hero");
      CharacterProblems coverage;
      EXPECT_TRUE(own != nullptr && own->id == "guest.side.v1" && own->templateId == side.rigTemplate && own->actions.size() == actions.size() &&
                  guest->Model().Covers("guest.hero", "2d", coverage) && coverage.empty() && guest->RigTemplates().size() == 1 && guest->FindRig(side.rig) == nullptr);
      // Cada cuadro del invitado es el del maniquí del taller, también reflejado: las piezas son las del paquete, con su página.
      PageImages pages(content);
      int compared = 0;
      for (const ActionSpec &action : actions) {
        for (const CharacterView view : side.outputs) {
          for (int at = 0; at < action.frames; ++at) {
            const std::optional<Bitmap> drawn = ComposeFrame(guest, pages, "guest.hero", action.id, view, at, problem);
            const std::string key = side.name + "/" + action.id + "/" + ViewText(view) + "/" + std::to_string(at);
            compared += drawn && frames.contains(key) && *drawn == frames.at(key) ? 1 : 0;
          }
        }
      }
      EXPECT_TRUE(compared == 46 * 2);
      EXPECT_TRUE(std::ranges::any_of(guest->Pages(), [](const CharacterPage2D &page) { return page.catalog == std::string(PACKAGE) + "@" + PACKAGE_VERSION; }));
    }
  }

  // Solo en la QA (CH-08): cada cuadro, frente a las imágenes de los paquetes base, que no viajan con el motor.
  if (const char *packs = std::getenv("AE_TEST_MANNEQUIN_PACKS"); packs != nullptr && *packs != '\0') {
    CompareWithPacks(AeProject::Text::PathFromUtf8(packs), frames);
  }
  return TestSupport::Result();
}
