#pragma once

// La familia de prueba de los perfiles de perspectiva (5E.4, 04 §11): el personaje de WalkerFixture con una mano derecha y dos piezas de
// equipo, una espada y un casco, y el arte de sus tres variantes. La cenital es la de partida; la isométrica y la lateral traen sus
// piezas, dibujadas para su proyección, y lo demás (su rig, su definición y sus clips) se hace con las operaciones de CharacterLab.
#include "WalkerFixture.h"

#include <string>
#include <vector>

namespace PerspectiveFixture {
  using namespace WalkerFixture;

  // Dónde lleva la mano derecha, vista desde el cuerpo.
  inline constexpr Local HAND{2, -5, 18};

  // Una variante de la familia: el sufijo de sus piezas y de su clip, su proyección, su rig, su definición y las vistas que dibuja.
  struct Variant {
    std::string suffix;
    std::string projection;
    std::string rig;
    std::string definition;
    int directions = 8;
    std::vector<CharacterView> views;
  };

  inline std::vector<Variant> Variants() {
    const std::vector<CharacterView> all(VIEWS.begin(), VIEWS.end());
    std::vector<Variant> variants(3);
    variants[0].projection = "topdown";
    variants[0].rig = "walker.v1";
    variants[0].definition = "walker";
    variants[0].views = all;
    variants[1].suffix = ".iso";
    variants[1].projection = "isometric";
    variants[1].rig = "walker.iso.v1";
    variants[1].definition = "walker.iso";
    variants[1].views = all;
    // La lateral dibuja la derecha: la izquierda es su espejo, y de frente y de espaldas se ve de lado.
    variants[2].suffix = ".side";
    variants[2].projection = "side-scroller";
    variants[2].rig = "walker.side.v1";
    variants[2].definition = "walker.side";
    variants[2].directions = 4;
    variants[2].views = {CharacterView::E};
    return variants;
  }

  // La pose de un cuadro con la mano: los sockets de WalkerFixture y, detrás, hand.right.
  inline std::vector<CharacterPoint> FullPose(const std::string &action, CharacterView view, int frame) {
    std::vector<CharacterPoint> pose = PoseOf(action, view, frame);
    pose.push_back(Project(view, HAND));
    return pose;
  }

  // Las capas de un rig de la familia, de atrás adelante: el casco sobre la cabeza y lo que lleva en la mano delante de todo.
  inline std::vector<std::string> Layers() { return {"leg.left", "leg.right", "torso", "head", "helmet", "tool"}; }

  // Una pieza de equipo: un fragmento con el mismo dibujo en los dos cuadros de reposo de cada vista.
  inline OrderedJson GearPart(const std::string &id, const char *slot, const char *fragment, const char *layer, const char *socket, const std::vector<int> &rect,
                              const std::vector<int> &pivot, const std::vector<std::string> &hides) {
    OrderedJson region;
    region["page"] = "gear";
    region["rect"] = rect;
    region["pivot"] = pivot;
    OrderedJson regions = OrderedJson::object();
    regions[fragment] = std::move(region);
    OrderedJson poses = OrderedJson::object();
    for (const CharacterView view : VIEWS) {
      poses["idle"][ViewText(view)] = OrderedJson::array({fragment, fragment});
    }
    OrderedJson piece;
    piece["fragmentId"] = fragment;
    piece["layer"] = layer;
    piece["socket"] = socket;
    piece["poses"] = std::move(poses);
    OrderedJson art;
    art["mirror"] = true;
    art["hides"] = hides;
    art["regions"] = std::move(regions);
    art["fragments"] = OrderedJson::array({std::move(piece)});
    OrderedJson part;
    part["partId"] = id;
    part["slot"] = slot;
    part["families"] = OrderedJson::array({"walker"});
    part["variants"] = OrderedJson::array({"standard"});
    part["channels"] = OrderedJson::array();
    part["visibilityEditable"] = false;
    part["representations"]["2d"] = std::move(art);
    return part;
  }

  // La misma pieza para otra variante: otro ID, su proyección y solo las vistas que esa variante dibuja.
  inline OrderedJson ForVariant(OrderedJson part, const Variant &variant) {
    part["partId"] = part["partId"].get<std::string>() + variant.suffix;
    OrderedJson &art = part["representations"]["2d"];
    art["projection"] = variant.projection;
    for (OrderedJson &fragment : art["fragments"]) {
      for (auto &action : fragment["poses"].items()) {
        OrderedJson kept = OrderedJson::object();
        for (const CharacterView view : variant.views) {
          if (action.value().contains(ViewText(view))) {
            kept[ViewText(view)] = action.value()[ViewText(view)];
          }
        }
        action.value() = std::move(kept);
      }
    }
    return part;
  }

  // La raíz de partida: walker-test@1.0.0 con la mano y las capas del equipo en su rig, la espada y el casco en dos slots opcionales de su
  // definición, y las cinco piezas repetidas para la variante isométrica y para la lateral, que todavía no admite ninguna definición.
  inline bool SeedFamily(const fs::path &root, std::string &problem) {
    if (!Seed(root, problem)) {
      return false;
    }
    const fs::path content = root / "Content";
    const fs::path folder = content / "Characters" / "Walker" / "1.0.0";
    // El rig: la mano cuelga de la pelvis y está en su sitio en cada cuadro; las capas nuevas, en el orden de cada vista.
    std::optional<RigDraft> draft = ReadRig(OrderedJson::parse(RootFixture::Read(folder / "rigs" / "walker.v1.json")), problem);
    std::optional<RigDocument> rig = draft ? RigDocument::FromDraft(std::move(*draft), problem) : std::nullopt;
    if (!rig) {
      return false;
    }
    bool done = rig->AddSocket("hand.right", "pelvis", problem) && rig->AddLayer("helmet", problem) && rig->AddLayer("tool", problem);
    for (const CharacterView view : VIEWS) {
      done = done && rig->SetOrder(view, Layers(), problem);
      for (int frame = 0; frame < 2; ++frame) {
        (void)rig->SetPose("idle", view, static_cast<std::size_t>(frame), FullPose("idle", view, frame));
      }
    }
    if (!done) {
      problem = "the rig could not get its hand: " + problem;
      return false;
    }
    RootFixture::Write(folder / "rigs" / "walker.v1.json", RigBytes(rig->Rig()));

    // El equipo, en su página: una espada de 3 x 9 que se agarra cerca de su base y un casco de 7 x 5 que tapa la cabeza.
    Bitmap gear(16, 16);
    for (int y = 0; y < 9; ++y) {
      for (int x = 0; x < 3; ++x) {
        gear.Set(x, y, Rgba{220, 220, 230, 255});
      }
    }
    for (int y = 0; y < 5; ++y) {
      for (int x = 4; x < 11; ++x) {
        gear.Set(x, y, Rgba{70, 70, 90, 255});
      }
    }
    const std::string png = PngBytes(gear).value_or("");
    if (png.empty()) {
      problem = "the gear page could not be encoded as PNG";
      return false;
    }
    RootFixture::Write(content / "Textures" / "Walker" / "1.0.0" / "gear.png", png);
    OrderedJson manifest = OrderedJson::parse(RootFixture::Read(folder / "catalog.json"));
    OrderedJson page;
    page["pageId"] = "gear";
    page["texture"] = "Walker/1.0.0/gear.png";
    page["width"] = gear.Width();
    page["height"] = gear.Height();
    page["sha256"] = Sha256Hex(png);
    manifest["pages"].push_back(std::move(page));
    std::vector<OrderedJson> parts;
    for (const char *id : {"legs", "torso", "head"}) {
      parts.push_back(OrderedJson::parse(RootFixture::Read(folder / "parts" / (std::string(id) + ".json"))));
    }
    parts.push_back(GearPart("sword", "tool.right", "blade", "tool", "hand.right", {0, 0, 3, 9}, {1, 7}, {}));
    parts.push_back(GearPart("helmet", "helmet", "dome", "helmet", "head", {4, 0, 7, 5}, {3, 4}, {"head"}));
    const auto add = [&](const OrderedJson &part) {
      const std::string file = "parts/" + part["partId"].get<std::string>() + ".json";
      RootFixture::Write(folder / AeProject::Text::PathFromUtf8(file), part.dump(2) + "\n");
      manifest["parts"].push_back(file);
    };
    add(parts[3]);
    add(parts[4]);
    const std::vector<Variant> variants = Variants();
    for (std::size_t v = 1; v < variants.size(); ++v) {
      for (const OrderedJson &part : parts) {
        add(ForVariant(part, variants[v]));
      }
    }
    RootFixture::Write(folder / "catalog.json", manifest.dump(2) + "\n");
    // La definición: lo que lleva en la mano y el casco, opcionales.
    OrderedJson definition = OrderedJson::parse(RootFixture::Read(folder / "definitions" / "walker.json"));
    for (const char *slot : {"tool.right", "helmet"}) {
      OrderedJson optional;
      optional["slot"] = slot;
      optional["accepts"] = OrderedJson::array({std::string(slot) == "helmet" ? "helmet" : "sword"});
      definition["slots"].push_back(std::move(optional));
    }
    RootFixture::Write(folder / "definitions" / "walker.json", definition.dump(2) + "\n");
    return true;
  }

  // El rig de una variante, recién creado con su proyección y sus direcciones: el mismo esqueleto, con el reposo en las vistas que dibuja.
  inline bool BuildRig(RigDocument &document, const Variant &variant, std::string &problem) {
    bool done = true;
    for (std::size_t s = 1; s < SOCKETS.size(); ++s) {
      done = done && document.AddSocket(SOCKETS[s], PARENTS[s], problem);
    }
    done = done && document.AddSocket("hand.right", "pelvis", problem);
    for (const std::string &layer : Layers()) {
      done = done && document.AddLayer(layer, problem);
    }
    done = done && document.AddAction("idle", "idle", problem);
    for (const CharacterView view : variant.views) {
      done = done && document.AuthorView("idle", view, 2, std::nullopt, problem);
      for (int frame = 0; frame < 2; ++frame) {
        (void)document.SetPose("idle", view, static_cast<std::size_t>(frame), FullPose("idle", view, frame));
      }
    }
    if (variant.projection == "side-scroller") {
      done = done && document.SetFallback(CharacterView::W, CharacterView::E, true, problem) && document.SetFallback(CharacterView::N, CharacterView::E, false, problem) &&
             document.SetFallback(CharacterView::S, CharacterView::E, false, problem);
    }
    done = done && document.AddJoint("knee.left", "foot.left", problem) && document.AddJoint("knee.right", "foot.right", problem);
    for (std::size_t joint = 0; joint < 2; ++joint) {
      for (const CharacterView view : variant.views) {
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
    return done && document.SetMotion("idle", still, 2, problem);
  }

  // La caminata de una variante con la línea de tiempo: su propio clip, sus poses en las vistas que dibuja y el dibujo de sus piezas.
  inline bool AnimateWalk(RigDocument &document, const Variant &variant, const ActionSpec &action, const std::string &clipId, std::string &problem) {
    CharacterClip2D clip;
    clip.id = clipId;
    clip.frames = action.frames;
    clip.fps = action.fps;
    clip.loop = action.loop;
    clip.entryMarks.push_back(action.id + ".start");
    CharacterMark2D left;
    left.frame = 0;
    left.id = "step.left";
    CharacterMark2D right;
    right.frame = action.frames / 2;
    right.id = "step.right";
    clip.marks.push_back(left);
    clip.marks.push_back(right);
    document.Begin("caminata");
    bool done = document.SetClip(clip, problem) && document.AddAction(action.id, clipId, problem);
    CharacterMotion2D motion;
    for (const CharacterView view : variant.views) {
      done = done && document.AuthorView(action.id, view, action.frames, std::nullopt, problem);
      for (int frame = 0; done && frame < action.frames; ++frame) {
        std::string refused;
        (void)document.SetPose(action.id, view, static_cast<std::size_t>(frame), FullPose(action.id, view, frame), &refused);
        if (!refused.empty()) {
          problem = action.id + " " + ViewText(view) + " " + std::to_string(frame) + ": " + refused;
          done = false;
        }
      }
      for (const Piece &piece : Pieces()) {
        done = done && document.SetPieceFrames(piece.part + variant.suffix, piece.fragment, action.id, view, DrawingsOf(piece, action, view), problem);
      }
      motion.advance[static_cast<std::size_t>(view)] =
          std::array<double, 2>{action.stride * action.frames * Step(view).x / 4.0, action.stride * action.frames * Step(view).y / 4.0};
    }
    CharacterSupport2D leftFoot;
    leftFoot.socket = "foot.left";
    leftFoot.from = 0;
    leftFoot.to = 3;
    CharacterSupport2D rightFoot;
    rightFoot.socket = "foot.right";
    rightFoot.from = action.frames / 2;
    rightFoot.to = action.frames / 2 + 3;
    motion.support.push_back(leftFoot);
    motion.support.push_back(rightFoot);
    motion.silhouette = std::array<double, 2>{10.0, 5.0};
    done = done && document.SetMotion(action.id, motion, action.frames, problem);
    if (done) {
      document.End();
    } else {
      document.Rollback();
    }
    return done;
  }
} // namespace PerspectiveFixture
