#include "CharacterLab/RigDocument.h"
#include "CharacterLab/Strings.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace AeCharacterLab {
  using OrderedJson = nlohmann::ordered_json;

  namespace {
    constexpr int MAX_COORDINATE = 8192; // como el Character System: más allá, un dato dañado
    constexpr int MAX_CANVAS = 8192; // un rig publicado puede tener un lienzo mayor que uno creado aquí
    constexpr int REST_RISE = 8; // píxeles por encima de su padre a los que nace un socket nuevo
    constexpr double LIMIT_EPSILON = 1e-6; // la misma holgura que la validación del Character System

    constexpr std::array<CharacterView, CHARACTER_VIEW_COUNT> VIEWS = {CharacterView::N, CharacterView::NE, CharacterView::E, CharacterView::SE,
                                                                       CharacterView::S, CharacterView::SW, CharacterView::W, CharacterView::NW};

    std::string ViewText(CharacterView view) { return std::string(CharacterViewName(view)); }

    bool ValidProjection(std::string_view projection) { return projection == "topdown" || projection == "isometric" || projection == "side-scroller"; }

    CharacterPoint Clamp(CharacterPoint point) {
      return CharacterPoint{std::clamp(point.x, -MAX_COORDINATE, MAX_COORDINATE), std::clamp(point.y, -MAX_COORDINATE, MAX_COORDINATE)};
    }

    std::optional<CharacterPoint> PointOf(const OrderedJson &value) {
      if (!value.is_array() || value.size() != 2 || !value[0].is_number_integer() || !value[1].is_number_integer()) {
        return std::nullopt;
      }
      const long long x = value[0].get<long long>();
      const long long y = value[1].get<long long>();
      if (x < -MAX_COORDINATE || x > MAX_COORDINATE || y < -MAX_COORDINATE || y > MAX_COORDINATE) {
        return std::nullopt;
      }
      return CharacterPoint{static_cast<int>(x), static_cast<int>(y)};
    }

    OrderedJson PointJson(CharacterPoint point) { return OrderedJson::array({point.x, point.y}); }

    // Un número entero se escribe sin decimales, como en los catálogos: los mismos datos dan los mismos bytes.
    OrderedJson NumberJson(double value) {
      if (std::floor(value) == value && std::abs(value) <= 1e9) {
        return OrderedJson(static_cast<long long>(value));
      }
      return OrderedJson(value);
    }

    // La pista que se une a otra en ese socket (04 §17); vacío si ninguna.
    std::optional<std::string> TrackJoiningAt(const RigDraft &rig, std::string_view socket) {
      if (!rig.tracks.is_array()) {
        return std::nullopt;
      }
      for (const OrderedJson &track : rig.tracks) {
        if (track.is_object() && track.contains("anchor") && track.at("anchor").is_object() && track.at("anchor").value("socket", std::string()) == socket) {
          return track.value("trackId", std::string());
        }
      }
      return std::nullopt;
    }

    // Quita un texto de una lista JSON; devuelve si estaba.
    bool Drop(OrderedJson &list, std::string_view value) {
      if (!list.is_array()) {
        return false;
      }
      OrderedJson kept = OrderedJson::array();
      bool found = false;
      for (const OrderedJson &item : list) {
        if (item.is_string() && item.get<std::string>() == value) {
          found = true;
        } else {
          kept.push_back(item);
        }
      }
      list = std::move(kept);
      return found;
    }

    std::optional<std::vector<std::string>> StringsOf(const OrderedJson &value) {
      if (!value.is_array()) {
        return std::nullopt;
      }
      std::vector<std::string> list;
      for (const OrderedJson &item : value) {
        if (!item.is_string()) {
          return std::nullopt;
        }
        list.push_back(item.get<std::string>());
      }
      return list;
    }

    bool OnlyKeys(const OrderedJson &object, std::initializer_list<std::string_view> keys) {
      for (const auto &item : object.items()) {
        if (std::ranges::find(keys, std::string_view(item.key())) == keys.end()) {
          return false;
        }
      }
      return true;
    }

    // Cuánto se sale un ángulo de su rango, en grados; un hueso sin largo es lo peor.
    double Outside(const std::optional<double> &bend, const std::array<double, 2> &range) {
      if (!bend) {
        return std::numeric_limits<double>::infinity();
      }
      return std::max({0.0, range[0] - *bend, *bend - range[1]});
    }

    // La pose de reposo para una vista nueva sin otra de la que copiar: el primer cuadro autorado, o el esqueleto en pie desde los pies.
    std::vector<CharacterPoint> RestFrame(const RigDraft &rig) {
      for (const auto &[action, views] : rig.poses) {
        for (const RigFrames &frames : views) {
          if (!frames.empty()) {
            return frames.front();
          }
        }
      }
      std::vector<CharacterPoint> frame(rig.sockets.size(), rig.root);
      // Cada socket sube unos píxeles sobre su padre; los padres van antes en la lista o se colocan al encontrarlos.
      std::vector<bool> placed(rig.sockets.size(), false);
      for (std::size_t pass = 0; pass < rig.sockets.size(); ++pass) {
        for (std::size_t i = 0; i < rig.sockets.size(); ++i) {
          if (placed[i]) {
            continue;
          }
          const std::optional<std::size_t> parent = rig.SocketIndex(rig.sockets[i].parent);
          if (!parent) {
            frame[i] = rig.root;
            placed[i] = true;
          } else if (placed[*parent]) {
            frame[i] = Clamp(CharacterPoint{frame[*parent].x, frame[*parent].y - REST_RISE});
            placed[i] = true;
          }
        }
      }
      return frame;
    }

    bool Authored(const RigDraft &rig, CharacterView view) {
      const std::size_t v = static_cast<std::size_t>(view);
      return std::ranges::any_of(rig.poses, [v](const auto &action) { return !action.second[v].empty(); });
    }

    // Un rango en una vista sin poses no limitaría nada y el Character System lo rechaza (unused-limits): se va con la última pose de la vista.
    void DropUnusedLimits(RigDraft &rig) {
      for (const CharacterView view : VIEWS) {
        if (!Authored(rig, view)) {
          for (RigJoint &joint : rig.joints) {
            joint.limits[static_cast<std::size_t>(view)].reset();
          }
          for (RigBone &bone : rig.bones) {
            bone.lengths[static_cast<std::size_t>(view)].reset();
          }
        }
      }
      // Un hueso sin ningún rango no mide nada.
      std::erase_if(rig.bones, [](const RigBone &bone) { return std::ranges::none_of(bone.lengths, [](const auto &range) { return range.has_value(); }); });
    }

    // El avance de una vista que la acción ya no dibuja se va con ella; un movimiento que no dice nada, también.
    void DropUnusedMotion(RigDraft &rig) {
      for (auto &[action, motion] : rig.motion) {
        for (const CharacterView view : VIEWS) {
          if (rig.Pose(action, view) == nullptr) {
            motion.advance[static_cast<std::size_t>(view)].reset();
          }
        }
      }
      std::erase_if(rig.motion, [&rig](const auto &entry) { return !rig.actions.contains(entry.first) || entry.second == CharacterMotion2D{}; });
    }

    // La acción y la vista de una pista de pieza: los dos últimos tramos de su clave.
    std::optional<std::pair<std::string, std::string>> PieceTarget(const std::string &key) {
      const std::size_t view = key.rfind('/');
      const std::size_t action = view == std::string::npos || view == 0 ? std::string::npos : key.rfind('/', view - 1);
      if (action == std::string::npos) {
        return std::nullopt;
      }
      return std::pair<std::string, std::string>(key.substr(action + 1, view - action - 1), key.substr(view + 1));
    }

    // Una pista de pieza de una acción o de una vista que el rig ya no dibuja se va con ella.
    void DropUnusedPieces(RigDraft &rig) {
      std::erase_if(rig.pieces, [&rig](const auto &entry) {
        const std::optional<std::pair<std::string, std::string>> target = PieceTarget(entry.first);
        const std::optional<CharacterView> view = target ? ParseCharacterView(target->second) : std::nullopt;
        return !view || rig.Pose(target->first, *view) == nullptr;
      });
    }

    // Un clip en edición que ya no reproduce ninguna acción del rig no se publicaría para nadie: se va con la última que lo usaba.
    void DropUnusedClips(RigDraft &rig) {
      const auto unused = [&rig](const auto &entry) {
        return std::ranges::none_of(rig.actions, [&entry](const auto &action) { return action.second == entry.first; });
      };
      std::erase_if(rig.clips, unused);
      std::erase_if(rig.frameSources, unused);
    }

    bool Descendant(const RigDraft &rig, std::string_view socket, std::string_view ancestor) {
      std::set<std::string> seen;
      for (std::optional<std::size_t> at = rig.SocketIndex(socket); at; at = rig.SocketIndex(rig.sockets[*at].parent)) {
        if (!seen.insert(rig.sockets[*at].id).second) {
          return false; // un ciclo, que la validación diagnostica
        }
        if (rig.sockets[*at].parent == ancestor) {
          return true;
        }
      }
      return false;
    }
  } // namespace

  std::optional<std::size_t> RigDraft::SocketIndex(std::string_view socket) const {
    const auto found = std::ranges::find(sockets, socket, &RigSocket::id);
    return found == sockets.end() ? std::nullopt : std::optional<std::size_t>(static_cast<std::size_t>(found - sockets.begin()));
  }

  const RigFrames *RigDraft::Pose(std::string_view action, CharacterView view) const {
    const auto found = poses.find(std::string(action));
    if (found == poses.end()) {
      return nullptr;
    }
    const RigFrames &frames = found->second[static_cast<std::size_t>(view)];
    return frames.empty() ? nullptr : &frames;
  }

  std::vector<std::string> RigDraft::Children(std::string_view socket) const {
    std::vector<std::string> children;
    for (const RigSocket &item : sockets) {
      if (item.parent == socket) {
        children.push_back(item.id);
      }
    }
    return children;
  }

  const RigFallback *RigDraft::FallbackOf(std::string_view action, CharacterView view) const {
    for (const RigFallback &fallback : fallbacks) {
      if (fallback.view == view && (fallback.actions.empty() || std::ranges::find(fallback.actions, action) != fallback.actions.end())) {
        return &fallback;
      }
    }
    return nullptr;
  }

  bool RigDraft::Admits(const RigJoint &joint, std::string_view action) const {
    if (joint.track.empty() || !tracks.is_array()) {
      return true;
    }
    for (const OrderedJson &track : tracks) {
      if (track.is_object() && track.value("trackId", std::string()) == joint.track) {
        if (!track.contains("actions") || !track.at("actions").is_array() || track.at("actions").empty()) {
          return true;
        }
        for (const OrderedJson &item : track.at("actions")) {
          if (item.is_string() && item.get<std::string>() == action) {
            return true;
          }
        }
        return false;
      }
    }
    return true;
  }

  std::optional<RigDraft> ReadRig(const OrderedJson &json, std::string &problem) {
    if (!json.is_object()) {
      problem = "a rig must be a JSON object";
      return std::nullopt;
    }
    // Un campo que CharacterLab no conoce no se pierde en silencio al editar: se dice.
    static constexpr std::array<std::string_view, 23> FIELDS = {"rigId",   "revision", "projection", "scale",  "canvas",   "root",   "directions", "hysteresis",
                                                                "template", "sockets", "layers",     "order",  "actions",  "poses",  "fallbacks",  "tracks",
                                                                "postures", "joints",  "bones",      "motion", "clips",    "frameSources", "pieces"};
    for (const auto &item : json.items()) {
      if (std::ranges::find(FIELDS, std::string_view(item.key())) == FIELDS.end()) {
        problem = "'" + item.key() + "' is not a field of a rig that CharacterLab edits";
        return std::nullopt;
      }
    }
    RigDraft rig;
    const auto text = [&](const char *key, bool required, std::string &into) {
      const auto found = json.find(key);
      if (found == json.end()) {
        if (required) {
          problem = std::string("the rig has no '") + key + "'";
        }
        return !required;
      }
      if (!found->is_string()) {
        problem = std::string("'") + key + "' must be a text";
        return false;
      }
      into = found->get<std::string>();
      return true;
    };
    const auto integer = [&](const char *key, int minimum, int maximum, int &into) {
      const auto found = json.find(key);
      if (found == json.end() || !found->is_number_integer() || found->get<long long>() < minimum || found->get<long long>() > maximum) {
        problem = std::string("'") + key + "' must be an integer from " + std::to_string(minimum) + " to " + std::to_string(maximum);
        return false;
      }
      into = static_cast<int>(found->get<long long>());
      return true;
    };
    const auto point = [&](const char *key, CharacterPoint &into) {
      const auto found = json.find(key);
      const std::optional<CharacterPoint> value = found == json.end() ? std::nullopt : PointOf(*found);
      if (!value) {
        problem = std::string("'") + key + "' must be a pair [x, y] of integers";
        return false;
      }
      into = *value;
      return true;
    };
    if (!text("rigId", true, rig.id) || !integer("revision", 1, 1000000, rig.revision) || !text("projection", true, rig.projection) ||
        !integer("scale", 1, 64, rig.scale) || !point("canvas", rig.canvas) || !point("root", rig.root) || !integer("directions", 4, 8, rig.directions) ||
        !text("template", false, rig.templateId)) {
      return std::nullopt;
    }
    if (const auto found = json.find("hysteresis"); found != json.end()) {
      if (!found->is_number()) {
        problem = "'hysteresis' must be a number";
        return std::nullopt;
      }
      rig.hysteresis = found->get<double>();
    }
    // Sockets, con su padre.
    const auto sockets = json.find("sockets");
    if (sockets == json.end() || !sockets->is_array()) {
      problem = "'sockets' must be a list of sockets";
      return std::nullopt;
    }
    for (const OrderedJson &item : *sockets) {
      if (!item.is_object() || !item.contains("socketId") || !item["socketId"].is_string() || !OnlyKeys(item, {"socketId", "parent"}) ||
          (item.contains("parent") && !item["parent"].is_string())) {
        problem = "each socket must be an object with socketId and an optional parent";
        return std::nullopt;
      }
      rig.sockets.push_back(RigSocket{item["socketId"].get<std::string>(), item.value("parent", std::string())});
    }
    const auto layers = json.find("layers");
    const std::optional<std::vector<std::string>> layerList = layers == json.end() ? std::nullopt : StringsOf(*layers);
    if (!layerList) {
      problem = "'layers' must be a list of layer IDs";
      return std::nullopt;
    }
    rig.layers = *layerList;
    // Orden por vista.
    const auto order = json.find("order");
    if (order == json.end() || !order->is_object()) {
      problem = "'order' must map each view to its layers";
      return std::nullopt;
    }
    for (const auto &item : order->items()) {
      const std::optional<CharacterView> view = ParseCharacterView(item.key());
      const std::optional<std::vector<std::string>> list = StringsOf(item.value());
      if (!view || !list) {
        problem = "'order." + item.key() + "' must be a view with its list of layers";
        return std::nullopt;
      }
      rig.order[static_cast<std::size_t>(*view)] = *list;
    }
    // Acciones y sus clips.
    const auto actions = json.find("actions");
    if (actions == json.end() || !actions->is_object()) {
      problem = "'actions' must map each action to its clip";
      return std::nullopt;
    }
    for (const auto &item : actions->items()) {
      if (!item.value().is_string()) {
        problem = "'actions." + item.key() + "' must be the ID of a clip";
        return std::nullopt;
      }
      rig.actions[item.key()] = item.value().get<std::string>();
    }
    // Poses: cada cuadro coloca todos los sockets.
    const auto poses = json.find("poses");
    if (poses == json.end() || !poses->is_object()) {
      problem = "'poses' must map each action to its views";
      return std::nullopt;
    }
    for (const auto &action : poses->items()) {
      if (!action.value().is_object()) {
        problem = "'poses." + action.key() + "' must map each view to its frames";
        return std::nullopt;
      }
      auto &byView = rig.poses[action.key()];
      for (const auto &view : action.value().items()) {
        const std::optional<CharacterView> parsed = ParseCharacterView(view.key());
        if (!parsed || !view.value().is_array()) {
          problem = "'poses." + action.key() + "." + view.key() + "' must be a view with its frames";
          return std::nullopt;
        }
        RigFrames frames;
        for (const OrderedJson &frame : view.value()) {
          if (!frame.is_object() || frame.size() != rig.sockets.size()) {
            problem = "each frame of 'poses." + action.key() + "." + view.key() + "' must place every socket once";
            return std::nullopt;
          }
          std::vector<CharacterPoint> points(rig.sockets.size());
          for (std::size_t s = 0; s < rig.sockets.size(); ++s) {
            const auto found = frame.find(rig.sockets[s].id);
            const std::optional<CharacterPoint> value = found == frame.end() ? std::nullopt : PointOf(*found);
            if (!value) {
              problem = "a frame of 'poses." + action.key() + "." + view.key() + "' does not place the socket '" + rig.sockets[s].id + "'";
              return std::nullopt;
            }
            points[s] = *value;
          }
          frames.push_back(std::move(points));
        }
        byView[static_cast<std::size_t>(*parsed)] = std::move(frames);
      }
    }
    // Alternativas.
    if (const auto fallbacks = json.find("fallbacks"); fallbacks != json.end()) {
      if (!fallbacks->is_array()) {
        problem = "'fallbacks' must be a list of alternatives";
        return std::nullopt;
      }
      for (const OrderedJson &item : *fallbacks) {
        const std::optional<CharacterView> view = item.is_object() && item.contains("view") && item["view"].is_string() ? ParseCharacterView(item["view"].get<std::string>()) : std::nullopt;
        const std::optional<CharacterView> from = item.is_object() && item.contains("from") && item["from"].is_string() ? ParseCharacterView(item["from"].get<std::string>()) : std::nullopt;
        const std::string operation = item.is_object() ? item.value("operation", std::string()) : std::string();
        const std::optional<std::vector<std::string>> list = item.is_object() && item.contains("actions") ? StringsOf(item["actions"]) : std::optional<std::vector<std::string>>(std::vector<std::string>{});
        if (!view || !from || (operation != "use" && operation != "mirror") || !list || !OnlyKeys(item, {"view", "from", "operation", "actions"})) {
          problem = "each alternative must have a view, the view it comes from, operation use or mirror and an optional list of actions";
          return std::nullopt;
        }
        rig.fallbacks.push_back(RigFallback{*view, *from, operation == "mirror", *list});
      }
    }
    // Articulaciones con su rango.
    if (const auto joints = json.find("joints"); joints != json.end()) {
      if (!joints->is_array()) {
        problem = "'joints' must be a list of joints";
        return std::nullopt;
      }
      for (const OrderedJson &item : *joints) {
        if (!item.is_object() || !OnlyKeys(item, {"socket", "from", "to", "track", "limits"}) || !item.contains("socket") || !item["socket"].is_string() ||
            !item.contains("from") || !item["from"].is_string() || !item.contains("to") || !item["to"].is_string() || (item.contains("track") && !item["track"].is_string()) ||
            !item.contains("limits") || !item["limits"].is_object()) {
          problem = "each joint must have socket, from, to, an optional track and its limits";
          return std::nullopt;
        }
        RigJoint joint;
        joint.socket = item["socket"].get<std::string>();
        joint.from = item["from"].get<std::string>();
        joint.to = item["to"].get<std::string>();
        joint.track = item.value("track", std::string());
        for (const auto &limit : item["limits"].items()) {
          const std::optional<CharacterView> view = ParseCharacterView(limit.key());
          const OrderedJson &range = limit.value();
          if (!view || !range.is_array() || range.size() != 2 || !range[0].is_number() || !range[1].is_number()) {
            problem = "the limits of the joint '" + joint.socket + "' must map each view to [minimum, maximum] in degrees";
            return std::nullopt;
          }
          joint.limits[static_cast<std::size_t>(*view)] = std::array<double, 2>{range[0].get<double>(), range[1].get<double>()};
        }
        rig.joints.push_back(std::move(joint));
      }
    }
    // Un par de números [a, b], como un rango o un avance.
    const auto pair = [](const OrderedJson &value) -> std::optional<std::array<double, 2>> {
      if (!value.is_array() || value.size() != 2 || !value[0].is_number() || !value[1].is_number()) {
        return std::nullopt;
      }
      return std::array<double, 2>{value[0].get<double>(), value[1].get<double>()};
    };
    // Huesos con su largo por vista.
    if (const auto bones = json.find("bones"); bones != json.end()) {
      if (!bones->is_array()) {
        problem = "'bones' must be a list of bones";
        return std::nullopt;
      }
      for (const OrderedJson &item : *bones) {
        if (!item.is_object() || !OnlyKeys(item, {"socket", "track", "length"}) || !item.contains("socket") || !item["socket"].is_string() ||
            (item.contains("track") && !item["track"].is_string()) || !item.contains("length") || !item["length"].is_object()) {
          problem = "each bone must have socket, an optional track and its length";
          return std::nullopt;
        }
        RigBone bone;
        bone.socket = item["socket"].get<std::string>();
        bone.track = item.value("track", std::string());
        for (const auto &length : item["length"].items()) {
          const std::optional<CharacterView> view = ParseCharacterView(length.key());
          const std::optional<std::array<double, 2>> range = pair(length.value());
          if (!view || !range) {
            problem = "the length of the bone '" + bone.socket + "' must map each view to [minimum, maximum] in pixels";
            return std::nullopt;
          }
          bone.lengths[static_cast<std::size_t>(*view)] = *range;
        }
        rig.bones.push_back(std::move(bone));
      }
    }
    // Movimiento de cada acción: avance por vista, apoyos y silueta.
    if (const auto motion = json.find("motion"); motion != json.end()) {
      if (!motion->is_object()) {
        problem = "'motion' must map each action to its advance, support and silhouette";
        return std::nullopt;
      }
      for (const auto &action : motion->items()) {
        const OrderedJson &item = action.value();
        if (!item.is_object() || !OnlyKeys(item, {"advance", "support", "silhouette"}) || (item.contains("advance") && !item["advance"].is_object()) ||
            (item.contains("support") && !item["support"].is_array())) {
          problem = "'motion." + action.key() + "' must have advance, support and silhouette";
          return std::nullopt;
        }
        CharacterMotion2D read;
        if (item.contains("advance")) {
          for (const auto &advance : item["advance"].items()) {
            const std::optional<CharacterView> view = ParseCharacterView(advance.key());
            const std::optional<std::array<double, 2>> vector = pair(advance.value());
            if (!view || !vector) {
              problem = "'motion." + action.key() + ".advance' must map each view to [x, y] pixels per cycle";
              return std::nullopt;
            }
            read.advance[static_cast<std::size_t>(*view)] = *vector;
          }
        }
        if (item.contains("support")) {
          for (const OrderedJson &support : item["support"]) {
            if (!support.is_object() || !OnlyKeys(support, {"socket", "from", "to"}) || !support.contains("socket") || !support["socket"].is_string() ||
                !support.contains("from") || !support["from"].is_number_integer() || !support.contains("to") || !support["to"].is_number_integer()) {
              problem = "each support of 'motion." + action.key() + "' must have socket, from and to";
              return std::nullopt;
            }
            CharacterSupport2D entry;
            entry.socket = support["socket"].get<std::string>();
            entry.from = support["from"].get<int>();
            entry.to = support["to"].get<int>();
            read.support.push_back(std::move(entry));
          }
        }
        if (item.contains("silhouette")) {
          read.silhouette = pair(item["silhouette"]);
          if (!read.silhouette) {
            problem = "'motion." + action.key() + ".silhouette' must be [width, height] in pixels";
            return std::nullopt;
          }
        }
        rig.motion[action.key()] = std::move(read);
      }
    }
    // Solo en un borrador (5E.2): los clips en edición y de qué cuadro publicado sale cada uno de los suyos.
    if (const auto clips = json.find("clips"); clips != json.end()) {
      if (!clips->is_array()) {
        problem = "'clips' must be a list of clips";
        return std::nullopt;
      }
      for (const OrderedJson &item : *clips) {
        std::optional<CharacterClip2D> clip = ReadClip(item, problem);
        if (!clip) {
          return std::nullopt;
        }
        rig.clips[clip->id] = std::move(*clip);
      }
    }
    if (const auto sources = json.find("frameSources"); sources != json.end()) {
      if (!sources->is_object()) {
        problem = "'frameSources' must map each clip to the frames its own come from";
        return std::nullopt;
      }
      for (const auto &item : sources->items()) {
        std::vector<int> frames;
        for (const OrderedJson &frame : item.value().is_array() ? item.value() : OrderedJson::array()) {
          if (!frame.is_number_integer() || frame.get<long long>() < 0 || frame.get<long long>() >= MAX_RIG_FRAMES) {
            problem = "'frameSources." + item.key() + "' must list frames from 0";
            return std::nullopt;
          }
          frames.push_back(frame.get<int>());
        }
        if (!item.value().is_array()) {
          problem = "'frameSources." + item.key() + "' must list frames from 0";
          return std::nullopt;
        }
        rig.frameSources[item.key()] = std::move(frames);
      }
    }
    if (const auto pieces = json.find("pieces"); pieces != json.end()) {
      if (!pieces->is_object()) {
        problem = "'pieces' must map each fragment, action and view to the drawing of each frame";
        return std::nullopt;
      }
      for (const auto &item : pieces->items()) {
        const std::optional<std::vector<std::string>> regions = StringsOf(item.value());
        if (!regions || regions->empty() || regions->size() > static_cast<std::size_t>(MAX_RIG_FRAMES)) {
          problem = "'pieces." + item.key() + "' must list the drawing of each frame";
          return std::nullopt;
        }
        rig.pieces[item.key()] = *regions;
      }
    }
    if (json.contains("tracks")) {
      rig.tracks = json["tracks"];
    }
    if (json.contains("postures")) {
      rig.postures = json["postures"];
    }
    return rig;
  }

  OrderedJson RigJson(const RigDraft &rig) {
    OrderedJson json = OrderedJson::object();
    json["rigId"] = rig.id;
    json["revision"] = rig.revision;
    json["projection"] = rig.projection;
    json["scale"] = rig.scale;
    json["canvas"] = PointJson(rig.canvas);
    json["root"] = PointJson(rig.root);
    json["directions"] = rig.directions;
    if (rig.hysteresis) {
      json["hysteresis"] = NumberJson(*rig.hysteresis);
    }
    if (!rig.templateId.empty()) {
      json["template"] = rig.templateId;
    }
    OrderedJson sockets = OrderedJson::array();
    for (const RigSocket &socket : rig.sockets) {
      OrderedJson item = OrderedJson::object();
      item["socketId"] = socket.id;
      if (!socket.parent.empty()) {
        item["parent"] = socket.parent;
      }
      sockets.push_back(std::move(item));
    }
    json["sockets"] = std::move(sockets);
    json["layers"] = rig.layers;
    OrderedJson order = OrderedJson::object();
    for (const CharacterView view : VIEWS) {
      if (const auto &layers = rig.order[static_cast<std::size_t>(view)]) {
        order[ViewText(view)] = *layers;
      }
    }
    json["order"] = std::move(order);
    OrderedJson actions = OrderedJson::object();
    for (const auto &[action, clip] : rig.actions) {
      actions[action] = clip;
    }
    json["actions"] = std::move(actions);
    OrderedJson poses = OrderedJson::object();
    for (const auto &[action, views] : rig.poses) {
      OrderedJson byView = OrderedJson::object();
      for (const CharacterView view : VIEWS) {
        const RigFrames &frames = views[static_cast<std::size_t>(view)];
        if (frames.empty()) {
          continue;
        }
        OrderedJson list = OrderedJson::array();
        for (const std::vector<CharacterPoint> &frame : frames) {
          OrderedJson placed = OrderedJson::object();
          for (std::size_t s = 0; s < rig.sockets.size() && s < frame.size(); ++s) {
            placed[rig.sockets[s].id] = PointJson(frame[s]);
          }
          list.push_back(std::move(placed));
        }
        byView[ViewText(view)] = std::move(list);
      }
      if (!byView.empty()) {
        poses[action] = std::move(byView);
      }
    }
    json["poses"] = std::move(poses);
    if (!rig.fallbacks.empty()) {
      OrderedJson fallbacks = OrderedJson::array();
      for (const RigFallback &fallback : rig.fallbacks) {
        OrderedJson item = OrderedJson::object();
        item["view"] = ViewText(fallback.view);
        item["from"] = ViewText(fallback.from);
        item["operation"] = fallback.mirror ? "mirror" : "use";
        if (!fallback.actions.empty()) {
          item["actions"] = fallback.actions;
        }
        fallbacks.push_back(std::move(item));
      }
      json["fallbacks"] = std::move(fallbacks);
    }
    if (!rig.tracks.is_null()) {
      json["tracks"] = rig.tracks;
    }
    if (!rig.postures.is_null()) {
      json["postures"] = rig.postures;
    }
    if (!rig.joints.empty()) {
      OrderedJson joints = OrderedJson::array();
      for (const RigJoint &joint : rig.joints) {
        OrderedJson item = OrderedJson::object();
        item["socket"] = joint.socket;
        item["from"] = joint.from;
        item["to"] = joint.to;
        if (!joint.track.empty()) {
          item["track"] = joint.track;
        }
        OrderedJson limits = OrderedJson::object();
        for (const CharacterView view : VIEWS) {
          if (const auto &range = joint.limits[static_cast<std::size_t>(view)]) {
            limits[ViewText(view)] = OrderedJson::array({NumberJson((*range)[0]), NumberJson((*range)[1])});
          }
        }
        item["limits"] = std::move(limits);
        joints.push_back(std::move(item));
      }
      json["joints"] = std::move(joints);
    }
    if (!rig.bones.empty()) {
      OrderedJson bones = OrderedJson::array();
      for (const RigBone &bone : rig.bones) {
        OrderedJson item = OrderedJson::object();
        item["socket"] = bone.socket;
        if (!bone.track.empty()) {
          item["track"] = bone.track;
        }
        OrderedJson length = OrderedJson::object();
        for (const CharacterView view : VIEWS) {
          if (const auto &range = bone.lengths[static_cast<std::size_t>(view)]) {
            length[ViewText(view)] = OrderedJson::array({NumberJson((*range)[0]), NumberJson((*range)[1])});
          }
        }
        item["length"] = std::move(length);
        bones.push_back(std::move(item));
      }
      json["bones"] = std::move(bones);
    }
    if (!rig.motion.empty()) {
      OrderedJson motion = OrderedJson::object();
      for (const auto &[action, moved] : rig.motion) {
        OrderedJson item = OrderedJson::object();
        OrderedJson advance = OrderedJson::object();
        for (const CharacterView view : VIEWS) {
          if (const auto &vector = moved.advance[static_cast<std::size_t>(view)]) {
            advance[ViewText(view)] = OrderedJson::array({NumberJson((*vector)[0]), NumberJson((*vector)[1])});
          }
        }
        if (!advance.empty()) {
          item["advance"] = std::move(advance);
        }
        if (!moved.support.empty()) {
          OrderedJson support = OrderedJson::array();
          for (const CharacterSupport2D &entry : moved.support) {
            OrderedJson one = OrderedJson::object();
            one["socket"] = entry.socket;
            one["from"] = entry.from;
            one["to"] = entry.to;
            support.push_back(std::move(one));
          }
          item["support"] = std::move(support);
        }
        if (moved.silhouette) {
          item["silhouette"] = OrderedJson::array({NumberJson((*moved.silhouette)[0]), NumberJson((*moved.silhouette)[1])});
        }
        motion[action] = std::move(item);
      }
      json["motion"] = std::move(motion);
    }
    return json;
  }

  std::string RigBytes(const RigDraft &rig) { return RigJson(rig).dump(2) + "\n"; }

  std::string DraftBytes(const RigDraft &rig) {
    OrderedJson json = RigJson(rig);
    if (!rig.clips.empty()) {
      OrderedJson clips = OrderedJson::array();
      for (const auto &[id, clip] : rig.clips) {
        clips.push_back(ClipJson(clip));
      }
      json["clips"] = std::move(clips);
    }
    if (!rig.frameSources.empty()) {
      OrderedJson sources = OrderedJson::object();
      for (const auto &[id, frames] : rig.frameSources) {
        sources[id] = frames;
      }
      json["frameSources"] = std::move(sources);
    }
    if (!rig.pieces.empty()) {
      OrderedJson pieces = OrderedJson::object();
      for (const auto &[key, regions] : rig.pieces) {
        pieces[key] = regions;
      }
      json["pieces"] = std::move(pieces);
    }
    return json.dump(2) + "\n";
  }

  std::string PieceKey(std::string_view part, std::string_view fragment, std::string_view action, CharacterView view) {
    return std::string(part) + "/" + std::string(fragment) + "/" + std::string(action) + "/" + std::string(CharacterViewName(view));
  }

  OrderedJson ClipJson(const CharacterClip2D &clip) {
    OrderedJson json = OrderedJson::object();
    json["clipId"] = clip.id;
    json["frames"] = clip.frames;
    // La frecuencia se guarda como float: se escribe con tres decimales como mucho, para que 12.5 no salga como 12.500000001.
    json["fps"] = NumberJson(std::round(static_cast<double>(clip.fps) * 1000.0) / 1000.0);
    json["mode"] = clip.loop ? "loop" : "once";
    json["mirror"] = clip.mirror;
    json["entryMarks"] = clip.entryMarks;
    OrderedJson marks = OrderedJson::array();
    for (const CharacterMark2D &mark : clip.marks) {
      OrderedJson item = OrderedJson::object();
      item["frame"] = mark.frame;
      item["markId"] = mark.id;
      marks.push_back(std::move(item));
    }
    json["marks"] = std::move(marks);
    if (!clip.templateId.empty()) {
      json["template"] = clip.templateId;
      json["templateVersion"] = clip.templateVersion;
    }
    return json;
  }

  std::string ClipBytes(const CharacterClip2D &clip) { return ClipJson(clip).dump(2) + "\n"; }

  bool ValidClip(const CharacterClip2D &clip, std::string &problem) {
    if (!CharacterIds::IsLocal(clip.id)) {
      problem = "a clip ID uses lowercase ASCII letters, digits, '.', '_' or '-' and starts with a letter";
      return false;
    }
    if (clip.frames < 1 || clip.frames > MAX_RIG_FRAMES) {
      problem = "a clip has 1 to 256 frames";
      return false;
    }
    if (!(clip.fps > 0.f) || clip.fps > 240.f) {
      problem = "a clip plays at more than 0 and at most 240 frames per second";
      return false;
    }
    for (const std::string &mark : clip.entryMarks) {
      if (!CharacterIds::IsLocal(mark)) {
        problem = "the entry mark '" + mark + "' is not a valid ID";
        return false;
      }
    }
    for (const CharacterMark2D &mark : clip.marks) {
      if (!CharacterIds::IsLocal(mark.id) || mark.frame < 0 || mark.frame >= clip.frames) {
        problem = "the mark '" + mark.id + "' needs a valid ID and a frame from 0 to " + std::to_string(clip.frames - 1);
        return false;
      }
    }
    return true;
  }

  std::optional<CharacterClip2D> ReadClip(const OrderedJson &json, std::string &problem) {
    if (!json.is_object() || !OnlyKeys(json, {"clipId", "frames", "fps", "mode", "mirror", "entryMarks", "marks", "template", "templateVersion"}) ||
        !json.contains("clipId") || !json["clipId"].is_string() || !json.contains("frames") || !json["frames"].is_number_integer() || !json.contains("fps") ||
        !json["fps"].is_number() || !json.contains("mode") || !json["mode"].is_string() || (json.contains("mirror") && !json["mirror"].is_boolean()) ||
        (json.contains("template") && !json["template"].is_string()) || (json.contains("templateVersion") && !json["templateVersion"].is_string())) {
      problem = "a clip must have clipId, frames, fps, mode and its marks";
      return std::nullopt;
    }
    CharacterClip2D clip;
    clip.id = json["clipId"].get<std::string>();
    const long long frames = json["frames"].get<long long>();
    clip.frames = frames >= 1 && frames <= MAX_RIG_FRAMES ? static_cast<int>(frames) : 0;
    clip.fps = static_cast<float>(json["fps"].get<double>());
    const std::string mode = json["mode"].get<std::string>();
    if (mode != "loop" && mode != "once") {
      problem = "the mode of the clip '" + clip.id + "' must be loop or once";
      return std::nullopt;
    }
    clip.loop = mode == "loop";
    clip.mirror = json.value("mirror", true);
    if (json.contains("entryMarks")) {
      const std::optional<std::vector<std::string>> marks = StringsOf(json["entryMarks"]);
      if (!marks) {
        problem = "the entry marks of the clip '" + clip.id + "' must be a list of IDs";
        return std::nullopt;
      }
      clip.entryMarks = *marks;
    }
    if (json.contains("marks")) {
      if (!json["marks"].is_array()) {
        problem = "the marks of the clip '" + clip.id + "' must be a list of {frame, markId}";
        return std::nullopt;
      }
      for (const OrderedJson &item : json["marks"]) {
        if (!item.is_object() || !OnlyKeys(item, {"frame", "markId"}) || !item.contains("frame") || !item["frame"].is_number_integer() || !item.contains("markId") ||
            !item["markId"].is_string()) {
          problem = "the marks of the clip '" + clip.id + "' must be a list of {frame, markId}";
          return std::nullopt;
        }
        CharacterMark2D mark;
        mark.frame = static_cast<int>(std::clamp<long long>(item["frame"].get<long long>(), -1, MAX_RIG_FRAMES));
        mark.id = item["markId"].get<std::string>();
        clip.marks.push_back(std::move(mark));
      }
    }
    clip.templateId = json.value("template", std::string());
    clip.templateVersion = json.value("templateVersion", std::string());
    if (!ValidClip(clip, problem)) {
      problem = "the clip '" + clip.id + "': " + problem;
      return std::nullopt;
    }
    return clip;
  }

  std::optional<RigDraft> ReadTemplate(const OrderedJson &json, std::string &problem) {
    if (!json.is_object() || !json.contains("templateId") || !json["templateId"].is_string()) {
      problem = "a rig template must be a JSON object with its templateId";
      return std::nullopt;
    }
    if (json.contains("rigId") || json.contains("template")) {
      problem = "a rig template has a templateId, not a rigId, and does not derive from another template";
      return std::nullopt;
    }
    // El mismo lector que un rig: la plantilla es un rig completo con otro nombre para su ID.
    OrderedJson rig = OrderedJson::object();
    rig["rigId"] = json["templateId"];
    for (const auto &item : json.items()) {
      if (item.key() != "templateId" && item.key() != "sources") {
        rig[item.key()] = item.value();
      }
    }
    return ReadRig(rig, problem);
  }

  OrderedJson TemplateJson(const RigDraft &rig, std::string_view templateId, const std::vector<CharacterSource2D> &sources) {
    // El rig tal cual, con templateId en el sitio de rigId; una plantilla no deriva de otra, así que «template» no pasa.
    OrderedJson json = OrderedJson::object();
    json["templateId"] = std::string(templateId);
    const OrderedJson whole = RigJson(rig);
    for (const auto &item : whole.items()) {
      if (item.key() != "rigId" && item.key() != "template") {
        json[item.key()] = item.value();
      }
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

  std::string TemplateBytes(const RigDraft &rig, std::string_view templateId, const std::vector<CharacterSource2D> &sources) {
    return TemplateJson(rig, templateId, sources).dump(2) + "\n";
  }

  std::optional<double> JointBend(const RigDraft &rig, const RigJoint &joint, const std::vector<CharacterPoint> &frame) {
    const std::optional<std::size_t> from = rig.SocketIndex(joint.from);
    const std::optional<std::size_t> socket = rig.SocketIndex(joint.socket);
    const std::optional<std::size_t> to = rig.SocketIndex(joint.to);
    if (!from || !socket || !to || *from >= frame.size() || *socket >= frame.size() || *to >= frame.size()) {
      return std::nullopt;
    }
    return CharacterJointBend(frame[*from], frame[*socket], frame[*to]);
  }

  std::vector<RigViolation> RigViolations(const RigDraft &rig) {
    std::vector<RigViolation> found;
    for (const auto &[action, views] : rig.poses) {
      for (const CharacterView view : VIEWS) {
        const RigFrames &frames = views[static_cast<std::size_t>(view)];
        for (std::size_t f = 0; f < frames.size(); ++f) {
          for (std::size_t j = 0; j < rig.joints.size(); ++j) {
            const RigJoint &joint = rig.joints[j];
            const auto &range = joint.limits[static_cast<std::size_t>(view)];
            if (!range || !rig.Admits(joint, action)) {
              continue;
            }
            const std::optional<double> bend = JointBend(rig, joint, frames[f]);
            if (Outside(bend, *range) > LIMIT_EPSILON) {
              found.push_back(RigViolation{action, view, f, j, bend});
            }
          }
        }
      }
    }
    return found;
  }

  std::optional<RigDocument> RigDocument::Create(std::string id, CharacterPoint canvas, CharacterPoint root, int directions, std::string projection,
                                                 std::string &problem) {
    if (!CharacterIds::IsLocal(id)) {
      problem = "the rig ID must use lowercase ASCII letters, digits, '.', '_' or '-' and start with a letter";
      return std::nullopt;
    }
    if (canvas.x < 1 || canvas.y < 1 || canvas.x > MAX_RIG_CANVAS || canvas.y > MAX_RIG_CANVAS) {
      problem = "the canvas must be from 1 x 1 to " + std::to_string(MAX_RIG_CANVAS) + " x " + std::to_string(MAX_RIG_CANVAS);
      return std::nullopt;
    }
    if (root.x < 0 || root.y < 0 || root.x > canvas.x || root.y > canvas.y) {
      problem = "the feet must be on the canvas";
      return std::nullopt;
    }
    if (directions != 4 && directions != 8) {
      problem = "a rig has 4 or 8 directions";
      return std::nullopt;
    }
    if (!ValidProjection(projection)) {
      problem = "the projection must be topdown, isometric or side-scroller";
      return std::nullopt;
    }
    RigDraft rig;
    rig.id = std::move(id);
    rig.projection = std::move(projection);
    rig.canvas = canvas;
    rig.root = root;
    rig.directions = directions;
    rig.sockets.push_back(RigSocket{"root", ""});
    return RigDocument(std::move(rig));
  }

  std::optional<RigDocument> RigDocument::FromDraft(RigDraft draft, std::string &problem) {
    if (!CharacterIds::IsLocal(draft.id)) {
      problem = "the rig ID '" + draft.id + "' is not a valid ID";
      return std::nullopt;
    }
    if (draft.canvas.x < 1 || draft.canvas.y < 1 || draft.canvas.x > MAX_CANVAS || draft.canvas.y > MAX_CANVAS) {
      problem = "the canvas of the rig '" + draft.id + "' is not from 1 x 1 to 8192 x 8192";
      return std::nullopt;
    }
    if (draft.sockets.empty() || draft.sockets.size() > MAX_RIG_SOCKETS) {
      problem = "the rig '" + draft.id + "' must have 1 to 64 sockets";
      return std::nullopt;
    }
    std::set<std::string> ids;
    for (const RigSocket &socket : draft.sockets) {
      if (!CharacterIds::IsLocal(socket.id) || !ids.insert(socket.id).second) {
        problem = "the rig '" + draft.id + "' has an invalid or repeated socket '" + socket.id + "'";
        return std::nullopt;
      }
    }
    for (const RigSocket &socket : draft.sockets) {
      if (!socket.parent.empty() && !ids.contains(socket.parent)) {
        problem = "the parent of the socket '" + socket.id + "' does not exist";
        return std::nullopt;
      }
    }
    for (const auto &[action, views] : draft.poses) {
      for (const RigFrames &frames : views) {
        for (const std::vector<CharacterPoint> &frame : frames) {
          if (frame.size() != draft.sockets.size()) {
            problem = "a frame of '" + action + "' does not place every socket";
            return std::nullopt;
          }
        }
      }
    }
    return RigDocument(std::move(draft));
  }

  std::optional<RigDocument> RigDocument::Derive(const RigDraft &base, std::string id, std::string templateId, std::string &problem) {
    if (!CharacterIds::IsLocal(id) || !CharacterIds::IsLocal(templateId)) {
      problem = "the rig ID and the template ID must use lowercase ASCII letters, digits, '.', '_' or '-' and start with a letter";
      return std::nullopt;
    }
    RigDraft draft = base;
    draft.id = std::move(id);
    draft.templateId = std::move(templateId);
    return FromDraft(std::move(draft), problem);
  }

  bool RigDocument::KeepsTree(std::string &problem) const {
    if (state_.templateId.empty()) {
      return true;
    }
    problem = "the rig derives from the template '" + state_.templateId + "' and keeps its socket tree; make another template to change it";
    return false;
  }

  bool RigDocument::Action(std::string_view label, const std::function<bool(RigDraft &)> &change) {
    RigDraft next = state_;
    if (!change(next) || next == state_) {
      return false;
    }
    if (open_) {
      openChanged_ = true;
    } else {
      undo_.push_back(Step{std::string(label), std::move(state_)});
      if (undo_.size() > RIG_HISTORY_DEPTH) {
        undo_.pop_front();
      }
      redo_.clear();
    }
    state_ = std::move(next);
    ++revision_;
    return true;
  }

  bool RigDocument::AddSocket(std::string id, std::string parent, std::string &problem) {
    if (!KeepsTree(problem)) {
      return false;
    }
    if (!CharacterIds::IsLocal(id)) {
      problem = "a socket ID uses lowercase ASCII letters, digits, '.', '_' or '-' and starts with a letter";
      return false;
    }
    if (state_.SocketIndex(id)) {
      problem = "the rig already has a socket '" + id + "'";
      return false;
    }
    if (state_.sockets.size() >= MAX_RIG_SOCKETS) {
      problem = "a rig has at most 64 sockets";
      return false;
    }
    const std::optional<std::size_t> parentIndex = state_.SocketIndex(parent);
    if (!parentIndex) {
      problem = "choose the parent of the new socket";
      return false;
    }
    return Action(Strings::STEP_ADD_SOCKET, [&](RigDraft &rig) {
      rig.sockets.push_back(RigSocket{id, parent});
      for (auto &[action, views] : rig.poses) {
        for (RigFrames &frames : views) {
          for (std::vector<CharacterPoint> &frame : frames) {
            frame.push_back(Clamp(CharacterPoint{frame[*parentIndex].x, frame[*parentIndex].y - REST_RISE}));
          }
        }
      }
      return true;
    });
  }

  bool RigDocument::RenameSocket(std::string_view id, std::string to, std::string &problem) {
    if (!KeepsTree(problem)) {
      return false;
    }
    if (!state_.SocketIndex(id)) {
      problem = "the rig has no socket '" + std::string(id) + "'";
      return false;
    }
    if (to == id) {
      return false;
    }
    if (!CharacterIds::IsLocal(to)) {
      problem = "a socket ID uses lowercase ASCII letters, digits, '.', '_' or '-' and starts with a letter";
      return false;
    }
    if (state_.SocketIndex(to)) {
      problem = "the rig already has a socket '" + to + "'";
      return false;
    }
    const std::string old(id);
    return Action(Strings::STEP_RENAME_SOCKET, [&](RigDraft &rig) {
      for (RigSocket &socket : rig.sockets) {
        if (socket.id == old) {
          socket.id = to;
        }
        if (socket.parent == old) {
          socket.parent = to;
        }
      }
      for (RigJoint &joint : rig.joints) {
        if (joint.socket == old) {
          joint.socket = to;
        }
        if (joint.from == old) {
          joint.from = to;
        }
        if (joint.to == old) {
          joint.to = to;
        }
      }
      for (RigBone &bone : rig.bones) {
        if (bone.socket == old) {
          bone.socket = to;
        }
      }
      for (auto &[action, motion] : rig.motion) {
        for (CharacterSupport2D &support : motion.support) {
          if (support.socket == old) {
            support.socket = to;
          }
        }
      }
      // La unión de una pista a otra nombra el socket por su ID (04 §17).
      if (rig.tracks.is_array()) {
        for (OrderedJson &track : rig.tracks) {
          if (track.is_object() && track.contains("anchor") && track["anchor"].is_object() && track["anchor"].value("socket", std::string()) == old) {
            track["anchor"]["socket"] = to;
          }
        }
      }
      return true;
    });
  }

  bool RigDocument::SetParent(std::string_view id, std::string parent, std::string &problem) {
    if (!KeepsTree(problem)) {
      return false;
    }
    const std::optional<std::size_t> index = state_.SocketIndex(id);
    if (!index) {
      problem = "the rig has no socket '" + std::string(id) + "'";
      return false;
    }
    if (!state_.SocketIndex(parent)) {
      problem = "choose an existing socket as parent";
      return false;
    }
    if (parent == id || Descendant(state_, parent, id)) {
      problem = "'" + parent + "' hangs from '" + std::string(id) + "': the sockets would form a cycle";
      return false;
    }
    // Una articulación que mide hacia este socket deja de tener ese hueso: se quita antes, a mano.
    for (const RigJoint &joint : state_.joints) {
      if (joint.to == id) {
        problem = "the joint '" + joint.socket + "' measures toward '" + std::string(id) + "'; remove it before changing the parent";
        return false;
      }
    }
    return Action(Strings::STEP_SOCKET_PARENT, [&](RigDraft &rig) {
      rig.sockets[*index].parent = parent;
      for (RigJoint &joint : rig.joints) {
        if (joint.socket == id) {
          joint.from = parent; // el hueso que llega ahora sale del padre nuevo
        }
      }
      return true;
    });
  }

  bool RigDocument::RemoveSocket(std::string_view id, std::string &problem) {
    if (!KeepsTree(problem)) {
      return false;
    }
    const std::optional<std::size_t> index = state_.SocketIndex(id);
    if (!index) {
      problem = "the rig has no socket '" + std::string(id) + "'";
      return false;
    }
    if (!state_.Children(id).empty()) {
      problem = "remove or move the sockets that hang from '" + std::string(id) + "' first";
      return false;
    }
    if (state_.sockets.size() == 1) {
      problem = "a rig keeps at least one socket";
      return false;
    }
    if (const std::optional<std::string> track = TrackJoiningAt(state_, id)) {
      problem = "the track '" + *track + "' joins at '" + std::string(id) + "'";
      return false;
    }
    return Action(Strings::STEP_REMOVE_SOCKET, [&](RigDraft &rig) {
      rig.sockets.erase(rig.sockets.begin() + static_cast<std::ptrdiff_t>(*index));
      for (auto &[action, views] : rig.poses) {
        for (RigFrames &frames : views) {
          for (std::vector<CharacterPoint> &frame : frames) {
            frame.erase(frame.begin() + static_cast<std::ptrdiff_t>(*index));
          }
        }
      }
      std::erase_if(rig.joints, [&](const RigJoint &joint) { return joint.socket == id || joint.to == id || joint.from == id; });
      std::erase_if(rig.bones, [&](const RigBone &bone) { return bone.socket == id; });
      for (auto &[action, motion] : rig.motion) {
        std::erase_if(motion.support, [&](const CharacterSupport2D &support) { return support.socket == id; });
      }
      DropUnusedMotion(rig);
      return true;
    });
  }

  bool RigDocument::AddLayer(std::string id, std::string &problem) {
    if (!CharacterIds::IsLocal(id)) {
      problem = "a layer ID uses lowercase ASCII letters, digits, '.', '_' or '-' and starts with a letter";
      return false;
    }
    if (std::ranges::find(state_.layers, id) != state_.layers.end()) {
      problem = "the rig already has a layer '" + id + "'";
      return false;
    }
    if (state_.layers.size() >= MAX_RIG_LAYERS) {
      problem = "a rig has at most 64 layers";
      return false;
    }
    return Action(Strings::STEP_ADD_RIG_LAYER, [&](RigDraft &rig) {
      rig.layers.push_back(id);
      // Con pistas, cada capa la dibuja una (04 §17): la nueva va a la primera, la que pone al actor en sus pies.
      if (rig.tracks.is_array() && !rig.tracks.empty() && rig.tracks[0].is_object()) {
        if (!rig.tracks[0].contains("layers") || !rig.tracks[0]["layers"].is_array()) {
          rig.tracks[0]["layers"] = OrderedJson::array();
        }
        rig.tracks[0]["layers"].push_back(id);
      }
      return true;
    });
  }

  bool RigDocument::RemoveLayer(std::string_view id) {
    return Action(Strings::STEP_REMOVE_RIG_LAYER, [&](RigDraft &rig) {
      if (std::erase(rig.layers, std::string(id)) == 0) {
        return false;
      }
      for (auto &order : rig.order) {
        if (order) {
          std::erase(*order, std::string(id));
        }
      }
      // Sale también de su pista y de los órdenes de cada postura.
      if (rig.tracks.is_array()) {
        for (OrderedJson &track : rig.tracks) {
          if (track.is_object() && track.contains("layers")) {
            (void)Drop(track["layers"], id);
          }
        }
      }
      if (rig.postures.is_array()) {
        for (OrderedJson &posture : rig.postures) {
          if (posture.is_object() && posture.contains("order") && posture["order"].is_object()) {
            for (auto &view : posture["order"].items()) {
              (void)Drop(view.value(), id);
            }
          }
        }
      }
      return true;
    });
  }

  bool RigDocument::SetOrder(CharacterView view, std::optional<std::vector<std::string>> layers, std::string &problem) {
    if (layers) {
      std::set<std::string> seen;
      for (const std::string &layer : *layers) {
        if (std::ranges::find(state_.layers, layer) == state_.layers.end() || !seen.insert(layer).second) {
          problem = "the order of view " + ViewText(view) + " must list layers of the rig once each";
          return false;
        }
      }
    }
    return Action(Strings::STEP_LAYER_ORDER, [&](RigDraft &rig) {
      rig.order[static_cast<std::size_t>(view)] = std::move(layers);
      return true;
    });
  }

  bool RigDocument::AddAction(std::string action, std::string clip, std::string &problem) {
    if (!CharacterIds::IsLocal(action) || !CharacterIds::IsLocal(clip)) {
      problem = "choose an action ID and the clip it plays";
      return false;
    }
    if (state_.actions.contains(action)) {
      problem = "the rig already has the action '" + action + "'";
      return false;
    }
    return Action(Strings::STEP_ADD_ACTION, [&](RigDraft &rig) {
      rig.actions[action] = clip;
      return true;
    });
  }

  bool RigDocument::RemoveAction(std::string_view action, std::string &problem) {
    if (!state_.actions.contains(std::string(action))) {
      return false;
    }
    // Una lista de acciones vacía significa «todas»: una pista que solo hace esta acción no puede quedarse sin ninguna.
    if (state_.tracks.is_array()) {
      for (const OrderedJson &track : state_.tracks) {
        if (track.is_object() && track.contains("actions") && track.at("actions").is_array() && track.at("actions").size() == 1 && track.at("actions")[0].is_string() &&
            track.at("actions")[0].get<std::string>() == action) {
          problem = "the track '" + track.value("trackId", std::string()) + "' plays only '" + std::string(action) + "'";
          return false;
        }
      }
    }
    return Action(Strings::STEP_REMOVE_ACTION, [&](RigDraft &rig) {
      rig.actions.erase(std::string(action));
      rig.poses.erase(std::string(action));
      // Por la misma razón, una alternativa o una postura que solo valían para ella se van con ella.
      std::vector<RigFallback> fallbacks;
      for (RigFallback fallback : rig.fallbacks) {
        const bool listed = std::erase(fallback.actions, std::string(action)) > 0;
        if (!listed || !fallback.actions.empty()) {
          fallbacks.push_back(std::move(fallback));
        }
      }
      rig.fallbacks = std::move(fallbacks);
      if (rig.tracks.is_array()) {
        for (OrderedJson &track : rig.tracks) {
          if (track.is_object() && track.contains("actions")) {
            (void)Drop(track["actions"], action);
          }
        }
      }
      if (rig.postures.is_array()) {
        OrderedJson kept = OrderedJson::array();
        for (OrderedJson &posture : rig.postures) {
          if (!(posture.is_object() && posture.contains("actions") && Drop(posture["actions"], action) && posture["actions"].empty())) {
            kept.push_back(posture);
          }
        }
        rig.postures = std::move(kept);
      }
      DropUnusedLimits(rig);
      DropUnusedMotion(rig);
      DropUnusedClips(rig);
      DropUnusedPieces(rig);
      return true;
    });
  }

  bool RigDocument::AuthorView(std::string_view action, CharacterView view, int frames, std::optional<CharacterView> from, std::string &problem, bool mirrored) {
    if (!state_.actions.contains(std::string(action))) {
      problem = "the rig has no action '" + std::string(action) + "'";
      return false;
    }
    if (frames < 1 || frames > MAX_RIG_FRAMES) {
      problem = "an action has 1 to 256 frames";
      return false;
    }
    if (state_.Pose(action, view)) {
      problem = "the view " + ViewText(view) + " of '" + std::string(action) + "' already has its pose";
      return false;
    }
    // Todas las vistas de una acción tienen los cuadros de su clip.
    if (const auto found = state_.poses.find(std::string(action)); found != state_.poses.end()) {
      for (const RigFrames &other : found->second) {
        if (!other.empty() && other.size() != static_cast<std::size_t>(frames)) {
          problem = "the other views of '" + std::string(action) + "' have " + std::to_string(other.size()) + " frames";
          return false;
        }
      }
    }
    return Action(Strings::STEP_AUTHOR_VIEW, [&](RigDraft &rig) {
      RigFrames made;
      const RigFrames *source = from ? rig.Pose(action, *from) : nullptr;
      const bool reflect = mirrored && source != nullptr; // solo se refleja la vista pedida, nunca la que se busca en su lugar
      if (source == nullptr) {
        for (const CharacterView other : VIEWS) {
          if ((source = rig.Pose(action, other)) != nullptr) {
            break;
          }
        }
      }
      if (source != nullptr) {
        made = *source;
        // El espejo del Character System refleja sobre el lienzo (x -> ancho - x): la vista nueva empieza como se veía.
        if (reflect) {
          for (std::vector<CharacterPoint> &frame : made) {
            for (CharacterPoint &point : frame) {
              point = Clamp(CharacterPoint{rig.canvas.x - point.x, point.y});
            }
          }
        }
      } else {
        made.assign(static_cast<std::size_t>(frames), RestFrame(rig));
      }
      rig.poses[std::string(action)][static_cast<std::size_t>(view)] = std::move(made);
      // Una vista autorada necesita su orden de capas: el de otra vista, o todas las capas.
      auto &order = rig.order[static_cast<std::size_t>(view)];
      if (!order) {
        for (const auto &other : rig.order) {
          if (other) {
            order = other;
            break;
          }
        }
        if (!order) {
          order = rig.layers;
        }
      }
      return true;
    });
  }

  bool RigDocument::RemoveView(std::string_view action, CharacterView view) {
    return Action(Strings::STEP_REMOVE_VIEW, [&](RigDraft &rig) {
      const auto found = rig.poses.find(std::string(action));
      if (found == rig.poses.end() || found->second[static_cast<std::size_t>(view)].empty()) {
        return false;
      }
      found->second[static_cast<std::size_t>(view)].clear();
      if (std::ranges::all_of(found->second, [](const RigFrames &frames) { return frames.empty(); })) {
        rig.poses.erase(found);
      }
      DropUnusedLimits(rig);
      DropUnusedMotion(rig);
      DropUnusedPieces(rig);
      return true;
    });
  }

  bool RigDocument::SetFallback(CharacterView view, CharacterView from, bool mirror, std::string &problem) {
    if (view == from) {
      problem = "an alternative comes from another view";
      return false;
    }
    if (mirror && MirrorCharacterView(from) != view) {
      problem = "a mirror turns " + ViewText(from) + " into " + ViewText(MirrorCharacterView(from)) + ", not into " + ViewText(view);
      return false;
    }
    return Action(Strings::STEP_FALLBACK, [&](RigDraft &rig) {
      std::erase_if(rig.fallbacks, [&](const RigFallback &fallback) { return fallback.view == view; });
      rig.fallbacks.push_back(RigFallback{view, from, mirror, {}});
      return true;
    });
  }

  bool RigDocument::RemoveFallback(CharacterView view) {
    return Action(Strings::STEP_REMOVE_FALLBACK, [&](RigDraft &rig) { return std::erase_if(rig.fallbacks, [&](const RigFallback &fallback) { return fallback.view == view; }) > 0; });
  }

  bool RigDocument::MoveSocket(std::string_view action, CharacterView view, std::size_t frame, std::string_view socket, CharacterPoint to, bool children,
                               std::string *problem) {
    const RigFrames *frames = state_.Pose(action, view);
    const std::optional<std::size_t> index = state_.SocketIndex(socket);
    if (frames == nullptr || frame >= frames->size() || !index) {
      return false;
    }
    const std::vector<CharacterPoint> &before = (*frames)[frame];
    const CharacterPoint target = Clamp(to);
    const CharacterPoint delta{target.x - before[*index].x, target.y - before[*index].y};
    if (delta.x == 0 && delta.y == 0) {
      return false;
    }
    // Lo que se mueve: el socket y, si se pide, todo lo que cuelga de él.
    std::vector<bool> moved(state_.sockets.size(), false);
    moved[*index] = true;
    if (children) {
      for (std::size_t s = 0; s < state_.sockets.size(); ++s) {
        moved[s] = moved[s] || Descendant(state_, state_.sockets[s].id, socket);
      }
    }
    std::vector<CharacterPoint> after = before;
    for (std::size_t s = 0; s < after.size(); ++s) {
      if (moved[s]) {
        after[s] = Clamp(CharacterPoint{after[s].x + delta.x, after[s].y + delta.y});
      }
    }
    // R46: el arrastre no saca una articulación de su rango ni empeora una que ya estaba fuera.
    for (const RigJoint &joint : state_.joints) {
      const auto &range = joint.limits[static_cast<std::size_t>(view)];
      if (!range || !state_.Admits(joint, action)) {
        continue;
      }
      const auto involved = [&](const std::string &name) {
        const std::optional<std::size_t> at = state_.SocketIndex(name);
        return at && moved[*at];
      };
      if (!involved(joint.socket) && !involved(joint.from) && !involved(joint.to)) {
        continue;
      }
      const double was = Outside(JointBend(state_, joint, before), *range);
      const double now = Outside(JointBend(state_, joint, after), *range);
      if (now > LIMIT_EPSILON && now > was + LIMIT_EPSILON) {
        if (problem != nullptr) {
          *problem = "the joint '" + joint.socket + "' would leave its range in view " + ViewText(view);
        }
        return false;
      }
    }
    return Action(Strings::STEP_MOVE_SOCKET, [&](RigDraft &rig) {
      rig.poses[std::string(action)][static_cast<std::size_t>(view)][frame] = after;
      return true;
    });
  }

  bool RigDocument::CopyFrame(std::string_view action, CharacterView view, std::size_t from, std::size_t to) {
    const RigFrames *frames = state_.Pose(action, view);
    if (frames == nullptr || from >= frames->size() || to >= frames->size() || from == to) {
      return false;
    }
    return Action(Strings::STEP_COPY_FRAME, [&](RigDraft &rig) {
      RigFrames &list = rig.poses[std::string(action)][static_cast<std::size_t>(view)];
      list[to] = list[from];
      return true;
    });
  }

  bool RigDocument::AddJoint(std::string socket, std::string to, std::string &problem) {
    const std::optional<std::size_t> index = state_.SocketIndex(socket);
    const std::optional<std::size_t> child = state_.SocketIndex(to);
    if (!index || state_.sockets[*index].parent.empty()) {
      problem = "a joint is a socket with a parent: the bone that arrives";
      return false;
    }
    if (!child || state_.sockets[*child].parent != socket) {
      problem = "choose a socket that hangs from '" + socket + "': the bone that leaves";
      return false;
    }
    if (std::ranges::any_of(state_.joints, [&](const RigJoint &joint) { return joint.socket == socket && joint.to == to; })) {
      problem = "the rig already limits the joint '" + socket + "' toward '" + to + "'";
      return false;
    }
    if (state_.joints.size() >= MAX_RIG_SOCKETS) {
      problem = "a rig has at most 64 joints";
      return false;
    }
    const std::string from = state_.sockets[*index].parent;
    return Action(Strings::STEP_ADD_JOINT, [&](RigDraft &rig) {
      RigJoint joint;
      joint.socket = socket;
      joint.from = from;
      joint.to = to;
      // Nace sin limitar nada, con el rango entero en cada vista dibujada: el autor lo estrecha vista a vista.
      for (const CharacterView view : VIEWS) {
        if (Authored(rig, view)) {
          joint.limits[static_cast<std::size_t>(view)] = std::array<double, 2>{-180.0, 180.0};
        }
      }
      rig.joints.push_back(std::move(joint));
      return true;
    });
  }

  bool RigDocument::RemoveJoint(std::size_t index) {
    return Action(Strings::STEP_REMOVE_JOINT, [&](RigDraft &rig) {
      if (index >= rig.joints.size()) {
        return false;
      }
      rig.joints.erase(rig.joints.begin() + static_cast<std::ptrdiff_t>(index));
      return true;
    });
  }

  bool RigDocument::SetLimits(std::size_t index, CharacterView view, std::optional<std::array<double, 2>> limits, std::string &problem) {
    if (index >= state_.joints.size()) {
      return false;
    }
    if (limits) {
      const auto [low, high] = *limits;
      if (!(low >= -180.0 && high <= 180.0 && low <= high)) {
        problem = "a range goes from -180 to 180 degrees, with the minimum first";
        return false;
      }
      if (!Authored(state_, view)) {
        problem = "the view " + ViewText(view) + " has no pose of its own: a mirrored or substituted view follows the range of the view it comes from";
        return false;
      }
    }
    return Action(Strings::STEP_JOINT_LIMITS, [&](RigDraft &rig) {
      rig.joints[index].limits[static_cast<std::size_t>(view)] = limits;
      return true;
    });
  }

  namespace {
    // Los cuadros que tienen hoy las poses de las acciones que usan un clip; 0 si ninguna está dibujada.
    std::size_t PosedFrames(const RigDraft &rig, const std::string &clipId) {
      for (const auto &[action, clip] : rig.actions) {
        const auto posed = rig.poses.find(action);
        if (clip != clipId || posed == rig.poses.end()) {
          continue;
        }
        for (const RigFrames &frames : posed->second) {
          if (!frames.empty()) {
            return frames.size();
          }
        }
      }
      return 0;
    }

    // El cuadro nuevo en el que queda un cuadro de antes: el primero que sale de él; vacío si se quitó.
    std::optional<int> Moved(const std::vector<int> &plan, int before) {
      const auto found = std::ranges::find(plan, before);
      return found == plan.end() ? std::nullopt : std::optional<int>(static_cast<int>(found - plan.begin()));
    }

    // Lleva lo que depende de los cuadros de un clip a su nuevo reparto: plan[i] dice de qué cuadro de antes sale el cuadro i. Cambian las
    // poses de las acciones que lo usan, sus apoyos, y la cuenta de qué cuadro publicado sigue cada uno, que es la que usan las piezas al publicar.
    void Reframe(RigDraft &rig, const std::string &clipId, const std::vector<int> &plan, std::size_t before) {
      for (const auto &[action, clip] : rig.actions) {
        if (clip != clipId) {
          continue;
        }
        if (const auto posed = rig.poses.find(action); posed != rig.poses.end()) {
          for (RigFrames &frames : posed->second) {
            if (frames.empty()) {
              continue;
            }
            RigFrames next;
            for (const int from : plan) {
              next.push_back(frames[std::min(static_cast<std::size_t>(from), frames.size() - 1)]);
            }
            frames = std::move(next);
          }
        }
        if (const auto motion = rig.motion.find(action); motion != rig.motion.end()) {
          std::vector<CharacterSupport2D> kept;
          for (CharacterSupport2D support : motion->second.support) {
            // El apoyo cubre los cuadros que salen de los que cubría. Es un tramo del ciclo: puede empezar al final y acabar al principio.
            const std::size_t count = plan.size();
            std::vector<bool> inside(count, false);
            for (std::size_t i = 0; i < count; ++i) {
              inside[i] = support.from <= support.to ? plan[i] >= support.from && plan[i] <= support.to : plan[i] >= support.from || plan[i] <= support.to;
            }
            if (std::ranges::none_of(inside, [](bool value) { return value; })) {
              continue; // se quitó su único cuadro
            }
            std::size_t first = 0;
            if (!std::ranges::all_of(inside, [](bool value) { return value; })) {
              while (!(inside[first] && !inside[(first + count - 1) % count])) {
                ++first;
              }
            }
            std::size_t last = first;
            for (std::size_t steps = 1; steps < count && inside[(last + 1) % count]; ++steps) {
              last = (last + 1) % count;
            }
            support.from = static_cast<int>(first);
            support.to = static_cast<int>(last);
            kept.push_back(std::move(support));
          }
          motion->second.support = std::move(kept);
        }
      }
      // Las pistas de pieza de esas acciones, igual que sus poses.
      for (auto &[key, regions] : rig.pieces) {
        const std::optional<std::pair<std::string, std::string>> target = PieceTarget(key);
        const auto used = target ? rig.actions.find(target->first) : rig.actions.end();
        if (used == rig.actions.end() || used->second != clipId || regions.empty()) {
          continue;
        }
        std::vector<std::string> next;
        for (const int from : plan) {
          next.push_back(regions[std::min(static_cast<std::size_t>(from), regions.size() - 1)]);
        }
        regions = std::move(next);
      }
      std::vector<int> sources;
      if (const auto known = rig.frameSources.find(clipId); known != rig.frameSources.end()) {
        sources = known->second;
      } else {
        for (std::size_t i = 0; i < before; ++i) {
          sources.push_back(static_cast<int>(i));
        }
      }
      std::vector<int> next;
      for (const int from : plan) {
        next.push_back(sources.empty() ? 0 : sources[std::min(static_cast<std::size_t>(from), sources.size() - 1)]);
      }
      rig.frameSources[clipId] = std::move(next);
    }

    // Las marcas de un clip tras un reparto de cuadros: cada una va al primer cuadro que sale del suyo, y se va con el que se quita.
    std::vector<CharacterMark2D> MovedMarks(const std::vector<CharacterMark2D> &marks, const std::vector<int> &plan) {
      std::vector<CharacterMark2D> moved;
      for (CharacterMark2D mark : marks) {
        if (const std::optional<int> frame = Moved(plan, mark.frame)) {
          mark.frame = *frame;
          moved.push_back(std::move(mark));
        }
      }
      return moved;
    }
  } // namespace

  bool RigDocument::SetClip(CharacterClip2D clip, std::string &problem) {
    // La frecuencia, con los tres decimales con los que se escribe: lo que queda en memoria es lo que se guarda.
    clip.fps = static_cast<float>(std::round(static_cast<double>(clip.fps) * 1000.0) / 1000.0);
    if (!ValidClip(clip, problem)) {
      return false;
    }
    // Sin doble emisión (04 §13.1): una marca no se repite en su cuadro ni entre las de entrada.
    for (std::size_t i = 0; i < clip.entryMarks.size(); ++i) {
      if (std::find(clip.entryMarks.begin(), clip.entryMarks.begin() + static_cast<std::ptrdiff_t>(i), clip.entryMarks[i]) != clip.entryMarks.begin() + static_cast<std::ptrdiff_t>(i)) {
        problem = "the clip '" + clip.id + "' already emits the mark '" + clip.entryMarks[i] + "' when it starts";
        return false;
      }
    }
    for (std::size_t i = 0; i < clip.marks.size(); ++i) {
      for (std::size_t j = 0; j < i; ++j) {
        if (clip.marks[j] == clip.marks[i]) {
          problem = "the clip '" + clip.id + "' already emits the mark '" + clip.marks[i].id + "' at frame " + std::to_string(clip.marks[i].frame);
          return false;
        }
      }
    }
    return Action(Strings::STEP_SET_CLIP, [&](RigDraft &rig) {
      // Con otros cuadros, las poses de sus acciones los siguen: los nuevos repiten el último y los que sobran se van.
      const std::size_t posed = PosedFrames(rig, clip.id);
      if (posed != 0 && posed != static_cast<std::size_t>(clip.frames)) {
        std::vector<int> plan;
        for (int i = 0; i < clip.frames; ++i) {
          plan.push_back(std::min(i, static_cast<int>(posed) - 1));
        }
        Reframe(rig, clip.id, plan, posed);
      }
      rig.clips[clip.id] = clip;
      return true;
    });
  }

  bool RigDocument::InsertFrame(const CharacterClip2D &clip, std::size_t at, std::string &problem) {
    if (at >= static_cast<std::size_t>(clip.frames)) {
      problem = "the clip '" + clip.id + "' has no frame " + std::to_string(at);
      return false;
    }
    if (clip.frames >= MAX_RIG_FRAMES) {
      problem = "a clip has at most 256 frames";
      return false;
    }
    std::vector<int> plan;
    for (int i = 0; i < clip.frames; ++i) {
      plan.push_back(i);
      if (static_cast<std::size_t>(i) == at) {
        plan.push_back(i); // el cuadro nuevo, detrás del suyo y con su misma pose
      }
    }
    CharacterClip2D next = clip;
    next.frames = clip.frames + 1;
    next.marks = MovedMarks(clip.marks, plan);
    return Action(Strings::STEP_INSERT_FRAME, [&](RigDraft &rig) {
      Reframe(rig, clip.id, plan, static_cast<std::size_t>(clip.frames));
      rig.clips[clip.id] = next;
      return true;
    });
  }

  bool RigDocument::RemoveFrame(const CharacterClip2D &clip, std::size_t at, std::string &problem) {
    if (at >= static_cast<std::size_t>(clip.frames)) {
      problem = "the clip '" + clip.id + "' has no frame " + std::to_string(at);
      return false;
    }
    if (clip.frames < 2) {
      problem = "a clip keeps at least one frame";
      return false;
    }
    std::vector<int> plan;
    for (int i = 0; i < clip.frames; ++i) {
      if (static_cast<std::size_t>(i) != at) {
        plan.push_back(i);
      }
    }
    CharacterClip2D next = clip;
    next.frames = clip.frames - 1;
    next.marks = MovedMarks(clip.marks, plan);
    return Action(Strings::STEP_REMOVE_FRAME, [&](RigDraft &rig) {
      Reframe(rig, clip.id, plan, static_cast<std::size_t>(clip.frames));
      rig.clips[clip.id] = next;
      return true;
    });
  }

  bool RigDocument::PasteFrame(std::string_view fromAction, CharacterView fromView, std::size_t fromFrame, std::string_view toAction, CharacterView toView,
                               std::size_t toFrame, std::string *problem) {
    const RigFrames *from = state_.Pose(fromAction, fromView);
    if (from == nullptr || fromFrame >= from->size()) {
      return false;
    }
    const std::vector<CharacterPoint> pose = (*from)[fromFrame];
    return SetPose(toAction, toView, toFrame, pose, problem);
  }

  bool RigDocument::SetPose(std::string_view action, CharacterView view, std::size_t frame, const std::vector<CharacterPoint> &pose, std::string *problem) {
    const RigFrames *frames = state_.Pose(action, view);
    if (frames == nullptr || frame >= frames->size() || pose.size() != state_.sockets.size()) {
      return false;
    }
    std::vector<CharacterPoint> after = pose;
    for (CharacterPoint &point : after) {
      point = Clamp(point);
    }
    // R46, como el arrastre: la pose no saca una articulación de su rango ni empeora una que ya estaba fuera.
    const std::vector<CharacterPoint> &before = (*frames)[frame];
    for (const RigJoint &joint : state_.joints) {
      const auto &range = joint.limits[static_cast<std::size_t>(view)];
      if (!range || !state_.Admits(joint, action)) {
        continue;
      }
      const double was = Outside(JointBend(state_, joint, before), *range);
      const double now = Outside(JointBend(state_, joint, after), *range);
      if (now > LIMIT_EPSILON && now > was + LIMIT_EPSILON) {
        if (problem != nullptr) {
          *problem = "the joint '" + joint.socket + "' would leave its range in view " + ViewText(view);
        }
        return false;
      }
    }
    return Action(Strings::STEP_PASTE_FRAME, [&](RigDraft &rig) {
      rig.poses[std::string(action)][static_cast<std::size_t>(view)][frame] = after;
      return true;
    });
  }

  bool RigDocument::SetPieceFrames(std::string_view part, std::string_view fragment, std::string_view action, CharacterView view, std::vector<std::string> regions,
                                   std::string &problem) {
    const RigFrames *frames = state_.Pose(action, view);
    if (frames == nullptr) {
      problem = "the action '" + std::string(action) + "' has no pose in view " + ViewText(view);
      return false;
    }
    if (!CharacterIds::IsLocal(part) || !CharacterIds::IsLocal(fragment)) {
      problem = "choose a fragment of a part of this catalog";
      return false;
    }
    if (!regions.empty() && (regions.size() != frames->size() || std::ranges::any_of(regions, [](const std::string &region) { return region.empty(); }))) {
      problem = "a fragment needs one drawing for each of the " + std::to_string(frames->size()) + " frames of '" + std::string(action) + "'";
      return false;
    }
    const std::string key = PieceKey(part, fragment, action, view);
    return Action(Strings::STEP_PIECE_FRAMES, [&](RigDraft &rig) {
      if (regions.empty()) {
        rig.pieces.erase(key);
      } else {
        rig.pieces[key] = regions;
      }
      return true;
    });
  }

  bool RigDocument::SetMotion(std::string_view action, CharacterMotion2D motion, int frames, std::string &problem) {
    if (!state_.actions.contains(std::string(action))) {
      problem = "the rig has no action '" + std::string(action) + "'";
      return false;
    }
    for (const CharacterView view : VIEWS) {
      if (motion.advance[static_cast<std::size_t>(view)] && state_.Pose(action, view) == nullptr) {
        problem = "the action '" + std::string(action) + "' has no pose in view " + ViewText(view) + ": a mirrored or substituted view follows the advance of the view it comes from";
        return false;
      }
    }
    for (const CharacterSupport2D &support : motion.support) {
      if (!state_.SocketIndex(support.socket)) {
        problem = "the rig has no socket '" + support.socket + "'";
        return false;
      }
      if (support.from < 0 || support.to < 0 || support.from >= frames || support.to >= frames) {
        problem = "a support of '" + std::string(action) + "' goes between frames 0 and " + std::to_string(frames - 1);
        return false;
      }
    }
    if (motion.silhouette && ((*motion.silhouette)[0] < 0 || (*motion.silhouette)[1] < 0)) {
      problem = "the silhouette may change 0 pixels or more";
      return false;
    }
    return Action(Strings::STEP_SET_MOTION, [&](RigDraft &rig) {
      if (motion == CharacterMotion2D{}) {
        rig.motion.erase(std::string(action));
      } else {
        rig.motion[std::string(action)] = motion;
      }
      return true;
    });
  }

  bool RigDocument::MeasureBones(double margin) {
    return Action(Strings::STEP_MEASURE_BONES, [&](RigDraft &rig) {
      std::vector<RigBone> measured;
      for (std::size_t s = 0; s < rig.sockets.size(); ++s) {
        const std::optional<std::size_t> parent = rig.SocketIndex(rig.sockets[s].parent);
        if (!parent) {
          continue;
        }
        RigBone bone;
        bone.socket = rig.sockets[s].id;
        if (const auto known = std::ranges::find(rig.bones, bone.socket, &RigBone::socket); known != rig.bones.end()) {
          bone.track = known->track; // medir otra vez no cambia qué pista lo comprueba
        }
        bool any = false;
        for (const CharacterView view : VIEWS) {
          double low = std::numeric_limits<double>::infinity();
          double high = 0.0;
          for (const auto &[action, views] : rig.poses) {
            for (const std::vector<CharacterPoint> &frame : views[static_cast<std::size_t>(view)]) {
              const double length = std::hypot(static_cast<double>(frame[s].x - frame[*parent].x), static_cast<double>(frame[s].y - frame[*parent].y));
              low = std::min(low, length);
              high = std::max(high, length);
            }
          }
          if (low <= high) {
            // A la décima, hacia fuera: el rango admite lo que ya está dibujado.
            bone.lengths[static_cast<std::size_t>(view)] = std::array<double, 2>{std::max(0.0, std::floor((low - margin) * 10.0) / 10.0), std::ceil((high + margin) * 10.0) / 10.0};
            any = true;
          }
        }
        if (any) {
          measured.push_back(std::move(bone));
        }
      }
      rig.bones = std::move(measured);
      return true;
    });
  }

  bool RigDocument::ClearBones() {
    return Action(Strings::STEP_CLEAR_BONES, [](RigDraft &rig) {
      rig.bones.clear();
      return true;
    });
  }

  void RigDocument::Published() {
    if (state_.clips.empty() && state_.frameSources.empty() && state_.pieces.empty()) {
      return;
    }
    // Sus clips ya son los del catálogo, que es la nueva partida. Los pasos anteriores contaban los cuadros desde la versión de antes: deshacerlos
    // dejaría poses con otros cuadros que su clip, así que el historial empieza de nuevo.
    state_.clips.clear();
    state_.frameSources.clear();
    state_.pieces.clear();
    undo_.clear();
    redo_.clear();
    open_.reset();
    openChanged_ = false;
    ++revision_;
  }

  void RigDocument::Begin(std::string label) {
    if (open_) {
      return;
    }
    open_ = Step{std::move(label), state_};
    openChanged_ = false;
  }

  void RigDocument::End() {
    if (!open_) {
      return;
    }
    if (openChanged_) {
      undo_.push_back(std::move(*open_));
      if (undo_.size() > RIG_HISTORY_DEPTH) {
        undo_.pop_front();
      }
      redo_.clear();
    }
    open_.reset();
    openChanged_ = false;
  }

  void RigDocument::Rollback() {
    if (!open_) {
      return;
    }
    if (openChanged_) {
      state_ = std::move(open_->state);
      ++revision_;
    }
    open_.reset();
    openChanged_ = false;
  }

  bool RigDocument::Undo() {
    End();
    if (undo_.empty()) {
      return false;
    }
    Step step = std::move(undo_.back());
    undo_.pop_back();
    redo_.push_back(Step{step.label, std::move(state_)});
    state_ = std::move(step.state);
    ++revision_;
    return true;
  }

  bool RigDocument::Redo() {
    if (!CanRedo()) {
      return false;
    }
    End();
    Step step = std::move(redo_.back());
    redo_.pop_back();
    undo_.push_back(Step{step.label, std::move(state_)});
    state_ = std::move(step.state);
    ++revision_;
    return true;
  }

  std::string RigDocument::UndoLabel() const {
    if (open_ && openChanged_) {
      return open_->label;
    }
    return undo_.empty() ? std::string() : undo_.back().label;
  }

  std::string RigDocument::RedoLabel() const { return redo_.empty() || openChanged_ ? std::string() : redo_.back().label; }
} // namespace AeCharacterLab
