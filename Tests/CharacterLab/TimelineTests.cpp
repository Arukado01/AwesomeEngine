// Línea de tiempo de CharacterLab (5E.2, 04 §13.1 y §18; FAB-07 y CH-06). Primero el modelo: un clip en el borrador del rig, cuadros duplicados
// y quitados con sus marcas, sus apoyos y sus pistas de pieza, poses pegadas, movimiento, huesos medidos y el muestreo con el reloj del runtime.
// Después un personaje de prueba con rodillas, hecho con esas operaciones: reposo, caminar, correr, agacharse y tumbarse en las ocho vistas,
// publicado con sus clips y con el dibujo de cada pieza en cada cuadro. El Character System lo valida entero (04 §18), el actor del juego
// muestrea lo mismo que la vista previa, la hoja de contacto lo enseña, y tres sabotajes se detectan con su acción, su vista y su cuadro: una
// rodilla doblada al revés, una unión abierta y un pie que resbala.
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/Review.h"
#include "CharacterLab/RigDocument.h"
#include "CharacterLab/RigFile.h"
#include "CharacterLab/RigParts.h"
#include "CharacterLab/Workbench.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Templates.h"
#include "ProjectGenerator/Text.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/Sha256.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using OrderedJson = nlohmann::ordered_json;
  using Catalog = std::shared_ptr<const CharacterCatalog2D>;

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  // Alguna línea tiene todos los trozos: el diagnóstico de un sabotaje dice su causa, su acción, su vista y su cuadro en la misma línea.
  bool AnyWith(const std::vector<std::string> &lines, const std::vector<std::string> &parts) {
    return std::ranges::any_of(lines, [&](const std::string &line) { return std::ranges::all_of(parts, [&](const std::string &part) { return Contains(line, part); }); });
  }

  void Print(const std::vector<std::string> &problems, const char *where) {
    for (std::size_t i = 0; i < problems.size() && i < 12; ++i) {
      std::fprintf(stderr, "%s: %s\n", where, problems[i].c_str());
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

  // ---------------------------------------------------------------------------------------------------------------------------------------
  // El personaje de prueba de CH-06: un cuerpo con pelvis, cuello y cabeza y dos piernas con cadera, rodilla y pie.

  constexpr CharacterPoint CANVAS{72, 72};
  constexpr CharacterPoint FEET{36, 52};
  constexpr std::array<CharacterView, CHARACTER_VIEW_COUNT> VIEWS = {CharacterView::N, CharacterView::NE, CharacterView::E, CharacterView::SE,
                                                                     CharacterView::S, CharacterView::SW, CharacterView::W, CharacterView::NW};
  constexpr std::array<const char *, 10> SOCKETS = {"root", "pelvis", "neck", "head", "hip.left", "knee.left", "foot.left", "hip.right", "knee.right", "foot.right"};
  constexpr std::array<const char *, 10> PARENTS = {"", "root", "pelvis", "neck", "pelvis", "hip.left", "knee.left", "pelvis", "hip.right", "knee.right"};
  enum Socket : std::size_t { ROOT, PELVIS, NECK, HEAD, HIP_LEFT, KNEE_LEFT, FOOT_LEFT, HIP_RIGHT, KNEE_RIGHT, FOOT_RIGHT };

  std::string ViewText(CharacterView view) { return std::string(CharacterViewName(view)); }

  // Una acción del personaje, con su clip.
  struct ActionSpec {
    std::string id;
    int frames = 1;
    float fps = 1.f;
    bool loop = true;
    int stride = 0; // unidades que avanza por cuadro; 0: no avanza
  };

  std::vector<ActionSpec> Actions() {
    std::vector<ActionSpec> actions;
    const auto add = [&actions](const char *id, int frames, float fps, bool loop, int stride) {
      ActionSpec action;
      action.id = id;
      action.frames = frames;
      action.fps = fps;
      action.loop = loop;
      action.stride = stride;
      actions.push_back(std::move(action));
    };
    add("idle", 2, 2.f, true, 0);
    add("walk", 8, 8.f, true, 4);
    add("run", 6, 12.f, true, 8);
    add("crouch", 3, 6.f, false, 0);
    add("lie", 3, 6.f, false, 0);
    return actions;
  }

  // Un punto del cuerpo visto desde él: hacia delante, hacia su izquierda y hacia arriba, en unidades del suelo.
  struct Local {
    int forward = 0;
    int left = 0;
    int up = 0;
  };

  // Lo que avanza en pantalla por cada cuatro unidades hacia delante en cada vista: el suelo se ve aplastado a la mitad en vertical. Son
  // enteros para que un pie apoyado caiga siempre en un píxel exacto.
  CharacterPoint Step(CharacterView view) {
    switch (view) {
      case CharacterView::N: return {0, -2};
      case CharacterView::NE: return {3, -1};
      case CharacterView::E: return {4, 0};
      case CharacterView::SE: return {3, 1};
      case CharacterView::S: return {0, 2};
      case CharacterView::SW: return {-3, 1};
      case CharacterView::W: return {-4, 0};
      default: return {-3, -1};
    }
  }

  // Hacia su izquierda: un cuarto de vuelta en contra de las agujas del reloj.
  CharacterView LeftOf(CharacterView view) {
    const auto at = static_cast<std::size_t>(std::ranges::find(VIEWS, view) - VIEWS.begin());
    return VIEWS[(at + 6) % VIEWS.size()];
  }

  int Rounded(double value) { return static_cast<int>(std::floor(value + 0.5)); }

  CharacterPoint Project(CharacterView view, Local point) {
    const CharacterPoint ahead = Step(view);
    const CharacterPoint aside = Step(LeftOf(view));
    return {FEET.x + Rounded((point.forward * ahead.x + point.left * aside.x) / 4.0), FEET.y + Rounded((point.forward * ahead.y + point.left * aside.y) / 4.0) - point.up};
  }

  // Una pierna: su cadera a la altura de la pelvis, y su rodilla y su pie donde se piden.
  void Leg(std::vector<Local> &pose, bool left, int footForward, int footUp, int kneeForward, int kneeUp, int hipUp) {
    const int side = left ? 4 : -4;
    pose[left ? HIP_LEFT : HIP_RIGHT] = Local{0, side, hipUp};
    pose[left ? KNEE_LEFT : KNEE_RIGHT] = Local{kneeForward, side, kneeUp};
    pose[left ? FOOT_LEFT : FOOT_RIGHT] = Local{footForward, side, footUp};
  }

  // La pose de un cuadro, vista desde el cuerpo. Al caminar y al correr, el pie apoyado retrocede lo que avanza el cuerpo y el otro vuela.
  std::vector<Local> LocalPose(const std::string &action, int frame) {
    std::vector<Local> pose(SOCKETS.size());
    if (action == "walk") {
      static constexpr std::array<std::array<int, 2>, 8> FOOT = {{{8, 0}, {4, 0}, {0, 0}, {-4, 0}, {-2, 2}, {2, 3}, {6, 2}, {9, 1}}};
      pose[PELVIS] = Local{0, 0, 16};
      pose[NECK] = Local{1, 0, 28};
      pose[HEAD] = Local{1, 0, 36};
      for (const bool left : {true, false}) {
        const std::size_t phase = static_cast<std::size_t>(left ? frame : (frame + 4) % 8);
        const bool planted = phase < 4;
        Leg(pose, left, FOOT[phase][0], FOOT[phase][1], FOOT[phase][0] / 2 + (planted ? 2 : 3), planted ? 8 : 9, 16);
      }
    } else if (action == "run") {
      static constexpr std::array<std::array<int, 2>, 6> FOOT = {{{8, 0}, {0, 0}, {-8, 3}, {-4, 6}, {4, 6}, {10, 2}}};
      pose[PELVIS] = Local{0, 0, 15};
      pose[NECK] = Local{3, 0, 26};
      pose[HEAD] = Local{4, 0, 34};
      for (const bool left : {true, false}) {
        const std::size_t phase = static_cast<std::size_t>(left ? frame : (frame + 3) % 6);
        const bool planted = phase < 2;
        Leg(pose, left, FOOT[phase][0], FOOT[phase][1], FOOT[phase][0] / 2 + (planted ? 3 : 4), planted ? 8 : 10, 15);
      }
    } else if (action == "crouch") {
      static constexpr std::array<int, 3> PELVIS_UP = {16, 13, 10};
      static constexpr std::array<int, 3> KNEE_FORWARD = {0, 2, 4};
      static constexpr std::array<int, 3> KNEE_UP = {8, 7, 7};
      const std::size_t f = static_cast<std::size_t>(frame);
      pose[PELVIS] = Local{0, 0, PELVIS_UP[f]};
      pose[NECK] = Local{frame, 0, PELVIS_UP[f] + 11};
      pose[HEAD] = Local{2 * frame, 0, PELVIS_UP[f] + 19};
      Leg(pose, true, 0, 0, KNEE_FORWARD[f], KNEE_UP[f], PELVIS_UP[f]);
      Leg(pose, false, 0, 0, KNEE_FORWARD[f], KNEE_UP[f], PELVIS_UP[f]);
    } else if (action == "lie") {
      // De pie, a medio caer y tumbado boca abajo, con la cabeza hacia delante.
      static constexpr std::array<std::array<int, 11>, 3> BODY = {{{16, 0, 28, 0, 36, 0, 8, 0, 0, 0, 0}, {8, 8, 16, 13, 21, -5, 4, -10, 0, 0, 0}, {2, 12, 3, 20, 4, -8, 1, -16, 0, 0, 0}}};
      const std::array<int, 11> &body = BODY[static_cast<std::size_t>(frame)];
      pose[PELVIS] = Local{0, 0, body[0]};
      pose[NECK] = Local{body[1], 0, body[2]};
      pose[HEAD] = Local{body[3], 0, body[4]};
      Leg(pose, true, body[7], body[8], body[5], body[6], body[0]);
      Leg(pose, false, body[7], body[8], body[5], body[6], body[0]);
    } else {
      // Reposo: de pie, y la cabeza baja un píxel al respirar.
      pose[PELVIS] = Local{0, 0, 16};
      pose[NECK] = Local{0, 0, 28};
      pose[HEAD] = Local{0, 0, 36 - frame};
      Leg(pose, true, 0, 0, 0, 8, 16);
      Leg(pose, false, 0, 0, 0, 8, 16);
    }
    return pose;
  }

  std::vector<CharacterPoint> PoseOf(const std::string &action, CharacterView view, int frame) {
    std::vector<CharacterPoint> pose;
    for (const Local &point : LocalPose(action, frame)) {
      pose.push_back(Project(view, point));
    }
    return pose;
  }

  // Un fragmento del personaje: un hueso dibujado como una caja, del socket donde va su pivote al socket que debe tocar su extremo.
  struct Piece {
    std::string part;
    std::string fragment;
    std::string layer;
    Socket socket = ROOT;
    Socket end = ROOT;
    Rgba color;
  };

  std::vector<Piece> Pieces() {
    std::vector<Piece> pieces;
    const auto add = [&pieces](const char *part, const char *fragment, const char *layer, Socket socket, Socket end, Rgba color) {
      Piece piece;
      piece.part = part;
      piece.fragment = fragment;
      piece.layer = layer;
      piece.socket = socket;
      piece.end = end;
      piece.color = color;
      pieces.push_back(std::move(piece));
    };
    add("legs", "thigh.left", "leg.left", HIP_LEFT, KNEE_LEFT, Rgba{60, 60, 200, 255});
    add("legs", "shin.left", "leg.left", KNEE_LEFT, FOOT_LEFT, Rgba{90, 90, 230, 255});
    add("legs", "thigh.right", "leg.right", HIP_RIGHT, KNEE_RIGHT, Rgba{60, 160, 60, 255});
    add("legs", "shin.right", "leg.right", KNEE_RIGHT, FOOT_RIGHT, Rgba{90, 200, 90, 255});
    add("torso", "torso", "torso", PELVIS, NECK, Rgba{200, 60, 60, 255});
    add("head", "head", "head", NECK, HEAD, Rgba{240, 200, 160, 255});
    return pieces;
  }

  // El dibujo de un hueso que va de su pivote a (dx, dy): uno por ángulo, como pide 04 §18.
  std::string DrawingId(const Piece &piece, CharacterPoint reach) {
    const auto number = [](int value) { return (value < 0 ? "m" : "") + std::to_string(std::abs(value)); };
    return piece.fragment + "." + number(reach.x) + "." + number(reach.y);
  }

  CharacterPoint Reach(const Piece &piece, const std::vector<CharacterPoint> &pose) { return {pose[piece.end].x - pose[piece.socket].x, pose[piece.end].y - pose[piece.socket].y}; }

  // El dibujo de cada cuadro de un fragmento en una acción y una vista.
  std::vector<std::string> DrawingsOf(const Piece &piece, const ActionSpec &action, CharacterView view) {
    std::vector<std::string> drawings;
    for (int frame = 0; frame < action.frames; ++frame) {
      drawings.push_back(DrawingId(piece, Reach(piece, PoseOf(action.id, view, frame))));
    }
    return drawings;
  }

  // La raíz de partida: el catálogo walker-test@1.0.0 con el rig en reposo, hecho con las operaciones del panel, y sus tres piezas, que traen
  // ya dibujado cada hueso en cada ángulo que usarán las cinco acciones. Lo demás lo hace la línea de tiempo.
  bool Seed(const fs::path &root, std::string &problem) {
    const fs::path content = root / "Content";
    const std::string folder = "Characters/Walker/1.0.0";
    const std::string page = "Walker/1.0.0/pieces.png";
    const std::vector<ActionSpec> actions = Actions();
    const std::vector<Piece> pieces = Pieces();

    // El rig, con su reposo en las ocho vistas, las rodillas con su rango por vista (R46), y sus pies apoyados.
    std::optional<RigDocument> made = RigDocument::Create("walker.v1", CANVAS, FEET, 8, "topdown", problem);
    if (!made) {
      return false;
    }
    RigDocument &document = *made;
    bool done = true;
    for (std::size_t s = 1; s < SOCKETS.size(); ++s) {
      done = done && document.AddSocket(SOCKETS[s], PARENTS[s], problem);
    }
    for (const char *layer : {"leg.left", "leg.right", "torso", "head"}) {
      done = done && document.AddLayer(layer, problem);
    }
    done = done && document.AddAction("idle", "idle", problem);
    for (const CharacterView view : VIEWS) {
      done = done && document.AuthorView("idle", view, 2, std::nullopt, problem);
      for (int frame = 0; frame < 2; ++frame) {
        (void)document.SetPose("idle", view, static_cast<std::size_t>(frame), PoseOf("idle", view, frame));
      }
    }
    done = done && document.AddJoint("knee.left", "foot.left", problem) && document.AddJoint("knee.right", "foot.right", problem);
    for (std::size_t joint = 0; joint < 2; ++joint) {
      for (const CharacterView view : VIEWS) {
        // La rodilla se dobla hacia atrás: mirando a la derecha gira como las agujas del reloj, y a la izquierda, al revés. De frente y
        // de espaldas la pierna se ve recta.
        const int ahead = Step(view).x;
        const std::array<double, 2> range = ahead > 0 ? std::array<double, 2>{-20.0, 150.0} : (ahead < 0 ? std::array<double, 2>{-150.0, 20.0} : std::array<double, 2>{-45.0, 45.0});
        done = done && document.SetLimits(joint, view, range, problem);
      }
    }
    CharacterMotion2D still;
    for (const char *foot : {"foot.left", "foot.right"}) {
      CharacterSupport2D support;
      support.socket = foot;
      support.from = 0;
      support.to = 1;
      still.support.push_back(support);
    }
    still.silhouette = std::array<double, 2>{2.0, 2.0};
    done = done && document.SetMotion("idle", still, 2, problem);
    if (!done) {
      problem = "the rig could not be built: " + problem;
      return false;
    }

    // Los dibujos de cada fragmento, uno por ángulo, en un atlas por filas: una caja de su color con un píxel de margen alrededor del hueso.
    std::map<std::string, std::map<std::string, CharacterPoint>> drawings; // fragmento -> dibujo -> hasta dónde llega
    for (const Piece &piece : pieces) {
      for (const ActionSpec &action : actions) {
        for (const CharacterView view : VIEWS) {
          for (int frame = 0; frame < action.frames; ++frame) {
            const CharacterPoint reach = Reach(piece, PoseOf(action.id, view, frame));
            drawings[piece.fragment][DrawingId(piece, reach)] = reach;
          }
        }
      }
    }
    constexpr int ATLAS_WIDTH = 256;
    std::map<std::string, CharacterPoint> placed; // dibujo -> su esquina en el atlas
    int cursorX = 0;
    int cursorY = 0;
    int shelf = 0;
    for (const Piece &piece : pieces) {
      for (const auto &[id, reach] : drawings[piece.fragment]) {
        const int width = std::abs(reach.x) + 3;
        const int height = std::abs(reach.y) + 3;
        if (cursorX + width > ATLAS_WIDTH) {
          cursorX = 0;
          cursorY += shelf + 1;
          shelf = 0;
        }
        placed[id] = CharacterPoint{cursorX, cursorY};
        cursorX += width + 1;
        shelf = std::max(shelf, height);
      }
    }
    Bitmap atlas(ATLAS_WIDTH, cursorY + shelf + 1);
    for (const Piece &piece : pieces) {
      for (const auto &[id, reach] : drawings[piece.fragment]) {
        for (int y = 0; y < std::abs(reach.y) + 3; ++y) {
          for (int x = 0; x < std::abs(reach.x) + 3; ++x) {
            atlas.Set(placed[id].x + x, placed[id].y + y, piece.color);
          }
        }
      }
    }
    const std::string png = PngBytes(atlas).value_or("");
    if (png.empty()) {
      problem = "the atlas could not be encoded as PNG";
      return false;
    }

    if (RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Pista", "--profile", "minimal@1", "--enable", "character-2d"}) != 0) {
      problem = "ae-project could not create the root";
      return false;
    }
    const auto characters = [&](const std::string &file) { return content / AeProject::Text::PathFromUtf8(folder + "/" + file); };
    RootFixture::Write(content / "Textures" / AeProject::Text::PathFromUtf8(page), png);
    OrderedJson manifest;
    manifest["schemaVersion"] = 1;
    manifest["catalogId"] = "walker-test";
    manifest["catalogVersion"] = "1.0.0";
    manifest["shared"] = false;
    manifest["imports"] = OrderedJson::array();
    manifest["definitions"] = OrderedJson::array({"definitions/walker.json"});
    manifest["parts"] = OrderedJson::array();
    manifest["rigs2d"] = OrderedJson::array({"rigs/walker.v1.json"});
    manifest["clips2d"] = OrderedJson::array({"clips/idle.json"});
    RootFixture::Write(characters("rigs/walker.v1.json"), RigBytes(document.Rig()));
    CharacterClip2D idle;
    idle.id = "idle";
    idle.frames = 2;
    idle.fps = 2.f;
    RootFixture::Write(characters("clips/idle.json"), ClipBytes(idle));
    OrderedJson slots = OrderedJson::array();
    for (const char *partId : {"legs", "torso", "head"}) {
      OrderedJson regions = OrderedJson::object();
      OrderedJson fragments = OrderedJson::array();
      for (const Piece &piece : pieces) {
        if (piece.part != partId) {
          continue;
        }
        for (const auto &[id, reach] : drawings[piece.fragment]) {
          // El pivote, un píxel dentro de la caja por el lado del que sale el hueso; el extremo, donde llega.
          const CharacterPoint pivot{1 + std::max(0, -reach.x), 1 + std::max(0, -reach.y)};
          OrderedJson region;
          region["page"] = "pieces";
          region["rect"] = OrderedJson::array({placed[id].x, placed[id].y, std::abs(reach.x) + 3, std::abs(reach.y) + 3});
          region["pivot"] = OrderedJson::array({pivot.x, pivot.y});
          region["ends"][SOCKETS[piece.end]] = OrderedJson::array({pivot.x + reach.x, pivot.y + reach.y});
          regions[id] = std::move(region);
        }
        // Publicada, la pieza solo dibuja el reposo: lo demás lo elige la línea de tiempo cuadro a cuadro.
        OrderedJson poses = OrderedJson::object();
        for (const CharacterView view : VIEWS) {
          poses["idle"][ViewText(view)] = DrawingsOf(piece, actions.front(), view);
        }
        OrderedJson fragment;
        fragment["fragmentId"] = piece.fragment;
        fragment["layer"] = piece.layer;
        fragment["socket"] = SOCKETS[piece.socket];
        fragment["poses"] = std::move(poses);
        fragments.push_back(std::move(fragment));
      }
      OrderedJson art;
      art["mirror"] = true;
      art["hides"] = OrderedJson::array();
      art["regions"] = std::move(regions);
      art["fragments"] = std::move(fragments);
      OrderedJson part;
      part["partId"] = partId;
      part["slot"] = partId;
      part["families"] = OrderedJson::array({"walker"});
      part["variants"] = OrderedJson::array({"standard"});
      part["channels"] = OrderedJson::array();
      part["visibilityEditable"] = false;
      part["representations"]["2d"] = std::move(art);
      RootFixture::Write(characters(std::string("parts/") + partId + ".json"), part.dump(2) + "\n");
      manifest["parts"].push_back(std::string("parts/") + partId + ".json");
      OrderedJson slot;
      slot["slot"] = partId;
      slot["required"] = true;
      slot["fallback"] = partId;
      slot["accepts"] = OrderedJson::array({partId});
      slots.push_back(std::move(slot));
    }
    OrderedJson definition;
    definition["definitionId"] = "walker";
    definition["familyId"] = "walker";
    definition["slots"] = std::move(slots);
    definition["representations"]["2d"] = "walker.v1";
    RootFixture::Write(characters("definitions/walker.json"), definition.dump(2) + "\n");
    OrderedJson pageJson;
    pageJson["pageId"] = "pieces";
    pageJson["texture"] = page;
    pageJson["width"] = atlas.Width();
    pageJson["height"] = atlas.Height();
    pageJson["sha256"] = Sha256Hex(png);
    manifest["pages"] = OrderedJson::array({std::move(pageJson)});
    manifest["migrations"] = OrderedJson::array();
    RootFixture::Write(characters("catalog.json"), manifest.dump(2) + "\n");
    const AeProject::CharacterCatalogRef reference{"walker-test", "1.0.0", folder + "/catalog.json"};
    const fs::path descriptor = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Pista"));
    RootFixture::Write(descriptor, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(descriptor), reference));
    return true;
  }

  // Una acción entera hecha con las operaciones de la línea de tiempo: su clip, sus poses en las ocho vistas, el dibujo de cada pieza en
  // cada cuadro, sus marcas y su movimiento. Es un solo paso del historial.
  bool Animate(RigDocument &document, const ActionSpec &action, std::string &problem) {
    CharacterClip2D clip;
    clip.id = action.id;
    clip.frames = action.frames;
    clip.fps = action.fps;
    clip.loop = action.loop;
    if (action.stride != 0) {
      // Cada pie marca su pisada en el cuadro en que apoya.
      clip.entryMarks.push_back(action.id + ".start");
      CharacterMark2D left;
      left.frame = 0;
      left.id = "step.left";
      CharacterMark2D right;
      right.frame = action.frames / 2;
      right.id = "step.right";
      clip.marks.push_back(left);
      clip.marks.push_back(right);
    }
    document.Begin("acción");
    bool done = document.SetClip(clip, problem) && document.AddAction(action.id, action.id, problem);
    for (const CharacterView view : VIEWS) {
      done = done && document.AuthorView(action.id, view, action.frames, std::nullopt, problem);
      for (int frame = 0; done && frame < action.frames; ++frame) {
        std::string refused;
        (void)document.SetPose(action.id, view, static_cast<std::size_t>(frame), PoseOf(action.id, view, frame), &refused);
        if (!refused.empty()) {
          problem = action.id + " " + ViewText(view) + " " + std::to_string(frame) + ": " + refused;
          done = false;
        }
      }
      for (const Piece &piece : Pieces()) {
        done = done && document.SetPieceFrames(piece.part, piece.fragment, action.id, view, DrawingsOf(piece, action, view), problem);
      }
    }
    CharacterMotion2D motion;
    if (action.stride != 0) {
      // Avanza lo que retrocede el pie apoyado: stride unidades por cuadro. Cada pie apoya durante su mitad del ciclo.
      const int planted = action.id == "walk" ? 4 : 2;
      for (const CharacterView view : VIEWS) {
        motion.advance[static_cast<std::size_t>(view)] =
            std::array<double, 2>{action.stride * action.frames * Step(view).x / 4.0, action.stride * action.frames * Step(view).y / 4.0};
      }
      CharacterSupport2D left;
      left.socket = "foot.left";
      left.from = 0;
      left.to = planted - 1;
      CharacterSupport2D right;
      right.socket = "foot.right";
      right.from = action.frames / 2;
      right.to = action.frames / 2 + planted - 1;
      motion.support.push_back(left);
      motion.support.push_back(right);
      motion.silhouette = action.id == "walk" ? std::array<double, 2>{10.0, 5.0} : std::array<double, 2>{13.0, 6.0};
    } else if (action.id == "crouch") {
      // Agachado sigue con los dos pies en el suelo; su silueta cambia porque lo pide la acción, y no se limita.
      for (const char *foot : {"foot.left", "foot.right"}) {
        CharacterSupport2D support;
        support.socket = foot;
        support.from = 0;
        support.to = action.frames - 1;
        motion.support.push_back(support);
      }
    }
    if (!(motion == CharacterMotion2D{})) {
      done = done && document.SetMotion(action.id, motion, action.frames, problem);
    }
    if (done) {
      document.End();
    } else {
      document.Rollback();
    }
    return done;
  }

  // El modelo de la línea de tiempo, sin catálogo: lo que cada operación deja en el borrador.
  void Model() {
    std::string problem;
    std::optional<RigDocument> made = RigDocument::Create("doll.v1", CharacterPoint{32, 32}, CharacterPoint{16, 30}, 4, "side-scroller", problem);
    EXPECT_TRUE(made.has_value());
    if (!made) {
      return;
    }
    RigDocument &document = *made;
    const CharacterView east = CharacterView::E;
    EXPECT_TRUE(document.AddSocket("hip", "root", problem) && document.AddSocket("foot", "hip", problem));

    // 1. Un clip nuevo vive en el borrador; su frecuencia queda con los tres decimales con los que se escribe.
    CharacterClip2D wave;
    wave.id = "wave";
    wave.frames = 4;
    wave.fps = 8.3334f;
    wave.entryMarks.push_back("wave.start");
    CharacterMark2D up;
    up.frame = 1;
    up.id = "up";
    CharacterMark2D down;
    down.frame = 3;
    down.id = "down";
    wave.marks.push_back(up);
    wave.marks.push_back(down);
    EXPECT_TRUE(document.SetClip(wave, problem) && document.Rig().clips.contains("wave") && document.Rig().clips.at("wave").fps == 8.333f);
    // Lo que no es un clip se rechaza con su causa.
    {
      CharacterClip2D wrong = wave;
      wrong.frames = 0;
      EXPECT_FALSE(document.SetClip(wrong, problem) || !Contains(problem, "1 to 256 frames"));
      wrong = wave;
      wrong.fps = 0.f;
      EXPECT_FALSE(document.SetClip(wrong, problem) || !Contains(problem, "more than 0"));
      wrong = wave;
      wrong.marks[1].frame = 4;
      EXPECT_FALSE(document.SetClip(wrong, problem) || !Contains(problem, "a frame from 0 to 3"));
      wrong = wave;
      wrong.marks.push_back(up);
      EXPECT_FALSE(document.SetClip(wrong, problem) || !Contains(problem, "already emits the mark 'up' at frame 1"));
      wrong = wave;
      wrong.entryMarks.push_back("wave.start");
      EXPECT_FALSE(document.SetClip(wrong, problem) || !Contains(problem, "already emits the mark 'wave.start' when it starts"));
      wrong = wave;
      wrong.id = "Wave";
      EXPECT_FALSE(document.SetClip(wrong, problem) || !Contains(problem, "a clip ID uses"));
    }
    EXPECT_TRUE(document.AddAction("wave", "wave", problem) && document.AuthorView("wave", east, 4, std::nullopt, problem));
    const auto posed = [](int frame) { return std::vector<CharacterPoint>{CharacterPoint{16, 30}, CharacterPoint{16, 19}, CharacterPoint{15 + frame, 9 - frame}}; };
    for (int frame = 0; frame < 4; ++frame) {
      EXPECT_TRUE(document.SetPose("wave", east, static_cast<std::size_t>(frame), posed(frame)));
    }
    EXPECT_FALSE(document.SetPose("wave", east, 4, posed(0)) || document.SetPose("wave", CharacterView::W, 0, posed(0)) ||
                 document.SetPose("wave", east, 0, std::vector<CharacterPoint>{CharacterPoint{1, 1}}));

    // 2. El movimiento de la acción: avance en una vista dibujada, apoyos dentro de sus cuadros y sockets que existen.
    CharacterMotion2D motion;
    CharacterSupport2D support;
    support.socket = "foot";
    support.from = 3;
    support.to = 0; // cruza el final del ciclo: cuadros 3 y 0
    motion.support.push_back(support);
    motion.advance[static_cast<std::size_t>(east)] = std::array<double, 2>{8.0, 0.0};
    EXPECT_TRUE(document.SetMotion("wave", motion, 4, problem));
    {
      CharacterMotion2D wrong = motion;
      wrong.support[0].socket = "nose";
      EXPECT_FALSE(document.SetMotion("wave", wrong, 4, problem) || !Contains(problem, "no socket 'nose'"));
      wrong = motion;
      wrong.support[0].to = 4;
      EXPECT_FALSE(document.SetMotion("wave", wrong, 4, problem) || !Contains(problem, "between frames 0 and 3"));
      wrong = motion;
      wrong.advance[static_cast<std::size_t>(CharacterView::W)] = std::array<double, 2>{1.0, 0.0};
      EXPECT_FALSE(document.SetMotion("wave", wrong, 4, problem) || !Contains(problem, "has no pose in view W"));
      EXPECT_FALSE(document.SetMotion("jump", motion, 4, problem) || !Contains(problem, "no action 'jump'"));
    }
    // 3. La pista de una pieza: un dibujo por cuadro.
    const std::vector<std::string> legs = {"leg.a", "leg.b", "leg.c", "leg.d"};
    EXPECT_TRUE(document.SetPieceFrames("body", "leg", "wave", east, legs, problem) && document.Rig().pieces.at(PieceKey("body", "leg", "wave", east)) == legs);
    EXPECT_FALSE(document.SetPieceFrames("body", "leg", "wave", east, std::vector<std::string>{"leg.a"}, problem) || !Contains(problem, "one drawing for each of the 4 frames"));
    EXPECT_FALSE(document.SetPieceFrames("body", "leg", "wave", CharacterView::W, legs, problem) || !Contains(problem, "has no pose in view W"));
    EXPECT_FALSE(document.SetPieceFrames("pack:body", "leg", "wave", east, legs, problem) || !Contains(problem, "a part of this catalog"));

    // 4. Duplicar un cuadro: el nuevo va detrás, con su pose; las marcas, el apoyo y la pista de pieza siguen a sus cuadros, y el
    // borrador anota de qué cuadro publicado sale cada uno.
    EXPECT_TRUE(document.InsertFrame(document.Rig().clips.at("wave"), 1, problem));
    {
      const RigDraft &rig = document.Rig();
      const CharacterClip2D &clip = rig.clips.at("wave");
      const RigFrames *frames = rig.Pose("wave", east);
      EXPECT_TRUE(clip.frames == 5 && frames != nullptr && frames->size() == 5 && (*frames)[2] == (*frames)[1] && (*frames)[3] == posed(2) && (*frames)[4] == posed(3));
      EXPECT_TRUE(clip.marks.size() == 2 && clip.marks[0].frame == 1 && clip.marks[0].id == "up" && clip.marks[1].frame == 4 && clip.marks[1].id == "down");
      EXPECT_TRUE(rig.motion.at("wave").support.size() == 1 && rig.motion.at("wave").support[0].from == 4 && rig.motion.at("wave").support[0].to == 0);
      EXPECT_TRUE(rig.frameSources.at("wave") == (std::vector<int>{0, 1, 1, 2, 3}));
      EXPECT_TRUE(rig.pieces.at(PieceKey("body", "leg", "wave", east)) == (std::vector<std::string>{"leg.a", "leg.b", "leg.b", "leg.c", "leg.d"}));
    }
    // Duplicar el cuadro en el que empieza el apoyo lo alarga: 4, 5 y 0.
    EXPECT_TRUE(document.InsertFrame(document.Rig().clips.at("wave"), 4, problem));
    EXPECT_TRUE(document.Rig().clips.at("wave").frames == 6 && document.Rig().motion.at("wave").support[0].from == 4 && document.Rig().motion.at("wave").support[0].to == 0 &&
                document.Rig().clips.at("wave").marks[1].frame == 4);
    // 5. Quitar el cuadro 0: lo que venía detrás baja un cuadro, y el apoyo ya no cruza el final.
    EXPECT_TRUE(document.RemoveFrame(document.Rig().clips.at("wave"), 0, problem));
    {
      const RigDraft &rig = document.Rig();
      const CharacterClip2D &clip = rig.clips.at("wave");
      EXPECT_TRUE(clip.frames == 5 && rig.Pose("wave", east)->size() == 5 && rig.Pose("wave", east)->front() == posed(1));
      EXPECT_TRUE(clip.marks.size() == 2 && clip.marks[0].frame == 0 && clip.marks[1].frame == 3);
      EXPECT_TRUE(rig.motion.at("wave").support[0].from == 3 && rig.motion.at("wave").support[0].to == 4);
      EXPECT_TRUE(rig.frameSources.at("wave") == (std::vector<int>{1, 1, 2, 3, 3}));
      EXPECT_TRUE(rig.pieces.at(PieceKey("body", "leg", "wave", east)) == (std::vector<std::string>{"leg.b", "leg.b", "leg.c", "leg.d", "leg.d"}));
    }
    // Quitar un cuadro se lleva su marca; quitar los dos de un apoyo se lleva el apoyo.
    EXPECT_TRUE(document.RemoveFrame(document.Rig().clips.at("wave"), 0, problem));
    EXPECT_TRUE(document.Rig().clips.at("wave").frames == 4 && document.Rig().clips.at("wave").marks.size() == 1 && document.Rig().clips.at("wave").marks[0].id == "down" &&
                document.Rig().clips.at("wave").marks[0].frame == 2 && document.Rig().motion.at("wave").support[0].from == 2 && document.Rig().motion.at("wave").support[0].to == 3);
    EXPECT_TRUE(document.RemoveFrame(document.Rig().clips.at("wave"), 0, problem));
    EXPECT_TRUE(document.Rig().clips.at("wave").frames == 3 && document.Rig().clips.at("wave").marks.size() == 1 && document.Rig().clips.at("wave").marks[0].id == "down" &&
                document.Rig().clips.at("wave").marks[0].frame == 1);
    EXPECT_TRUE(document.RemoveFrame(document.Rig().clips.at("wave"), 2, problem) && document.RemoveFrame(document.Rig().clips.at("wave"), 1, problem));
    EXPECT_TRUE(document.Rig().clips.at("wave").frames == 1 && document.Rig().motion.at("wave").support.empty() && document.Rig().clips.at("wave").marks.empty());
    EXPECT_FALSE(document.RemoveFrame(document.Rig().clips.at("wave"), 0, problem) || !Contains(problem, "keeps at least one frame"));
    EXPECT_FALSE(document.InsertFrame(document.Rig().clips.at("wave"), 1, problem) || !Contains(problem, "has no frame 1"));
    // Deshacer devuelve el cuadro con todo lo suyo, y rehacer lo vuelve a quitar.
    EXPECT_TRUE(document.Undo() && document.Rig().clips.at("wave").frames == 2 && document.Rig().Pose("wave", east)->size() == 2);
    EXPECT_TRUE(document.Redo() && document.Rig().clips.at("wave").frames == 1);

    // 6. Cambiar los cuadros del clip a mano: las poses los siguen, repitiendo la última.
    {
      CharacterClip2D longer = document.Rig().clips.at("wave");
      longer.frames = 3;
      EXPECT_TRUE(document.SetClip(longer, problem) && document.Rig().Pose("wave", east)->size() == 3 && (*document.Rig().Pose("wave", east))[2] == (*document.Rig().Pose("wave", east))[0]);
      EXPECT_TRUE(document.Rig().pieces.at(PieceKey("body", "leg", "wave", east)).size() == 3);
    }
    // 7. Pegar una pose: de un cuadro a otro, y a otra acción. Con un rango en la articulación, una pose que la saca de él no entra (R46).
    EXPECT_TRUE((*document.Rig().Pose("wave", east))[1] == posed(2) && document.SetPose("wave", east, 1, posed(0)));
    EXPECT_TRUE(document.PasteFrame("wave", east, 1, "wave", east, 2) && (*document.Rig().Pose("wave", east))[2] == posed(0));
    EXPECT_TRUE(document.AddAction("nod", "wave", problem) && document.AuthorView("nod", east, 3, std::nullopt, problem));
    EXPECT_TRUE(document.SetPose("nod", east, 0, posed(3)) && document.PasteFrame("wave", east, 1, "nod", east, 0) && (*document.Rig().Pose("nod", east))[0] == posed(0));
    EXPECT_FALSE(document.PasteFrame("wave", east, 7, "nod", east, 0) || document.PasteFrame("wave", east, 0, "nod", east, 7) ||
                 document.PasteFrame("wave", CharacterView::N, 0, "nod", east, 0));
    EXPECT_TRUE(document.AddJoint("hip", "foot", problem) && document.SetLimits(0, east, std::array<double, 2>{-30.0, 30.0}, problem));
    {
      // La cadena sube recta de la raíz al pie: con el pie a un lado de la cadera, se dobla en ángulo recto.
      const std::vector<CharacterPoint> folded = {CharacterPoint{16, 30}, CharacterPoint{16, 19}, CharacterPoint{26, 19}};
      std::string refused;
      EXPECT_FALSE(document.SetPose("nod", east, 1, folded, &refused) || !Contains(refused, "the joint 'hip' would leave its range in view E"));
      // Los otros dos cuadros, con su pose; uno puede coincidir con la de reposo, y entonces no hay nada que cambiar.
      (void)document.SetPose("nod", east, 1, posed(1));
      (void)document.SetPose("nod", east, 2, posed(2));
      EXPECT_TRUE((*document.Rig().Pose("nod", east))[1] == posed(1) && (*document.Rig().Pose("nod", east))[2] == posed(2));
    }
    // 8. Medir los huesos: lo que mide cada uno en lo dibujado, con su margen, a la décima.
    EXPECT_TRUE(document.MeasureBones(1.0));
    {
      const std::vector<RigBone> &bones = document.Rig().bones;
      EXPECT_TRUE(bones.size() == 2 && bones[0].socket == "hip" && bones[1].socket == "foot");
      if (bones.size() == 2) {
        const auto &hip = bones[0].lengths[static_cast<std::size_t>(east)];
        EXPECT_TRUE(hip && (*hip)[0] == 10.0 && (*hip)[1] == 12.0 && !bones[0].lengths[static_cast<std::size_t>(CharacterView::N)]);
      }
    }
    EXPECT_TRUE(document.ClearBones() && document.Rig().bones.empty() && document.Undo() && document.Rig().bones.size() == 2);

    // 9. El borrador guarda lo suyo y lo lee igual; lo que se publica como rig no lo lleva.
    {
      const RigDraft &rig = document.Rig();
      const OrderedJson draft = OrderedJson::parse(DraftBytes(rig));
      const std::optional<RigDraft> read = ReadRig(draft, problem);
      EXPECT_TRUE(draft.contains("clips") && draft.contains("frameSources") && draft.contains("pieces") && read && *read == rig);
      const OrderedJson published = OrderedJson::parse(RigBytes(rig));
      EXPECT_TRUE(!published.contains("clips") && !published.contains("frameSources") && !published.contains("pieces") && published.contains("motion") && published.contains("bones"));
      OrderedJson wrong = draft;
      wrong["clips"][0]["fps"] = 0;
      EXPECT_FALSE(ReadRig(wrong, problem).has_value() || !Contains(problem, "the clip 'wave'"));
      wrong = draft;
      wrong["pieces"] = 3;
      EXPECT_FALSE(ReadRig(wrong, problem).has_value() || !Contains(problem, "'pieces' must map"));
      // El clip, como lo escribe clips2d, y de vuelta.
      const std::optional<CharacterClip2D> clip = ReadClip(OrderedJson::parse(ClipBytes(rig.clips.at("wave"))), problem);
      EXPECT_TRUE(clip && *clip == rig.clips.at("wave"));
    }
    // 10. Quitar la última acción que usa un clip en edición se lo lleva, con sus pistas de pieza; publicar deja el borrador sin nada suyo.
    EXPECT_TRUE(document.RemoveAction("nod", problem) && document.Rig().clips.contains("wave"));
    EXPECT_TRUE(document.RemoveAction("wave", problem) && document.Rig().clips.empty() && document.Rig().frameSources.empty() && document.Rig().pieces.empty() &&
                document.Rig().motion.empty());
    EXPECT_TRUE(document.Undo() && document.Rig().clips.contains("wave") && !document.Rig().pieces.empty() && document.CanUndo());
    document.Published();
    EXPECT_TRUE(document.Rig().clips.empty() && document.Rig().frameSources.empty() && document.Rig().pieces.empty() && !document.CanUndo() && !document.CanRedo() &&
                document.Rig().actions.contains("wave"));

    // 11. El reloj del runtime: un clip en bucle da sus cuadros en orden, con la marca de entrada antes que las de cruce; uno de una vez
    // se queda en su último cuadro.
    {
      CharacterClip2D loop;
      loop.id = "loop";
      loop.frames = 4;
      loop.fps = 8.f;
      loop.entryMarks.push_back("start");
      CharacterMark2D first;
      first.frame = 1;
      first.id = "one";
      CharacterMark2D wrap;
      wrap.frame = 0;
      wrap.id = "wrap";
      loop.marks.push_back(first);
      loop.marks.push_back(wrap);
      const std::vector<SampledStep> steps = SampleClip(loop, std::vector<float>{0.125f, 0.125f, 0.125f, 0.125f, 0.125f, 0.5f});
      EXPECT_TRUE(steps.size() == 6);
      if (steps.size() == 6) {
        EXPECT_TRUE(steps[0].frame == 1 && steps[0].marks == (std::vector<std::string>{"start", "one"}) && !steps[0].finished);
        EXPECT_TRUE(steps[1].frame == 2 && steps[1].marks.empty() && steps[2].frame == 3 && steps[2].marks.empty());
        EXPECT_TRUE(steps[3].frame == 0 && steps[3].marks == (std::vector<std::string>{"wrap"}) && steps[4].frame == 1 && steps[4].marks == (std::vector<std::string>{"one"}));
        // Medio segundo son cuatro cuadros: vuelve al mismo, y cruza las dos marcas una vez.
        EXPECT_TRUE(steps[5].frame == 1 && steps[5].marks == (std::vector<std::string>{"wrap", "one"}));
      }
      CharacterClip2D once = loop;
      once.loop = false;
      const std::vector<SampledStep> played = SampleClip(once, std::vector<float>{0.125f, 5.f, 1.f});
      EXPECT_TRUE(played.size() == 3 && played[0].frame == 1 && !played[0].finished && played[1].frame == 3 && played[1].finished && played[2].frame == 3 && played[2].marks.empty());
      CharacterClip2D broken = loop;
      broken.fps = 0.f;
      EXPECT_TRUE(SampleClip(broken, std::vector<float>{0.1f}).empty());
    }
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  Model();

  const TestSupport::TempWorkspace workspace("ae_characterlab_timeline");
  const fs::path root = workspace.Root() / "Hecho";
  const fs::path content = root / "Content";
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
  std::string problem;
  std::vector<std::string> problems;
  const bool seeded = Seed(root, problem);
  EXPECT_TRUE(seeded);
  if (!seeded) {
    std::fprintf(stderr, "seed: %s\n", problem.c_str());
    return TestSupport::Result();
  }
  const std::vector<ActionSpec> actions = Actions();
  const std::vector<Piece> pieces = Pieces();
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

  // 1. Las cuatro acciones que faltan, con la línea de tiempo: clip, poses, dibujo de cada pieza, marcas y movimiento; y los huesos, medidos.
  EXPECT_TRUE(bench.EditRig("walker.v1", problem) && bench.Rig() != nullptr);
  if (bench.Rig() == nullptr) {
    return TestSupport::Result();
  }
  for (std::size_t a = 1; a < actions.size(); ++a) {
    problem.clear();
    const bool animated = Animate(*bench.Rig(), actions[a], problem);
    EXPECT_TRUE(animated);
    if (!animated) {
      std::fprintf(stderr, "%s: %s\n", actions[a].id.c_str(), problem.c_str());
    }
  }
  EXPECT_TRUE(bench.Rig()->MeasureBones(1.0) && bench.Rig()->Rig().bones.size() == SOCKETS.size() - 1);
  {
    const RigDraft &rig = bench.Rig()->Rig();
    EXPECT_TRUE(rig.actions.size() == 5 && rig.clips.size() == 4 && rig.pieces.size() == 4 * VIEWS.size() * pieces.size() && rig.frameSources.empty());
    // El clip vigente es el del borrador; el de reposo, el del catálogo.
    EXPECT_TRUE(bench.Clip("walk") != nullptr && bench.Clip("walk")->frames == 8 && bench.Clip("idle") == catalog->FindClip("idle") && bench.Clip("jump") == nullptr);
    // Ningún cuadro bueno sale de los rangos, y las uniones cierran con el dibujo elegido para cada cuadro, antes de validar.
    EXPECT_TRUE(RigViolations(rig).empty() && OpenUnions(rig, *catalog).empty());
    EXPECT_TRUE(PieceFrames(rig, *catalog, "legs", "shin.left", "walk", east) == DrawingsOf(pieces[1], actions[1], east));
    // Cada acción es un paso: deshacer la última se lleva su clip, sus poses y sus pistas.
    EXPECT_TRUE(bench.Rig()->Undo() && bench.Rig()->Undo() && !bench.Rig()->Rig().actions.contains("lie") && !bench.Rig()->Rig().clips.contains("lie") &&
                bench.Rig()->Rig().pieces.size() == 3 * VIEWS.size() * pieces.size());
    EXPECT_TRUE(bench.Rig()->Redo() && bench.Rig()->Redo() && bench.Rig()->Rig().actions.contains("lie") && bench.Rig()->Rig().bones.size() == SOCKETS.size() - 1);
  }
  // Sin el dibujo de cada cuadro, la pieza sostendría el de reposo y las uniones se abrirían: se ve antes de validar.
  {
    RigDraft held = bench.Rig()->Rig();
    held.pieces.erase(PieceKey("legs", "shin.left", "walk", east));
    const std::vector<OpenUnion> open = OpenUnions(held, *catalog);
    EXPECT_TRUE(!open.empty() && open.front().part == "legs" && open.front().fragment == "shin.left" && open.front().action == "walk" && open.front().view == east &&
                open.front().socket == "foot.left" && PieceFrames(held, *catalog, "legs", "shin.left", "walk", east) == std::vector<std::string>(8, "shin.left.0.8"));
  }

  // 2. Validar y publicar: una MINOR con los cuatro clips nuevos, el rig y las tres piezas, que ganan el dibujo de cada cuadro.
  EXPECT_TRUE(bench.CheckRig());
  if (!bench.RigChecked().catalog) {
    Print(bench.RigChecked().problems, "validar");
  }
  EXPECT_TRUE(std::ranges::any_of(bench.RigChecked().notes, [](const std::string &note) { return Contains(note, "new clip walk: 8 frames at 8 fps"); }));
  problems.clear();
  std::optional<PublishPlan> plan = bench.PlanRigPublish(problems);
  Print(problems, "publicar");
  EXPECT_TRUE(plan && plan->rigEdit && !plan->patch && plan->to.catalogVersion == "1.1.0" && plan->newClips.size() == 4 && plan->files.size() == 7 &&
              plan->users == (std::vector<std::string>{"walker"}));
  if (plan) {
    EXPECT_TRUE(std::ranges::find(plan->added, std::string("clip walk")) != plan->added.end() && std::ranges::find(plan->added, std::string("action lie")) != plan->added.end());
    EXPECT_TRUE(std::ranges::find(plan->notes, std::string("part legs: its drawings follow the frames of crouch, lie, run, walk")) != plan->notes.end());
    EXPECT_TRUE(std::ranges::find(plan->created, std::string("Characters/Walker/1.1.0/clips/walk.json")) != plan->created.end() &&
                std::ranges::find(plan->created, std::string("Characters/Walker/1.1.0/parts/legs.json")) != plan->created.end() &&
                std::ranges::find(plan->copied, std::string("Characters/Walker/1.1.0/clips/idle.json")) != plan->copied.end() &&
                std::ranges::find(plan->copied, std::string("Characters/Walker/1.1.0/parts/legs.json")) == plan->copied.end());
    EXPECT_TRUE(bench.PublishRig(generator, *plan).ok);
  }
  if (!reopen("1.1.0")) {
    return TestSupport::Result();
  }
  // Publicado, el borrador ya no lleva nada suyo: sus clips y sus pistas son del catálogo.
  EXPECT_TRUE(bench.Rig() != nullptr && bench.Rig()->Rig().clips.empty() && bench.Rig()->Rig().pieces.empty() && !bench.Rig()->CanUndo());
  {
    const OrderedJson manifest = OrderedJson::parse(RootFixture::Read(content / "Characters/Walker/1.1.0/catalog.json"));
    EXPECT_TRUE(manifest["clips2d"] == OrderedJson::array({"clips/idle.json", "clips/crouch.json", "clips/lie.json", "clips/run.json", "clips/walk.json"}));
    EXPECT_TRUE(RootFixture::Read(content / "Characters/Walker/1.1.0/clips/idle.json") == RootFixture::Read(content / "Characters/Walker/1.0.0/clips/idle.json"));
  }
  // Las cinco acciones en las ocho vistas, cada cuadro donde se puso, con sus clips, sus marcas, su movimiento y sus huesos.
  const CharacterRig2D *rig = catalog->FindRig("walker.v1");
  EXPECT_TRUE(rig != nullptr && rig->actions.size() == 5 && rig->bones.size() == SOCKETS.size() - 1 && rig->joints.size() == 2);
  if (rig == nullptr) {
    return TestSupport::Result();
  }
  for (const ActionSpec &action : actions) {
    const CharacterClip2D *clip = catalog->ClipOf(*rig, action.id);
    EXPECT_TRUE(clip != nullptr && clip->frames == action.frames && clip->fps == action.fps && clip->loop == action.loop);
    for (const CharacterView view : VIEWS) {
      const CharacterPoseFrames2D *frames = rig->Pose(action.id, view);
      bool same = frames != nullptr && frames->size() == static_cast<std::size_t>(action.frames);
      for (int frame = 0; same && frame < action.frames; ++frame) {
        same = (*frames)[static_cast<std::size_t>(frame)] == PoseOf(action.id, view, frame);
      }
      EXPECT_TRUE(same);
      for (const Piece &piece : pieces) {
        const CharacterPart2D *art = catalog->FindArt(piece.part);
        const auto fragment = std::ranges::find(art->fragments, piece.fragment, &CharacterFragment2D::id);
        const std::vector<std::size_t> *drawn = fragment != art->fragments.end() ? fragment->Frames(action.id, view) : nullptr;
        bool chosen = drawn != nullptr && drawn->size() == static_cast<std::size_t>(action.frames);
        const std::vector<std::string> expected = DrawingsOf(piece, action, view);
        for (std::size_t f = 0; chosen && f < expected.size(); ++f) {
          chosen = art->regions[(*drawn)[f]].id == expected[f];
        }
        EXPECT_TRUE(chosen);
      }
    }
  }
  {
    const CharacterClip2D *walk = catalog->FindClip("walk");
    EXPECT_TRUE(walk != nullptr && walk->entryMarks == (std::vector<std::string>{"walk.start"}) && walk->marks.size() == 2 && walk->marks[0].frame == 0 &&
                walk->marks[0].id == "step.left" && walk->marks[1].frame == 4 && walk->marks[1].id == "step.right");
    const CharacterMotion2D *motion = rig->Motion("walk");
    EXPECT_TRUE(motion != nullptr && motion->support.size() == 2 && motion->advance[static_cast<std::size_t>(east)] == (std::array<double, 2>{32.0, 0.0}) &&
                motion->advance[static_cast<std::size_t>(CharacterView::SW)] == (std::array<double, 2>{-24.0, 8.0}) && rig->Motion("lie") == nullptr);
    CharacterProblems coverage;
    EXPECT_TRUE(catalog->Model().Covers("walker", "2d", coverage) && coverage.empty());
  }

  // 3. FAB-07: el actor del juego muestrea el clip con la misma secuencia que la vista previa del editor, cuadro a cuadro y marca a marca,
  // con pasos de tiempo irregulares; también el clip de una sola vez.
  for (const char *action : {"walk", "crouch"}) {
    const CharacterClip2D *clip = catalog->FindClip(action);
    const std::vector<float> steps = {0.05f, 0.1f, 0.125f, 0.3f, 0.02f, 0.4f, 0.07f, 1.f, 0.0625f, 0.26f, 0.5f, 0.01f};
    const std::vector<SampledStep> preview = clip != nullptr ? SampleClip(*clip, steps) : std::vector<SampledStep>{};
    AnimationManager animations;
    CharacterSprite2D actor(catalog, "walker", animations, 7);
    EXPECT_TRUE(actor.Valid() && actor.SetAction(action) && preview.size() == steps.size());
    (void)actor.Restart(); // la acción inicial del actor puede ser esta misma: empieza de nuevo, con sus marcas de entrada
    (void)actor.TakeMarks();
    (void)actor.Restart();
    bool same = preview.size() == steps.size();
    std::size_t marks = 0;
    for (std::size_t i = 0; same && i < steps.size(); ++i) {
      animations.AdvanceGroup(7, steps[i]);
      std::vector<std::string> emitted;
      for (const CharacterMarkEvent &event : actor.TakeMarks()) {
        emitted.push_back(event.mark);
      }
      marks += emitted.size();
      same = actor.Frame() == preview[i].frame && emitted == preview[i].marks && actor.Finished() == preview[i].finished;
      if (!same) {
        std::fprintf(stderr, "%s, paso %d: el actor va por el cuadro %d y la vista previa por el %d\n", action, static_cast<int>(i), actor.Frame(), preview[i].frame);
      }
    }
    EXPECT_TRUE(same);
    EXPECT_TRUE(std::string(action) == "crouch" ? marks == 0 && preview.back().finished && preview.back().frame == 2 : marks >= 5);
  }

  // 4. El avance de cada ciclo coincide con la velocidad de la escena: movido a esa velocidad, el pie apoyado no se mueve del suelo.
  for (const CharacterView view : {CharacterView::E, CharacterView::S, CharacterView::NW}) {
    for (const char *action : {"walk", "run"}) {
      const CharacterClip2D *clip = catalog->FindClip(action);
      AnimationManager animations;
      CharacterSprite2D actor(catalog, "walker", animations, 3);
      EXPECT_TRUE(actor.SetAction(action));
      actor.SetView(view);
      (void)actor.Restart();
      const sf::Vector2f advance = actor.Advance();
      const sf::Vector2f velocity = actor.Velocity();
      const float cycle = static_cast<float>(clip->frames) / clip->fps;
      const std::array<double, 2> declared = *rig->Motion(action)->advance[static_cast<std::size_t>(view)];
      EXPECT_NEAR(advance.x, declared[0], 0.001);
      EXPECT_NEAR(advance.y, declared[1], 0.001);
      EXPECT_NEAR(velocity.x * cycle, advance.x, 0.001);
      EXPECT_NEAR(velocity.y * cycle, advance.y, 0.001);
      // A mitad de cada cuadro de su apoyo, el pie izquierdo está en el mismo punto del mundo.
      const int planted = std::string(action) == "walk" ? 4 : 2;
      sf::Vector2f feet(200.f, 200.f);
      const float half = 0.5f / clip->fps;
      animations.AdvanceGroup(3, half);
      feet += velocity * half;
      std::optional<sf::Vector2f> first;
      float worst = 0.f;
      for (int frame = 0; frame < planted; ++frame) {
        actor.SetFeet(feet);
        const std::optional<sf::Vector2f> foot = actor.Socket("foot.left");
        EXPECT_TRUE(foot.has_value() && actor.Frame() == frame);
        if (foot) {
          first = first ? first : foot;
          worst = std::max(worst, std::max(std::abs(foot->x - first->x), std::abs(foot->y - first->y)));
        }
        animations.AdvanceGroup(3, 2.f * half);
        feet += velocity * (2.f * half);
      }
      EXPECT_TRUE(worst <= 0.01f);
    }
  }

  // 5. Revisión visual (04 §18): la hoja de contacto pone en fila los cuadros de una acción en una vista, compuestos por el motor.
  {
    const std::optional<Bitmap> sheet = ContactSheet(catalog, content, "walker", "walk", east, 1, problem);
    EXPECT_TRUE(sheet && sheet->Width() == CANVAS.x * 8 + 7 && sheet->Height() == CANVAS.y);
    if (sheet) {
      bool drawn = true;
      for (int frame = 0; frame < 8; ++frame) {
        // En cada cuadro, la cabeza y el pie derecho, que nada tapa, están donde los pone su pose, con el color de su pieza.
        const std::vector<CharacterPoint> pose = PoseOf("walk", east, frame);
        const int left = frame * (CANVAS.x + 1);
        drawn = drawn && sheet->At(left + pose[HEAD].x, pose[HEAD].y) == pieces[5].color && sheet->At(left + pose[FOOT_RIGHT].x, pose[FOOT_RIGHT].y) == pieces[3].color;
      }
      EXPECT_TRUE(drawn);
      // Entre un cuadro y otro queda un píxel sin pintar.
      EXPECT_TRUE(sheet->At(CANVAS.x, 30).a == 0);
    }
    PageImages pages(content);
    const std::optional<Bitmap> third = ComposeFrame(catalog, pages, "walker", "walk", east, 2, problem);
    EXPECT_TRUE(third && sheet && third->Width() == CANVAS.x && third->At(PoseOf("walk", east, 2)[KNEE_RIGHT].x, PoseOf("walk", east, 2)[KNEE_RIGHT].y).a == 255 &&
                third->At(20, 40) == sheet->At(2 * (CANVAS.x + 1) + 20, 40));
    // Ampliada al doble, en la vista W, que tiene su propia pose: cada píxel del lienzo son cuatro.
    const std::optional<Bitmap> west = ContactSheet(catalog, content, "walker", "walk", CharacterView::W, 2, problem);
    EXPECT_TRUE(west && west->Width() == (CANVAS.x * 8 + 7) * 2 && west->Height() == CANVAS.y * 2 &&
                west->At(PoseOf("walk", CharacterView::W, 0)[FOOT_RIGHT].x * 2 + 1, PoseOf("walk", CharacterView::W, 0)[FOOT_RIGHT].y * 2 + 1) == pieces[3].color);
    EXPECT_FALSE(ContactSheet(catalog, content, "walker", "walk", east, 0, problem).has_value() || !Contains(problem, "scale from 1 to 8"));
    EXPECT_FALSE(ContactSheet(catalog, content, "walker", "jump", east, 1, problem).has_value() || !Contains(problem, "no action 'jump'"));
    EXPECT_FALSE(ContactSheet(catalog, content, "nobody", "walk", east, 1, problem).has_value() || !Contains(problem, "has no 2D rig"));
    // Exportada desde la sesión, sin nada en edición: solo lo publicado.
    problem.clear();
    const std::optional<fs::path> file = bench.ExportContactSheet("walker", "run", CharacterView::S, 2, problem);
    EXPECT_TRUE(file && file->filename() == "walker.run.S.x2.png" && file->parent_path().filename() == "review");
    std::string reason;
    const std::optional<Bitmap> exported = file ? ReadPng(*file, reason) : std::nullopt;
    EXPECT_TRUE(exported && exported->Width() == (CANVAS.x * 6 + 5) * 2 && exported->Height() == CANVAS.y * 2);
  }

  // 6. Editar un clip publicado. Su frecuencia es PATCH: solo cambia su archivo, y el actor avanza a la velocidad nueva.
  {
    CharacterClip2D faster = *bench.Clip("walk");
    faster.fps = 10.f;
    EXPECT_TRUE(bench.Rig()->SetClip(faster, problem) && bench.Clip("walk")->fps == 10.f && catalog->FindClip("walk")->fps == 8.f && bench.CheckRig());
    problems.clear();
    plan = bench.PlanRigPublish(problems);
    Print(problems, "frecuencia");
    EXPECT_TRUE(plan && plan->patch && plan->to.catalogVersion == "1.1.1" && plan->files.size() == 1 && plan->files[0].path == "clips/walk.json" && plan->files[0].replaces &&
                plan->newClips.empty() && plan->notes == (std::vector<std::string>{"clip walk: 8 frames at 10 fps"}));
    EXPECT_TRUE(plan && bench.PublishRig(generator, *plan).ok);
    if (!reopen("1.1.1")) {
      return TestSupport::Result();
    }
    EXPECT_TRUE(catalog->FindClip("walk")->fps == 10.f && bench.Rig()->Rig().clips.empty());
    AnimationManager animations;
    CharacterSprite2D actor(catalog, "walker", animations, 3);
    EXPECT_TRUE(actor.SetAction("walk"));
    actor.SetView(east);
    EXPECT_NEAR(actor.Velocity().x, 40.0, 0.001);
    // Sin cambios no hay nada que publicar, tampoco con un clip en edición que es igual al publicado.
    EXPECT_TRUE(bench.Rig()->SetClip(*catalog->FindClip("walk"), problem) && bench.Rig()->Rig().clips.contains("walk"));
    problems.clear();
    EXPECT_FALSE(bench.PlanRigPublish(problems).has_value() || !AnyWith(problems, {"nothing changes in the rig 'walker.v1'"}));
  }
  // Duplicar un cuadro de agacharse: las poses, los apoyos y el dibujo de cada pieza lo siguen, y es MINOR porque el clip cambia de cuadros.
  {
    EXPECT_TRUE(bench.Rig()->InsertFrame(*bench.Clip("crouch"), 1, problem) && bench.Clip("crouch")->frames == 4);
    const RigDraft &draft = bench.Rig()->Rig();
    const std::vector<std::string> before = DrawingsOf(pieces[0], actions[3], east);
    EXPECT_TRUE(PieceFrames(draft, *catalog, "legs", "thigh.left", "crouch", east) == (std::vector<std::string>{before[0], before[1], before[1], before[2]}) &&
                OpenUnions(draft, *catalog).empty() && draft.motion.at("crouch").support[0].to == 3);
    EXPECT_TRUE(bench.CheckRig());
    if (!bench.RigChecked().catalog) {
      Print(bench.RigChecked().problems, "duplicar");
    }
    problems.clear();
    plan = bench.PlanRigPublish(problems);
    Print(problems, "duplicar");
    EXPECT_TRUE(plan && !plan->patch && plan->to.catalogVersion == "1.2.0" && std::ranges::find(plan->added, std::string("frames of the clip crouch")) != plan->added.end() &&
                plan->files.size() == 4);
    EXPECT_TRUE(plan && bench.PublishRig(generator, *plan).ok);
    if (!reopen("1.2.0")) {
      return TestSupport::Result();
    }
    rig = catalog->FindRig("walker.v1");
    const CharacterPart2D *legs = catalog->FindArt("legs");
    const std::vector<std::size_t> *drawn = legs->fragments[0].Frames("crouch", east);
    EXPECT_TRUE(catalog->FindClip("crouch")->frames == 4 && rig->Pose("crouch", east)->size() == 4 && (*rig->Pose("crouch", east))[2] == PoseOf("crouch", east, 1) &&
                drawn != nullptr && drawn->size() == 4 && (*drawn)[1] == (*drawn)[2] && legs->regions[(*drawn)[3]].id == before[2]);
  }

  // 7. Comparación con la versión anterior: con el rig en edición ya validado, la hoja sale doble, lo publicado arriba y lo nuevo debajo.
  {
    // Un cuadro en el que la cabeza tiene otro dibujo a un píxel: se mueve su socket y se elige ese dibujo, y la unión sigue cerrada.
    const Piece &head = pieces[5];
    std::optional<CharacterPoint> other;
    int frame = 0;
    CharacterView view = CharacterView::N;
    const CharacterPart2D *art = catalog->FindArt("head");
    for (const CharacterView candidate : VIEWS) {
      for (int f = 0; f < 8 && !other; ++f) {
        const CharacterPoint reach = Reach(head, PoseOf("walk", candidate, f));
        for (const int shift : {1, -1}) {
          const std::string id = DrawingId(head, CharacterPoint{reach.x + shift, reach.y});
          if (!other && std::ranges::find(art->regions, id, &CharacterRegion2D::id) != art->regions.end()) {
            other = CharacterPoint{shift, 0};
            frame = f;
            view = candidate;
          }
        }
      }
    }
    EXPECT_TRUE(other.has_value());
    if (other) {
      std::vector<CharacterPoint> pose = PoseOf("walk", view, frame);
      pose[HEAD].x += other->x;
      std::vector<std::string> drawings = PieceFrames(bench.Rig()->Rig(), *catalog, "head", "head", "walk", view);
      EXPECT_TRUE(drawings.size() == 8);
      if (drawings.size() == 8) {
        drawings[static_cast<std::size_t>(frame)] = DrawingId(head, Reach(head, pose));
        EXPECT_TRUE(bench.Rig()->SetPose("walk", view, static_cast<std::size_t>(frame), pose) && bench.Rig()->SetPieceFrames("head", "head", "walk", view, drawings, problem));
      }
      // Sin validar, la hoja es la publicada; validado el rig, es la comparación.
      problem.clear();
      std::optional<fs::path> file = bench.ExportContactSheet("walker", "walk", view, 1, problem);
      std::string reason;
      std::optional<Bitmap> sheet = file ? ReadPng(*file, reason) : std::nullopt;
      EXPECT_TRUE(sheet && sheet->Height() == CANVAS.y);
      EXPECT_TRUE(bench.CheckRig());
      file = bench.ExportContactSheet("walker", "walk", view, 1, problem);
      sheet = file ? ReadPng(*file, reason) : std::nullopt;
      EXPECT_TRUE(sheet && sheet->Width() == CANVAS.x * 8 + 7 && sheet->Height() == CANVAS.y * 2 + 1);
      if (sheet && sheet->Height() == CANVAS.y * 2 + 1) {
        // Las dos mitades solo difieren en el cuadro que cambió.
        std::vector<int> changed;
        for (int f = 0; f < 8; ++f) {
          bool same = true;
          for (int y = 0; same && y < CANVAS.y; ++y) {
            for (int x = 0; same && x < CANVAS.x; ++x) {
              same = sheet->At(f * (CANVAS.x + 1) + x, y) == sheet->At(f * (CANVAS.x + 1) + x, CANVAS.y + 1 + y);
            }
          }
          if (!same) {
            changed.push_back(f);
          }
        }
        EXPECT_TRUE(changed == (std::vector<int>{frame}));
      }
      // Es PATCH: una pose y un dibujo, en el rig y en la pieza.
      problems.clear();
      plan = bench.PlanRigPublish(problems);
      Print(problems, "comparación");
      EXPECT_TRUE(plan && plan->patch && plan->to.catalogVersion == "1.2.1" && plan->files.size() == 1 && plan->files[0].path == "parts/head.json");
      EXPECT_TRUE(bench.Rig()->Undo() && bench.Rig()->Undo() && bench.Rig()->Rig().pieces.empty());
    }
  }

  // 7b. Una acción nueva sin elegir dibujos: cada pieza sostiene en todos sus cuadros su dibujo de reposo (04 §13.1). Lo que se ve antes de
  // validar es lo que se publica.
  {
    CharacterClip2D wait;
    wait.id = "wait";
    wait.frames = 2;
    wait.fps = 4.f;
    RigDocument &document = *bench.Rig();
    document.Begin("acción");
    bool done = document.SetClip(wait, problem) && document.AddAction("wait", "wait", problem);
    for (const CharacterView view : VIEWS) {
      done = done && document.AuthorView("wait", view, 2, std::nullopt, problem);
      for (std::size_t frame = 0; frame < 2; ++frame) {
        (void)document.SetPose("wait", view, frame, PoseOf("idle", view, 0));
      }
    }
    document.End();
    EXPECT_TRUE(done && document.Rig().pieces.empty() && document.Rig().actions.contains("wait"));
    // La cabeza tiene dos dibujos en reposo, porque respira: el que se sostiene es el del primer cuadro.
    const std::vector<std::string> held = PieceFrames(document.Rig(), *catalog, "head", "head", "wait", east);
    EXPECT_TRUE(DrawingsOf(pieces[5], actions[0], east)[0] != DrawingsOf(pieces[5], actions[0], east)[1] &&
                held == std::vector<std::string>(2, DrawingsOf(pieces[5], actions[0], east)[0]) && OpenUnions(document.Rig(), *catalog).empty());
    EXPECT_TRUE(bench.CheckRig());
    if (!bench.RigChecked().catalog) {
      Print(bench.RigChecked().problems, "sostenida");
    }
    problems.clear();
    plan = bench.PlanRigPublish(problems);
    Print(problems, "sostenida");
    EXPECT_TRUE(plan && !plan->patch && plan->to.catalogVersion == "1.3.0" && plan->newClips == (std::vector<std::string>{"clips/wait.json"}) && plan->files.size() == 4);
    EXPECT_TRUE(plan && bench.PublishRig(generator, *plan).ok);
    if (!reopen("1.3.0")) {
      return TestSupport::Result();
    }
    rig = catalog->FindRig("walker.v1");
    const CharacterPart2D *head = catalog->FindArt("head");
    const std::vector<std::size_t> *drawn = head->fragments[0].Frames("wait", east);
    EXPECT_TRUE(catalog->FindClip("wait") != nullptr && held.size() == 2 && drawn != nullptr && drawn->size() == 2 && head->regions[(*drawn)[0]].id == held[0] &&
                head->regions[(*drawn)[1]].id == held[0]);
  }

  // 8. CH-06: los tres sabotajes, cada uno en un cuadro de un rig que por lo demás es el bueno. El panel no deja doblar la rodilla al revés
  // (R46); escrita sin el panel, la validación la dice con su acción, su vista y su cuadro, como la unión abierta y el pie que resbala.
  const AeProject::CharacterCatalogRef reference = bench.Selected()->catalog;
  const fs::path preview = RigPreviewFolder(root, "Pista");
  const RigDraft good = bench.Rig()->Rig();
  {
    const RigCheck check = CheckRig(root, reference, good, preview);
    EXPECT_TRUE(check.catalog != nullptr && RigViolations(good).empty() && OpenUnions(good, *catalog).empty());
    if (!check.catalog) {
      Print(check.problems, "el rig bueno");
    }
  }
  {
    // La rodilla izquierda, detrás de la cadera con el pie delante: la pierna se dobla hacia delante.
    RigDraft reversed = good;
    std::vector<CharacterPoint> &pose = reversed.poses["walk"][static_cast<std::size_t>(east)][2];
    pose[KNEE_LEFT] = CharacterPoint{pose[HIP_LEFT].x - 6, pose[HIP_LEFT].y + 8};
    const std::vector<RigViolation> outside = RigViolations(reversed);
    EXPECT_TRUE(outside.size() == 1 && outside[0].action == "walk" && outside[0].view == east && outside[0].frame == 2 && reversed.joints[outside[0].joint].socket == "knee.left");
    std::string refused;
    EXPECT_FALSE(bench.Rig()->SetPose("walk", east, 2, pose, &refused) || !Contains(refused, "the joint 'knee.left' would leave its range in view E"));
    refused.clear();
    EXPECT_FALSE(bench.Rig()->MoveSocket("walk", east, 2, "knee.left", pose[KNEE_LEFT], false, &refused) || !Contains(refused, "would leave its range"));
    const RigCheck check = CheckRig(root, reference, reversed, preview);
    EXPECT_TRUE(check.catalog == nullptr && AnyWith(check.problems, {"joint-out-of-range", "action 'walk'", "view E", "frame 2", "knee.left"}));
    if (check.catalog || !AnyWith(check.problems, {"joint-out-of-range"})) {
      Print(check.problems, "rodilla");
    }
  }
  {
    // La rodilla derecha, tres píxeles a un lado: el muslo ya no llega a ella y la espinilla no llega al pie.
    RigDraft open = good;
    open.poses["walk"][static_cast<std::size_t>(CharacterView::SE)][5][KNEE_RIGHT].x += 3;
    const std::vector<OpenUnion> unions = OpenUnions(open, *catalog);
    EXPECT_TRUE(unions.size() == 2 && unions[0].action == "walk" && unions[0].view == CharacterView::SE && unions[0].frame == 5 && unions[0].gap == 3);
    const RigCheck check = CheckRig(root, reference, open, preview);
    EXPECT_TRUE(check.catalog == nullptr && AnyWith(check.problems, {"open-union", "action 'walk'", "view SE", "frame 5", "thigh.right", "ends 3 px from the socket 'knee.right'"}));
    if (check.catalog || !AnyWith(check.problems, {"open-union"})) {
      Print(check.problems, "unión");
    }
  }
  {
    // El pie izquierdo, tres píxeles más atrás en el segundo cuadro de su apoyo al correr: resbala.
    RigDraft sliding = good;
    sliding.poses["run"][static_cast<std::size_t>(CharacterView::W)][1][FOOT_LEFT].x += 3;
    const RigCheck check = CheckRig(root, reference, sliding, preview);
    EXPECT_TRUE(check.catalog == nullptr && AnyWith(check.problems, {"sliding-support", "'run'", "view W", "frame 1", "the socket 'foot.left' is 3.0 px from where it stood"}));
    if (check.catalog || !AnyWith(check.problems, {"sliding-support"})) {
      Print(check.problems, "pie");
    }
  }
  {
    // Y un hueso que se estira: el cuello, cinco píxeles más arriba, sale del largo medido.
    RigDraft stretched = good;
    stretched.poses["idle"][static_cast<std::size_t>(CharacterView::S)][0][NECK].y -= 5;
    const RigCheck check = CheckRig(root, reference, stretched, preview);
    EXPECT_TRUE(check.catalog == nullptr && AnyWith(check.problems, {"bone-out-of-range", "action 'idle'", "view S", "frame 0", "pelvis -> neck"}));
    if (check.catalog || !AnyWith(check.problems, {"bone-out-of-range"})) {
      Print(check.problems, "hueso");
    }
  }
  // Duplicar un cuadro del apoyo de caminar sin corregir su pose también resbala: el pie se queda quieto un cuadro mientras el cuerpo avanza.
  {
    EXPECT_TRUE(bench.Rig()->InsertFrame(*bench.Clip("walk"), 1, problem) && !bench.CheckRig());
    EXPECT_TRUE(AnyWith(bench.RigChecked().problems, {"sliding-support", "'walk'", "foot.left"}));
    problems.clear();
    EXPECT_FALSE(bench.PlanRigPublish(problems).has_value() || !AnyWith(problems, {"sliding-support"}));
    EXPECT_TRUE(bench.Rig()->Undo() && bench.Clip("walk")->frames == 8 && bench.Rig()->Rig().clips.empty());
  }
  return TestSupport::Result();
}
