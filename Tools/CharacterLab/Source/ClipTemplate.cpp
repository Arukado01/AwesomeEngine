#include "CharacterLab/ClipTemplate.h"
#include "CharacterLab/Strings.h"

#include <algorithm>
#include <array>
#include <utility>

namespace AeCharacterLab {
  using OrderedJson = nlohmann::ordered_json;

  namespace {
    constexpr std::array<CharacterView, CHARACTER_VIEW_COUNT> VIEWS = {CharacterView::N, CharacterView::NE, CharacterView::E, CharacterView::SE,
                                                                       CharacterView::S, CharacterView::SW, CharacterView::W, CharacterView::NW};

    std::string ViewText(CharacterView view) { return std::string(CharacterViewName(view)); }

    // La pose de reposo del rig en una vista: el primer cuadro de idle o, si no la dibuja, el de su primera acción que sí. Vacía si ninguna.
    std::vector<CharacterPoint> RestPose(const RigDraft &rig, CharacterView view) {
      if (const RigFrames *idle = rig.Pose("idle", view); idle != nullptr && !idle->empty()) {
        return idle->front();
      }
      for (const auto &[action, views] : rig.poses) {
        const RigFrames &frames = views[static_cast<std::size_t>(view)];
        if (!frames.empty()) {
          return frames.front();
        }
      }
      return {};
    }
  } // namespace

  std::optional<OrderedJson> ClipTemplateJson(const RigDraft &rig, const CharacterClip2D &clip, std::string_view action, std::string_view templateId,
                                              const std::vector<CharacterSource2D> &sources, std::string &problem) {
    if (!CharacterIds::IsLocal(templateId)) {
      problem = "a clip template ID uses lowercase ASCII letters, digits, '.', '_' or '-', starts with a letter and has at most 64 characters";
      return std::nullopt;
    }
    const auto used = rig.actions.find(std::string(action));
    if (used == rig.actions.end() || used->second != clip.id) {
      problem = "the rig '" + rig.id + "' has no action '" + std::string(action) + "' that plays the clip '" + clip.id + "'";
      return std::nullopt;
    }
    OrderedJson json = OrderedJson::object();
    json["templateId"] = std::string(templateId);
    json["rigRevision"] = rig.revision;
    json["scale"] = rig.scale;
    json["canvas"] = OrderedJson::array({rig.canvas.x, rig.canvas.y});
    json["root"] = OrderedJson::array({rig.root.x, rig.root.y});
    OrderedJson sockets = OrderedJson::array();
    for (const RigSocket &socket : rig.sockets) {
      sockets.push_back(socket.id);
    }
    json["sockets"] = std::move(sockets);
    // Los campos del clip, como en clips2d, sin su ID ni su procedencia: una plantilla no deriva de otra.
    const OrderedJson fields = ClipJson(clip);
    for (const char *key : {"frames", "fps", "mode", "mirror", "entryMarks", "marks"}) {
      json[key] = fields[key];
    }
    OrderedJson poses = OrderedJson::object();
    for (const CharacterView view : VIEWS) {
      const RigFrames *frames = rig.Pose(action, view);
      if (frames == nullptr) {
        continue;
      }
      if (frames->size() != static_cast<std::size_t>(clip.frames)) {
        problem = "the view " + ViewText(view) + " of '" + std::string(action) + "' has " + std::to_string(frames->size()) + " frames and its clip has " + std::to_string(clip.frames);
        return std::nullopt;
      }
      OrderedJson list = OrderedJson::array();
      for (const std::vector<CharacterPoint> &frame : *frames) {
        OrderedJson placed = OrderedJson::object();
        for (std::size_t s = 0; s < rig.sockets.size() && s < frame.size(); ++s) {
          placed[rig.sockets[s].id] = OrderedJson::array({frame[s].x, frame[s].y});
        }
        list.push_back(std::move(placed));
      }
      poses[ViewText(view)] = std::move(list);
    }
    if (poses.empty()) {
      problem = "the action '" + std::string(action) + "' has no drawn view to save";
      return std::nullopt;
    }
    json["poses"] = std::move(poses);
    if (const auto moved = rig.motion.find(std::string(action)); moved != rig.motion.end()) {
      json["motion"] = MotionJson(moved->second);
    }
    if (!sources.empty()) {
      OrderedJson list = OrderedJson::array();
      for (const CharacterSource2D &source : sources) {
        OrderedJson entry = OrderedJson::object();
        entry["path"] = source.path;
        entry["sha256"] = source.sha256;
        list.push_back(std::move(entry));
      }
      json["sources"] = std::move(list);
    }
    return json;
  }

  std::optional<std::string> ClipTemplateBytes(const RigDraft &rig, const CharacterClip2D &clip, std::string_view action, std::string_view templateId,
                                               const std::vector<CharacterSource2D> &sources, std::string &problem) {
    const std::optional<OrderedJson> json = ClipTemplateJson(rig, clip, action, templateId, sources, problem);
    return json ? std::optional<std::string>(json->dump(2) + "\n") : std::nullopt;
  }

  bool CanDeriveClip(const RigDraft &rig, const CharacterClipTemplate2D &source, std::string &problem) {
    if (rig.revision != source.rigRevision || rig.scale != source.scale) {
      problem = "the clip template '" + source.clip.id + "' is for rigs of revision " + std::to_string(source.rigRevision) + " and scale " + std::to_string(source.scale) +
                ", and the rig '" + rig.id + "' has revision " + std::to_string(rig.revision) + ", scale " + std::to_string(rig.scale);
      return false;
    }
    for (const std::string &socket : source.sockets) {
      if (!rig.SocketIndex(socket)) {
        problem = "the clip template '" + source.clip.id + "' places the socket '" + socket + "', which the rig '" + rig.id + "' does not have";
        return false;
      }
    }
    return true;
  }

  bool DeriveClip(RigDocument &document, const CharacterClipTemplate2D &source, std::string_view catalogIdentity, std::string_view action, std::string_view clipId,
                  std::string &problem) {
    const RigDraft &rig = document.Rig();
    if (!CanDeriveClip(rig, source, problem)) {
      return false;
    }
    if (rig.actions.contains(std::string(action))) {
      problem = "the rig already has the action '" + std::string(action) + "'";
      return false;
    }
    CharacterClip2D clip = source.clip;
    clip.id = std::string(clipId);
    clip.templateId = source.clip.id;
    clip.templateVersion = std::string(catalogIdentity);
    // Dónde queda cada socket del rig: el de la plantilla, movido con los pies; o detrás de su padre, como en reposo.
    std::vector<std::optional<std::size_t>> placed(rig.sockets.size());
    for (std::size_t s = 0; s < rig.sockets.size(); ++s) {
      const auto found = std::ranges::find(source.sockets, rig.sockets[s].id);
      if (found != source.sockets.end()) {
        placed[s] = static_cast<std::size_t>(found - source.sockets.begin());
      }
    }
    const CharacterPoint shift{rig.root.x - source.root.x, rig.root.y - source.root.y};
    document.Begin(Strings::STEP_DERIVE_CLIP);
    bool done = document.SetClip(clip, problem) && document.AddAction(std::string(action), clip.id, problem);
    for (const CharacterView view : VIEWS) {
      const CharacterPoseFrames2D &frames = source.poses[static_cast<std::size_t>(view)];
      if (!done || frames.empty()) {
        continue;
      }
      // La pose de reposo del rig en esa vista, de antes de dibujarla; sin ninguna, la que le da el rig al dibujarla.
      std::vector<CharacterPoint> rest = RestPose(document.Rig(), view);
      done = document.AuthorView(action, view, clip.frames, std::nullopt, problem);
      const RigFrames *authored = done ? document.Rig().Pose(action, view) : nullptr;
      if (authored == nullptr || authored->empty()) {
        done = false;
        continue;
      }
      if (rest.size() != document.Rig().sockets.size()) {
        rest = authored->front();
      }
      for (std::size_t f = 0; done && f < frames.size(); ++f) {
        std::vector<CharacterPoint> pose(document.Rig().sockets.size());
        std::vector<bool> ready(pose.size(), false);
        // Los padres antes que sus hijos: un socket sin sitio en la plantilla necesita ya el de su padre. El árbol no tiene ciclos.
        for (std::size_t pass = 0; pass < pose.size(); ++pass) {
          for (std::size_t s = 0; s < pose.size(); ++s) {
            if (ready[s]) {
              continue;
            }
            if (placed[s]) {
              pose[s] = CharacterPoint{frames[f][*placed[s]].x + shift.x, frames[f][*placed[s]].y + shift.y};
              ready[s] = true;
              continue;
            }
            const std::optional<std::size_t> parent = document.Rig().SocketIndex(document.Rig().sockets[s].parent);
            if (!parent) {
              pose[s] = rest[s]; // la raíz, que la plantilla no coloca, se queda en los pies
              ready[s] = true;
            } else if (ready[*parent]) {
              pose[s] = CharacterPoint{pose[*parent].x + rest[s].x - rest[*parent].x, pose[*parent].y + rest[s].y - rest[*parent].y};
              ready[s] = true;
            }
          }
        }
        std::string refused;
        if (done && (*document.Rig().Pose(action, view))[f] != pose && !document.SetPose(action, view, f, pose, &refused)) {
          problem = refused.empty() ? "the pose of view " + ViewText(view) + ", frame " + std::to_string(f) + ", could not be set" : refused;
          done = false;
        }
      }
    }
    // Su movimiento: el avance de las vistas que dibuja, movido igual que sus poses (no cambia), y sus apoyos.
    if (done && !(source.motion == CharacterMotion2D{})) {
      done = document.SetMotion(action, source.motion, clip.frames, problem);
    }
    if (done) {
      document.End();
    } else {
      document.Rollback();
    }
    return done;
  }
} // namespace AeCharacterLab
