#pragma once

#include "Graphics/Characters/CharacterCatalog2D.h"

#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Rig en edición con su historial.
namespace AeCharacterLab {
  inline constexpr int MAX_RIG_CANVAS = 512; // lado máximo del lienzo de un rig
  inline constexpr std::size_t RIG_HISTORY_DEPTH = 128; // pasos que se pueden deshacer
  inline constexpr std::size_t MAX_RIG_SOCKETS = 64; // como el Character System
  inline constexpr std::size_t MAX_RIG_LAYERS = 64;
  inline constexpr int MAX_RIG_FRAMES = 256; // cuadros de un clip

  // Socket del esqueleto unido a su padre.
  struct RigSocket {
    std::string id;
    std::string parent; // vacío en la raíz

    bool operator==(const RigSocket &) const = default;
  };

  // Alternativa de una vista sin pose propia.
  struct RigFallback {
    CharacterView view = CharacterView::W;
    CharacterView from = CharacterView::E;
    bool mirror = true;
    std::vector<std::string> actions; // vacío son todas

    bool operator==(const RigFallback &) const = default;
  };

  // Articulación con su rango por vista.
  struct RigJoint {
    std::string socket;
    std::string from; // su padre
    std::string to; // el hijo hacia el que mide
    std::string track; // pista que la comprueba, vacío todas
    std::array<std::optional<std::array<double, 2>>, CHARACTER_VIEW_COUNT> limits; // grados, mínimo y máximo

    bool operator==(const RigJoint &) const = default;
  };

  // Largo de un hueso y su rango por vista.
  struct RigBone {
    std::string socket; // el extremo del hueso
    std::string track; // pista que lo comprueba, vacío todas
    std::array<std::optional<std::array<double, 2>>, CHARACTER_VIEW_COUNT> lengths; // píxeles, mínimo y máximo

    bool operator==(const RigBone &) const = default;
  };

  using RigFrames = std::vector<std::vector<CharacterPoint>>; // posiciones de socket por cuadro

  // Rig como se publica en rigs2d.
  struct RigDraft {
    std::string id;
    int revision = 1;
    std::string projection = "side-scroller";
    int scale = 1;
    CharacterPoint canvas{64, 64};
    CharacterPoint root{32, 63};
    int directions = 4;
    std::optional<double> hysteresis;
    std::string templateId; // plantilla de la que deriva
    std::vector<RigSocket> sockets;
    std::vector<std::string> layers;
    std::array<std::optional<std::vector<std::string>>, CHARACTER_VIEW_COUNT> order; // de atrás adelante por vista
    std::map<std::string, std::string> actions; // acción -> clip
    std::map<std::string, std::array<RigFrames, CHARACTER_VIEW_COUNT>> poses; // cuadros por acción y vista
    std::vector<RigFallback> fallbacks;
    std::vector<RigJoint> joints;
    std::vector<RigBone> bones; // el largo de cada hueso por vista
    std::map<std::string, CharacterMotion2D> motion; // movimiento de cada acción
    nlohmann::ordered_json tracks; // null si no tiene
    nlohmann::ordered_json postures;

    bool operator==(const RigDraft &) const = default;
    std::optional<std::size_t> SocketIndex(std::string_view socket) const;
    const RigFrames *Pose(std::string_view action, CharacterView view) const; // nullptr si esa vista no está autorada
    std::vector<std::string> Children(std::string_view socket) const; // en el orden de sockets
    bool Admits(const RigJoint &joint, std::string_view action) const; // la pista de la articulación hace esa acción
    const RigFallback *FallbackOf(std::string_view action, CharacterView view) const; // primera alternativa, o nullptr
  };

  // Lee un rig o un borrador y comprueba su forma.
  std::optional<RigDraft> ReadRig(const nlohmann::ordered_json &json, std::string &problem);
  nlohmann::ordered_json RigJson(const RigDraft &rig); // claves en orden fijo
  std::string RigBytes(const RigDraft &rig); // los mismos datos dan los mismos bytes

  // Plantilla de rig con templateId.
  std::optional<RigDraft> ReadTemplate(const nlohmann::ordered_json &json, std::string &problem); // su templateId queda en RigDraft::id
  nlohmann::ordered_json TemplateJson(const RigDraft &rig, std::string_view templateId, const std::vector<CharacterSource2D> &sources = {});
  std::string TemplateBytes(const RigDraft &rig, std::string_view templateId, const std::vector<CharacterSource2D> &sources = {});

  // Cuánto se dobla una articulación en un cuadro.
  std::optional<double> JointBend(const RigDraft &rig, const RigJoint &joint, const std::vector<CharacterPoint> &frame);

  // Cuadro con una articulación fuera de rango.
  struct RigViolation {
    std::string action;
    CharacterView view = CharacterView::S;
    std::size_t frame = 0;
    std::size_t joint = 0; // índice en RigDraft::joints
    std::optional<double> bend; // vacío si un hueso no tiene largo

    bool operator==(const RigViolation &) const = default;
  };
  std::vector<RigViolation> RigViolations(const RigDraft &rig); // por acción, vista, cuadro y articulación

  class RigDocument {
  private:
    struct Step {
      std::string label; // nombre visible del paso
      RigDraft state; // el estado que devuelve deshacerlo (o rehacerlo)
    };

    RigDraft state_;
    std::deque<Step> undo_; // del más antiguo al más reciente
    std::deque<Step> redo_;
    std::optional<Step> open_; // transacción abierta y su estado inicial
    bool openChanged_ = false;
    std::uint64_t revision_ = 0; // sube con cada cambio visible, también al deshacer

    explicit RigDocument(RigDraft state) : state_(std::move(state)) {}
    bool Action(std::string_view label, const std::function<bool(RigDraft &)> &change); // un paso, o parte de la transacción abierta
    bool KeepsTree(std::string &problem) const; // false si deriva de una plantilla

  public:
    // Rig nuevo con «root» en los pies.
    static std::optional<RigDocument> Create(std::string id, CharacterPoint canvas, CharacterPoint root, int directions, std::string projection,
                                             std::string &problem);
    // Rig leído con su forma comprobada.
    static std::optional<RigDocument> FromDraft(RigDraft draft, std::string &problem);
    // Rig derivado de una plantilla con su árbol fijo.
    static std::optional<RigDocument> Derive(const RigDraft &base, std::string id, std::string templateId, std::string &problem);

    const RigDraft &Rig() const { return state_; }
    std::uint64_t Revision() const { return revision_; }

    // Cambios del esqueleto, uno por paso.
    bool AddSocket(std::string id, std::string parent, std::string &problem); // en cada cuadro, unos píxeles por encima de su padre
    bool RenameSocket(std::string_view id, std::string to, std::string &problem);
    bool SetParent(std::string_view id, std::string parent, std::string &problem); // sin ciclos y con una sola raíz
    bool RemoveSocket(std::string_view id, std::string &problem); // sin hijos, con sus articulaciones

    // Capas y su orden por vista.
    bool AddLayer(std::string id, std::string &problem);
    bool RemoveLayer(std::string_view id); // sale también del orden de cada vista
    bool SetOrder(CharacterView view, std::optional<std::vector<std::string>> layers, std::string &problem);

    // Acciones, vistas autoradas, alternativas y poses.
    bool AddAction(std::string action, std::string clip, std::string &problem);
    bool RemoveAction(std::string_view action, std::string &problem); // con sus poses, nunca la única
    // Autora una vista copiando de otra o del reposo.
    bool AuthorView(std::string_view action, CharacterView view, int frames, std::optional<CharacterView> from, std::string &problem, bool mirrored = false);
    bool RemoveView(std::string_view action, CharacterView view);
    bool SetFallback(CharacterView view, CharacterView from, bool mirror, std::string &problem); // sustituye la de esa vista
    bool RemoveFallback(CharacterView view);
    // Mueve un socket sin salir del rango de sus articulaciones.
    bool MoveSocket(std::string_view action, CharacterView view, std::size_t frame, std::string_view socket, CharacterPoint to, bool children,
                    std::string *problem = nullptr);
    bool CopyFrame(std::string_view action, CharacterView view, std::size_t from, std::size_t to);

    // Articulaciones con su rango.
    bool AddJoint(std::string socket, std::string to, std::string &problem); // from es su padre
    bool RemoveJoint(std::size_t index);
    bool SetLimits(std::size_t index, CharacterView view, std::optional<std::array<double, 2>> limits, std::string &problem);

    // Entre Begin y End todo cuenta como un paso.
    void Begin(std::string label);
    void End();
    void Rollback(); // vuelve al estado del Begin sin dejar paso
    bool InTransaction() const { return open_.has_value(); }

    bool CanUndo() const { return !undo_.empty() || openChanged_; }
    bool CanRedo() const { return !redo_.empty() && !openChanged_; }
    bool Undo(); // cierra antes la transacción abierta
    bool Redo();
    std::string UndoLabel() const;
    std::string RedoLabel() const;
  };
} // namespace AeCharacterLab
