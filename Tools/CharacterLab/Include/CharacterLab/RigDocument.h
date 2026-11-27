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

// El rig en edición del panel Rig (Docs 04 §12, 5D.2): esqueleto, capas, poses por acción, vista y cuadro y límites (R46), con historial.
namespace AeCharacterLab {
  inline constexpr int MAX_RIG_CANVAS = 512; // lado máximo del lienzo de un rig creado en CharacterLab, como el de un dibujo
  inline constexpr std::size_t RIG_HISTORY_DEPTH = 128; // pasos que se pueden deshacer
  inline constexpr std::size_t MAX_RIG_SOCKETS = 64; // como el Character System
  inline constexpr std::size_t MAX_RIG_LAYERS = 64;
  inline constexpr int MAX_RIG_FRAMES = 256; // cuadros de un clip

  // Un socket del esqueleto: un hueso va de su padre a él.
  struct RigSocket {
    std::string id;
    std::string parent; // vacío en la raíz

    bool operator==(const RigSocket &) const = default;
  };

  // Alternativa de una vista sin pose propia: otra vista autorada, o su espejo (04 §4).
  struct RigFallback {
    CharacterView view = CharacterView::W;
    CharacterView from = CharacterView::E;
    bool mirror = true;
    std::vector<std::string> actions; // vacío: todas

    bool operator==(const RigFallback &) const = default;
  };

  // Una articulación con su rango por vista (R46): entre el hueso que llega desde su padre y el que sale hacia to.
  struct RigJoint {
    std::string socket;
    std::string from; // su padre
    std::string to; // el hijo hacia el que mide
    std::string track; // pista cuyas acciones la comprueban; vacío: todas
    std::array<std::optional<std::array<double, 2>>, CHARACTER_VIEW_COUNT> limits; // grados, mínimo y máximo

    bool operator==(const RigJoint &) const = default;
  };

  // El largo de un hueso, del padre de su socket a él, con su rango por vista (04 §18).
  struct RigBone {
    std::string socket; // el extremo del hueso
    std::string track; // pista cuyas acciones lo comprueban; vacío: todas
    std::array<std::optional<std::array<double, 2>>, CHARACTER_VIEW_COUNT> lengths; // píxeles, mínimo y máximo

    bool operator==(const RigBone &) const = default;
  };

  using RigFrames = std::vector<std::vector<CharacterPoint>>; // cuadro -> posición de cada socket, en el orden de sockets

  // El rig tal como se publica en rigs2d: los mismos campos que lee el Character System. Pistas y posturas pasan tal cual.
  struct RigDraft {
    std::string id;
    int revision = 1;
    std::string projection = "side-scroller";
    int scale = 1;
    CharacterPoint canvas{64, 64};
    CharacterPoint root{32, 63};
    int directions = 4;
    std::optional<double> hysteresis;
    std::string templateId; // plantilla de la que deriva; vacío si ninguna
    std::vector<RigSocket> sockets;
    std::vector<std::string> layers;
    std::array<std::optional<std::vector<std::string>>, CHARACTER_VIEW_COUNT> order; // de atrás adelante por vista
    std::map<std::string, std::string> actions; // acción -> clip
    std::map<std::string, std::array<RigFrames, CHARACTER_VIEW_COUNT>> poses; // acción y vista -> cuadros; vacío: sin pose
    std::vector<RigFallback> fallbacks;
    std::vector<RigJoint> joints;
    std::vector<RigBone> bones; // el largo de cada hueso por vista (04 §18)
    std::map<std::string, CharacterMotion2D> motion; // acción -> su avance por vista, sus apoyos y su silueta (04 §18)
    // Línea de tiempo (5E.2, 04 §13.1): solo en el borrador. Un clip nuevo o cambiado espera aquí a que se publique el rig, y de cada clip cuyos
    // cuadros cambian se anota de qué cuadro publicado sale cada uno, para que los dibujos de las piezas los sigan al publicar.
    std::map<std::string, CharacterClip2D> clips; // por clipId
    std::map<std::string, std::vector<int>> frameSources; // por clipId; sin entrada, los mismos cuadros
    // Pistas por pieza (04 §13.1): el dibujo que usa cada cuadro de un fragmento en una acción y una vista, cuando se elige en la línea de
    // tiempo. También es solo del borrador: se publica en la pieza, junto con el rig, para que sus uniones se validen con las poses nuevas.
    std::map<std::string, std::vector<std::string>> pieces; // PieceKey -> regionId de cada cuadro
    nlohmann::ordered_json tracks; // null si no tiene: el panel no edita pistas ni posturas
    nlohmann::ordered_json postures;

    bool operator==(const RigDraft &) const = default;
    std::optional<std::size_t> SocketIndex(std::string_view socket) const;
    const RigFrames *Pose(std::string_view action, CharacterView view) const; // nullptr si esa vista no está autorada
    std::vector<std::string> Children(std::string_view socket) const; // en el orden de sockets
    bool Admits(const RigJoint &joint, std::string_view action) const; // la pista de la articulación hace esa acción
    const RigFallback *FallbackOf(std::string_view action, CharacterView view) const; // la primera alternativa de esa vista para esa acción; nullptr si ninguna
  };

  // Lee un rig de rigs2d o un borrador de CharacterLab; vacío y la causa si su forma no vale. El Character System valida el resto.
  std::optional<RigDraft> ReadRig(const nlohmann::ordered_json &json, std::string &problem);
  nlohmann::ordered_json RigJson(const RigDraft &rig); // claves en orden fijo; lo que se publica en rigs2d, sin lo que solo es del borrador
  std::string RigBytes(const RigDraft &rig); // los mismos datos dan los mismos bytes
  std::string DraftBytes(const RigDraft &rig); // el borrador entero: el rig más sus clips en edición
  // Un clip como lo publica clips2d (5E.2), y su lectura con las mismas reglas de forma que el Character System.
  nlohmann::ordered_json ClipJson(const CharacterClip2D &clip);
  std::string ClipBytes(const CharacterClip2D &clip);
  std::optional<CharacterClip2D> ReadClip(const nlohmann::ordered_json &json, std::string &problem);
  bool ValidClip(const CharacterClip2D &clip, std::string &problem); // ID, de 1 a 256 cuadros, frecuencia mayor que 0 y marcas en sus cuadros
  nlohmann::ordered_json MotionJson(const CharacterMotion2D &motion); // el movimiento de una acción, como lo escriben el rig y la plantilla de clip
  // La clave de una pista de pieza en RigDraft::pieces: «pieza/fragmento/acción/VISTA».
  std::string PieceKey(std::string_view part, std::string_view fragment, std::string_view action, CharacterView view);

  // Una plantilla de rig (04 §12.2, 5D.4): un rig completo con templateId en vez de rigId y, si los declara, sus archivos de origen (R37).
  std::optional<RigDraft> ReadTemplate(const nlohmann::ordered_json &json, std::string &problem); // su templateId queda en RigDraft::id
  nlohmann::ordered_json TemplateJson(const RigDraft &rig, std::string_view templateId, const std::vector<CharacterSource2D> &sources = {});
  std::string TemplateBytes(const RigDraft &rig, std::string_view templateId, const std::vector<CharacterSource2D> &sources = {});

  // Cuánto se dobla una articulación en un cuadro (CharacterJointBend); vacío si falta un socket o un hueso no tiene largo.
  std::optional<double> JointBend(const RigDraft &rig, const RigJoint &joint, const std::vector<CharacterPoint> &frame);

  // Un cuadro donde una articulación sale de su rango o tiene un hueso sin largo, como lo diría la validación (R46).
  struct RigViolation {
    std::string action;
    CharacterView view = CharacterView::S;
    std::size_t frame = 0;
    std::size_t joint = 0; // índice en RigDraft::joints
    std::optional<double> bend; // vacío: un hueso sin largo

    bool operator==(const RigViolation &) const = default;
  };
  std::vector<RigViolation> RigViolations(const RigDraft &rig); // por acción, vista, cuadro y articulación

  class RigDocument {
  private:
    struct Step {
      std::string label; // nombre visible del paso: «Nuevo socket», «Mover socket»...
      RigDraft state; // el estado que devuelve deshacerlo (o rehacerlo)
    };

    RigDraft state_;
    std::deque<Step> undo_; // del más antiguo al más reciente
    std::deque<Step> redo_;
    std::optional<Step> open_; // transacción abierta: su nombre y el estado de partida
    bool openChanged_ = false;
    std::uint64_t revision_ = 0; // sube con cada cambio visible, también al deshacer

    explicit RigDocument(RigDraft state) : state_(std::move(state)) {}
    bool Action(std::string_view label, const std::function<bool(RigDraft &)> &change); // un paso, o parte de la transacción abierta
    bool KeepsTree(std::string &problem) const; // false y la causa si deriva de una plantilla: su árbol de sockets no se toca

  public:
    // Un rig nuevo con un socket «root» en los pies; vacío y la causa si el ID, el lienzo, la raíz o las direcciones no valen.
    static std::optional<RigDocument> Create(std::string id, CharacterPoint canvas, CharacterPoint root, int directions, std::string projection,
                                             std::string &problem);
    // Un rig leído (un borrador o uno publicado): comprueba su forma.
    static std::optional<RigDocument> FromDraft(RigDraft draft, std::string &problem);
    // Un rig nuevo que deriva de una plantilla (04 §12.2, 5D.4): nace con todo lo suyo. Sus poses, capas, acciones y rangos se editan; su
    // cabecera y su árbol de sockets son los de la plantilla, y las operaciones del esqueleto se niegan.
    static std::optional<RigDocument> Derive(const RigDraft &base, std::string id, std::string templateId, std::string &problem);

    const RigDraft &Rig() const { return state_; }
    std::uint64_t Revision() const { return revision_; }

    // Esqueleto: cada acción es un paso del historial; false si no cambió nada, con la causa si se negó.
    bool AddSocket(std::string id, std::string parent, std::string &problem); // en cada cuadro, unos píxeles por encima de su padre
    bool RenameSocket(std::string_view id, std::string to, std::string &problem);
    bool SetParent(std::string_view id, std::string parent, std::string &problem); // nunca un ciclo; la raíz es única
    bool RemoveSocket(std::string_view id, std::string &problem); // sin hijos; sus articulaciones se van con él

    // Capas y su orden por vista.
    bool AddLayer(std::string id, std::string &problem);
    bool RemoveLayer(std::string_view id); // sale también del orden de cada vista
    bool SetOrder(CharacterView view, std::optional<std::vector<std::string>> layers, std::string &problem);

    // Acciones, vistas autoradas, alternativas y poses.
    bool AddAction(std::string action, std::string clip, std::string &problem);
    bool RemoveAction(std::string_view action, std::string &problem); // con sus poses; nunca la única acción de una pista
    // Autora la vista de una acción con frames cuadros: copia de from si está autorada (reflejada sobre el lienzo con mirrored), si no de otra
    // vista o de la pose de reposo del esqueleto.
    bool AuthorView(std::string_view action, CharacterView view, int frames, std::optional<CharacterView> from, std::string &problem, bool mirrored = false);
    bool RemoveView(std::string_view action, CharacterView view);
    bool SetFallback(CharacterView view, CharacterView from, bool mirror, std::string &problem); // sustituye la de esa vista
    bool RemoveFallback(CharacterView view);
    // Mueve un socket en un cuadro, y sus descendientes con children. Se niega si deja una articulación fuera de su rango o empeora una que ya lo estaba.
    bool MoveSocket(std::string_view action, CharacterView view, std::size_t frame, std::string_view socket, CharacterPoint to, bool children,
                    std::string *problem = nullptr);
    bool CopyFrame(std::string_view action, CharacterView view, std::size_t from, std::size_t to);

    // Articulaciones con su rango (R46).
    bool AddJoint(std::string socket, std::string to, std::string &problem); // from es su padre
    bool RemoveJoint(std::size_t index);
    bool SetLimits(std::size_t index, CharacterView view, std::optional<std::array<double, 2>> limits, std::string &problem);

    // Línea de tiempo (5E.2, 04 §13.1). Un clip nuevo o cambiado vive en el borrador hasta publicar el rig; los que no cambian siguen en el catálogo.
    bool SetClip(CharacterClip2D clip, std::string &problem); // lo crea o lo cambia; las poses de las acciones del rig que lo usan pasan a tener sus cuadros
    // Duplica o quita un cuadro del clip en todas las acciones del rig que lo usan, con sus marcas y sus apoyos. clip es el vigente: el del
    // borrador o, si no ha cambiado, el del catálogo.
    bool InsertFrame(const CharacterClip2D &clip, std::size_t at, std::string &problem); // el nuevo va detrás de at, con su misma pose
    bool RemoveFrame(const CharacterClip2D &clip, std::size_t at, std::string &problem); // nunca el único
    // Copia la pose de un cuadro a otro, de la misma acción o de otra, y de la misma vista o de otra. Como el arrastre, se niega si deja una
    // articulación fuera de su rango en la vista de destino (R46).
    bool PasteFrame(std::string_view fromAction, CharacterView fromView, std::size_t fromFrame, std::string_view toAction, CharacterView toView, std::size_t toFrame,
                    std::string *problem = nullptr);
    // Pone la pose entera de un cuadro: la posición de cada socket, en su orden. Es lo que hace pegar, con una pose que viene de fuera.
    bool SetPose(std::string_view action, CharacterView view, std::size_t frame, const std::vector<CharacterPoint> &pose, std::string *problem = nullptr);
    // El dibujo de cada cuadro de un fragmento de una pieza en una acción y una vista dibujada; una lista vacía vuelve a lo publicado.
    bool SetPieceFrames(std::string_view part, std::string_view fragment, std::string_view action, CharacterView view, std::vector<std::string> regions,
                        std::string &problem);
    // El movimiento de una acción (04 §18): avance por vista dibujada, apoyos dentro de los cuadros de su clip y silueta. Vacío lo quita.
    bool SetMotion(std::string_view action, CharacterMotion2D motion, int frames, std::string &problem);
    // Mide los huesos: uno por socket con padre, con lo que mide en las poses de cada vista dibujada y un margen en píxeles.
    bool MeasureBones(double margin);
    bool ClearBones();
    void Published(); // el rig se publicó: sus clips ya están en el catálogo. No es un paso del historial

    // Transacción: lo que pase entre Begin y End es un solo paso, como arrastrar un socket.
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
