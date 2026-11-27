#pragma once

// El personaje de prueba de la fábrica de animaciones (CH-06, 5E.2 y siguientes): un cuerpo con pelvis, cuello y cabeza y dos piernas con
// rodilla, en ocho vistas, con un dibujo por ángulo de cada hueso y sus uniones. Lo comparten las suites de la línea de tiempo, de las
// plantillas de clip y de la biblioteca: siembran su raíz y lo animan con las operaciones de CharacterLab.
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/RigDocument.h"
#include "CharacterLab/RigFile.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Templates.h"
#include "ProjectGenerator/Text.h"
#include "RootFixture.h"
#include "Utils/Sha256.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace WalkerFixture {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using OrderedJson = nlohmann::ordered_json;
  inline bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  // Alguna línea tiene todos los trozos: el diagnóstico de un sabotaje dice su causa, su acción, su vista y su cuadro en la misma línea.
  inline bool AnyWith(const std::vector<std::string> &lines, const std::vector<std::string> &parts) {
    return std::ranges::any_of(lines, [&](const std::string &line) { return std::ranges::all_of(parts, [&](const std::string &part) { return Contains(line, part); }); });
  }

  inline void Print(const std::vector<std::string> &problems, const char *where) {
    for (std::size_t i = 0; i < problems.size() && i < 12; ++i) {
      std::fprintf(stderr, "%s: %s\n", where, problems[i].c_str());
    }
  }

  inline std::vector<AeProject::Descriptor> Games(const AeProject::Catalog &catalog, const fs::path &root) {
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

  inline constexpr CharacterPoint CANVAS{72, 72};
  inline constexpr CharacterPoint FEET{36, 52};
  inline constexpr std::array<CharacterView, CHARACTER_VIEW_COUNT> VIEWS = {CharacterView::N, CharacterView::NE, CharacterView::E, CharacterView::SE,
                                                                     CharacterView::S, CharacterView::SW, CharacterView::W, CharacterView::NW};
  inline constexpr std::array<const char *, 10> SOCKETS = {"root", "pelvis", "neck", "head", "hip.left", "knee.left", "foot.left", "hip.right", "knee.right", "foot.right"};
  inline constexpr std::array<const char *, 10> PARENTS = {"", "root", "pelvis", "neck", "pelvis", "hip.left", "knee.left", "pelvis", "hip.right", "knee.right"};
  enum Socket : std::size_t { ROOT, PELVIS, NECK, HEAD, HIP_LEFT, KNEE_LEFT, FOOT_LEFT, HIP_RIGHT, KNEE_RIGHT, FOOT_RIGHT };

  inline std::string ViewText(CharacterView view) { return std::string(CharacterViewName(view)); }

  // Una acción del personaje, con su clip.
  struct ActionSpec {
    std::string id;
    int frames = 1;
    float fps = 1.f;
    bool loop = true;
    int stride = 0; // unidades que avanza por cuadro; 0: no avanza
  };

  inline std::vector<ActionSpec> Actions() {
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
  inline CharacterPoint Step(CharacterView view) {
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
  inline CharacterView LeftOf(CharacterView view) {
    const auto at = static_cast<std::size_t>(std::ranges::find(VIEWS, view) - VIEWS.begin());
    return VIEWS[(at + 6) % VIEWS.size()];
  }

  inline int Rounded(double value) { return static_cast<int>(std::floor(value + 0.5)); }

  inline CharacterPoint Project(CharacterView view, Local point) {
    const CharacterPoint ahead = Step(view);
    const CharacterPoint aside = Step(LeftOf(view));
    return {FEET.x + Rounded((point.forward * ahead.x + point.left * aside.x) / 4.0), FEET.y + Rounded((point.forward * ahead.y + point.left * aside.y) / 4.0) - point.up};
  }

  // Una pierna: su cadera a la altura de la pelvis, y su rodilla y su pie donde se piden.
  inline void Leg(std::vector<Local> &pose, bool left, int footForward, int footUp, int kneeForward, int kneeUp, int hipUp) {
    const int side = left ? 4 : -4;
    pose[left ? HIP_LEFT : HIP_RIGHT] = Local{0, side, hipUp};
    pose[left ? KNEE_LEFT : KNEE_RIGHT] = Local{kneeForward, side, kneeUp};
    pose[left ? FOOT_LEFT : FOOT_RIGHT] = Local{footForward, side, footUp};
  }

  // La pose de un cuadro, vista desde el cuerpo. Al caminar y al correr, el pie apoyado retrocede lo que avanza el cuerpo y el otro vuela.
  inline std::vector<Local> LocalPose(const std::string &action, int frame) {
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

  inline std::vector<CharacterPoint> PoseOf(const std::string &action, CharacterView view, int frame) {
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

  inline std::vector<Piece> Pieces() {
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
  inline std::string DrawingId(const Piece &piece, CharacterPoint reach) {
    const auto number = [](int value) { return (value < 0 ? "m" : "") + std::to_string(std::abs(value)); };
    return piece.fragment + "." + number(reach.x) + "." + number(reach.y);
  }

  inline CharacterPoint Reach(const Piece &piece, const std::vector<CharacterPoint> &pose) { return {pose[piece.end].x - pose[piece.socket].x, pose[piece.end].y - pose[piece.socket].y}; }

  // El dibujo de cada cuadro de un fragmento en una acción y una vista.
  inline std::vector<std::string> DrawingsOf(const Piece &piece, const ActionSpec &action, CharacterView view) {
    std::vector<std::string> drawings;
    for (int frame = 0; frame < action.frames; ++frame) {
      drawings.push_back(DrawingId(piece, Reach(piece, PoseOf(action.id, view, frame))));
    }
    return drawings;
  }

  // La raíz de partida: el catálogo walker-test@1.0.0 con el rig en reposo, hecho con las operaciones del panel, y sus tres piezas, que traen
  // ya dibujado cada hueso en cada ángulo que usarán las cinco acciones. Lo demás lo hace la línea de tiempo.
  inline bool Seed(const fs::path &root, std::string &problem) {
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
  inline bool Animate(RigDocument &document, const ActionSpec &action, std::string &problem) {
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
} // namespace WalkerFixture
