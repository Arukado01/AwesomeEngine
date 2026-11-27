#include "Mannequins/Mannequins.h"

#include "CharacterLab/Bitmap.h"
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/Raster.h"
#include "CharacterLab/Review.h"
#include "CharacterLab/RigDocument.h"
#include "CharacterLab/Workbench.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Cli.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Templates.h"
#include "ProjectGenerator/Text.h"
#include "Utils/Sha256.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <optional>
#include <sstream>
#include <system_error>
#include <utility>

namespace AeMannequins {
  namespace {
    namespace fs = std::filesystem;
    using namespace AeCharacterLab;
    using OrderedJson = nlohmann::ordered_json;

    // -------------------------------------------------------------------------------------------------------------------------------------
    // El esqueleto, común a los dos maniquíes: un tronco con cuello y cabeza, dos brazos con codo y dos piernas con rodilla.

    enum Socket : std::size_t {
      ROOT,
      PELVIS,
      NECK,
      HEAD,
      SHOULDER_LEFT,
      ELBOW_LEFT,
      HAND_LEFT,
      SHOULDER_RIGHT,
      ELBOW_RIGHT,
      HAND_RIGHT,
      HIP_LEFT,
      KNEE_LEFT,
      FOOT_LEFT,
      HIP_RIGHT,
      KNEE_RIGHT,
      FOOT_RIGHT,
      SOCKET_COUNT
    };
    constexpr std::array<const char *, SOCKET_COUNT> SOCKETS = {"root",       "pelvis",         "neck",        "head",       "shoulder.left", "elbow.left",
                                                                "hand.left",  "shoulder.right", "elbow.right", "hand.right", "hip.left",      "knee.left",
                                                                "foot.left",  "hip.right",      "knee.right",  "foot.right"};
    constexpr std::array<const char *, SOCKET_COUNT> PARENTS = {"",           "root",           "pelvis",         "neck",        "neck",     "shoulder.left",
                                                                "elbow.left", "neck",           "shoulder.right", "elbow.right", "pelvis",   "hip.left",
                                                                "knee.left",  "pelvis",         "hip.right",      "knee.right"};
    constexpr std::array<const char *, 6> LAYERS = {"arm.left", "leg.left", "leg.right", "torso", "head", "arm.right"};

    // Sus medidas, en unidades del suelo, que de lado son píxeles: 40 de alto, con la cabeza de 9 de diámetro.
    constexpr int THIGH = 8;
    constexpr int SHIN = 7;
    constexpr int UPPER_ARM = 7;
    constexpr int FOREARM = 7;
    constexpr int HIP_SIDE = 3; // lo que se separa cada cadera del centro
    constexpr int SHOULDER_SIDE = 6;
    constexpr int SHOULDER_DROP = 2; // lo que bajan los hombros desde el cuello
    constexpr int ANKLE = 2; // altura del tobillo con el pie apoyado: su zapato llega al suelo

    // Cuánto se doblan rodillas y codos en las vistas que enseñan un costado (R46): la rodilla hacia atrás y el codo hacia delante, con un
    // margen para los escorzos. Mirando a la derecha, positivo gira como las agujas del reloj.
    constexpr std::array<double, 2> KNEE_RANGE = {-30.0, 170.0};
    constexpr std::array<double, 2> ELBOW_RANGE = {-170.0, 30.0};

    // Un punto en el plano que corta al personaje de la cabeza a los pies, de frente a espalda: hacia delante y hacia arriba.
    struct Sagittal {
      int forward = 0;
      int up = 0;
    };

    // Lo que se decide de un cuadro: el tronco, y dónde van las manos y los tobillos. Codos y rodillas salen de ahí.
    struct Key {
      Sagittal pelvis;
      Sagittal neck;
      Sagittal head; // el centro de la cabeza
      std::array<Sagittal, 2> hand; // izquierda y derecha
      std::array<Sagittal, 2> foot;
    };

    Key Make(int pelvisForward, int pelvisUp, int neckForward, int neckUp, int headForward, int headUp, int leftHandForward, int leftHandUp, int rightHandForward,
             int rightHandUp, int leftFootForward, int leftFootUp, int rightFootForward, int rightFootUp) {
      Key key;
      key.pelvis.forward = pelvisForward;
      key.pelvis.up = pelvisUp;
      key.neck.forward = neckForward;
      key.neck.up = neckUp;
      key.head.forward = headForward;
      key.head.up = headUp;
      key.hand[0].forward = leftHandForward;
      key.hand[0].up = leftHandUp;
      key.hand[1].forward = rightHandForward;
      key.hand[1].up = rightHandUp;
      key.foot[0].forward = leftFootForward;
      key.foot[0].up = leftFootUp;
      key.foot[1].forward = rightFootForward;
      key.foot[1].up = rightFootUp;
      return key;
    }

    // El cuadro de una acción. Al andar y al correr, el pie apoyado retrocede lo que avanza el cuerpo y el otro vuela; los brazos van al revés
    // que las piernas.
    Key KeyOf(const std::string &action, int frame) {
      const std::size_t f = static_cast<std::size_t>(frame);
      if (action == "walk") {
        static constexpr std::array<std::array<int, 2>, 8> FOOT = {{{6, 2}, {2, 2}, {-2, 2}, {-6, 2}, {-7, 4}, {-2, 5}, {3, 4}, {7, 3}}};
        static constexpr std::array<int, 8> BOB = {16, 16, 17, 16, 16, 16, 17, 16};
        static constexpr std::array<int, 8> SWING = {5, 3, 0, -3, -4, -2, 1, 4}; // la mano, según la fase del pie contrario
        static constexpr std::array<int, 8> LIFT = {1, 0, 0, 0, 1, 0, 0, 0};
        const std::size_t left = f;
        const std::size_t right = (f + 4) % 8;
        const int pelvis = BOB[f];
        return Make(0, pelvis, 1, pelvis + 13, 1, pelvis + 18, 1 + SWING[right], pelvis - 2 + LIFT[right], 1 + SWING[left], pelvis - 2 + LIFT[left], FOOT[left][0],
                    FOOT[left][1], FOOT[right][0], FOOT[right][1]);
      }
      if (action == "run") {
        static constexpr std::array<std::array<int, 2>, 8> FOOT = {{{4, 2}, {-4, 2}, {-10, 5}, {-9, 10}, {-3, 10}, {4, 9}, {9, 6}, {6, 4}}};
        static constexpr std::array<int, 8> BOB = {16, 15, 16, 17, 16, 15, 16, 17};
        static constexpr std::array<std::array<int, 2>, 8> HAND = {{{6, -3}, {3, -6}, {-2, -7}, {-5, -5}, {-5, -4}, {-2, -7}, {3, -6}, {6, -4}}}; // desde el hombro
        const std::size_t left = f;
        const std::size_t right = (f + 4) % 8;
        const int pelvis = BOB[f];
        const int shoulder = pelvis + 12 - SHOULDER_DROP;
        return Make(0, pelvis, 3, pelvis + 12, 5, pelvis + 17, 3 + HAND[right][0], shoulder + HAND[right][1], 3 + HAND[left][0], shoulder + HAND[left][1], FOOT[left][0],
                    FOOT[left][1], FOOT[right][0], FOOT[right][1]);
      }
      if (action == "jump.rise") {
        return Make(0, 18, 1, 31, 2, 36, 5, 36, 6, 34, -2, 4, 1, 3);
      }
      if (action == "jump.top") {
        return Make(0, 18, 1, 31, 2, 36, 6, 25, 5, 24, 2, 9, -2, 8);
      }
      if (action == "jump.fall") {
        return Make(0, 18, 0, 31, 0, 36, -3, 35, 4, 34, 3, 4, -2, 5);
      }
      if (action == "land") {
        return frame == 0 ? Make(-1, 11, 4, 22, 6, 27, 7, 14, 6, 13, 0, 2, 0, 2) : Make(0, 14, 2, 27, 3, 32, 4, 13, 4, 13, 0, 2, 0, 2);
      }
      if (action == "crouch") {
        static constexpr std::array<std::array<int, 8>, 6> BODY = {{{0, 17, 0, 30, 0, 35, 1, 15},
                                                                    {-1, 15, 1, 28, 2, 33, 2, 14},
                                                                    {-1, 13, 2, 26, 3, 31, 4, 13},
                                                                    {-2, 11, 3, 23, 5, 28, 6, 11},
                                                                    {-2, 9, 3, 21, 5, 26, 6, 10},
                                                                    {-2, 10, 3, 22, 5, 27, 6, 11}}};
        const std::array<int, 8> &body = BODY[f];
        return Make(body[0], body[1], body[2], body[3], body[4], body[5], body[6], body[7], body[6], body[7], 0, 2, 0, 2);
      }
      if (action == "hit") {
        static constexpr std::array<std::array<int, 10>, 3> BODY = {{{-1, 17, -3, 30, -5, 34, 3, 20, 4, 19}, {-2, 16, -5, 29, -8, 33, 1, 22, 2, 21}, {-1, 17, -2, 30, -3, 35, 1, 17, 2, 16}}};
        const std::array<int, 10> &body = BODY[f];
        return Make(body[0], body[1], body[2], body[3], body[4], body[5], body[6], body[7], body[8], body[9], 0, 2, 0, 2);
      }
      if (action == "death") {
        // Retrocede del golpe, cae de rodillas y se dobla hacia delante hasta quedar recogido en el suelo.
        static constexpr std::array<std::array<int, 14>, 9> BODY = {{{-1, 17, -3, 30, -5, 34, 2, 20, 3, 19, 0, 2, 0, 2},
                                                                     {-3, 16, -5, 29, -7, 33, -1, 19, 0, 18, -4, 2, -1, 2},
                                                                     {-5, 13, -5, 26, -5, 31, -3, 15, -2, 14, -6, 2, -5, 2},
                                                                     {-5, 9, -3, 22, -2, 27, -1, 11, 0, 10, -6, 2, -6, 2},
                                                                     {-5, 6, -1, 18, 1, 23, 2, 8, 3, 7, -6, 2, -6, 2},
                                                                     {-5, 6, 4, 15, 8, 18, 6, 5, 7, 4, -6, 2, -6, 2},
                                                                     {-5, 6, 6, 11, 11, 10, 9, 3, 10, 3, -6, 2, -6, 2},
                                                                     {-5, 6, 7, 9, 12, 7, 10, 2, 11, 2, -6, 2, -6, 2},
                                                                     {-5, 5, 7, 8, 12, 6, 10, 2, 11, 2, -6, 2, -6, 2}}};
        const std::array<int, 14> &body = BODY[f];
        return Make(body[0], body[1], body[2], body[3], body[4], body[5], body[6], body[7], body[8], body[9], body[10], body[11], body[12], body[13]);
      }
      // Reposo: de pie, y el pecho sube un píxel al respirar.
      static constexpr std::array<int, 7> BREATH = {0, 0, 1, 1, 1, 0, 0};
      const int breath = BREATH[f % BREATH.size()];
      return Make(0, 17, 0, 30 + breath, 0, 35 + breath, 1, 15 + breath, 1, 15 + breath, 0, 2, 0, 2);
    }

    // Dónde va la articulación de dos huesos de largo fijo, entre su origen y su extremo: el punto entero que mejor guarda los dos largos, del
    // lado hacia el que se dobla (la rodilla hacia delante de la pierna; el codo hacia atrás del brazo) y nunca por debajo del suelo. Con
    // enteros, da lo mismo en cualquier equipo.
    Sagittal Bend(Sagittal from, Sagittal to, int first, int second, int side, int floor) {
      Sagittal best = from;
      int bestCost = -1;
      for (int up = std::min(from.up, to.up) - 10; up <= std::max(from.up, to.up) + 10; ++up) {
        if (up < floor) {
          continue;
        }
        for (int forward = std::min(from.forward, to.forward) - 10; forward <= std::max(from.forward, to.forward) + 10; ++forward) {
          const int turn = (to.forward - from.forward) * (up - from.up) - (to.up - from.up) * (forward - from.forward);
          if (turn * side < 0) {
            continue;
          }
          const int inner = (forward - from.forward) * (forward - from.forward) + (up - from.up) * (up - from.up);
          const int outer = (to.forward - forward) * (to.forward - forward) + (to.up - up) * (to.up - up);
          const int cost = std::abs(inner - first * first) + std::abs(outer - second * second);
          if (bestCost < 0 || cost < bestCost) {
            best.forward = forward;
            best.up = up;
            bestCost = cost;
          }
        }
      }
      return best;
    }

    // Un punto del cuerpo visto desde él: hacia delante, hacia su izquierda y hacia arriba.
    struct Local {
      int forward = 0;
      int left = 0;
      int up = 0;
    };

    Local Placed(Sagittal point, int left) {
      Local local;
      local.forward = point.forward;
      local.left = left;
      local.up = point.up;
      return local;
    }

    std::array<Local, SOCKET_COUNT> LocalPose(const std::string &action, int frame) {
      const Key key = KeyOf(action, frame);
      std::array<Local, SOCKET_COUNT> pose{};
      pose[PELVIS] = Placed(key.pelvis, 0);
      pose[NECK] = Placed(key.neck, 0);
      pose[HEAD] = Placed(key.head, 0);
      for (std::size_t side = 0; side < 2; ++side) {
        const int sign = side == 0 ? 1 : -1;
        Sagittal shoulder = key.neck;
        shoulder.up -= SHOULDER_DROP;
        const Sagittal elbow = Bend(shoulder, key.hand[side], UPPER_ARM, FOREARM, -1, 1);
        const Sagittal knee = Bend(key.pelvis, key.foot[side], THIGH, SHIN, 1, ANKLE);
        pose[side == 0 ? SHOULDER_LEFT : SHOULDER_RIGHT] = Placed(shoulder, sign * SHOULDER_SIDE);
        pose[side == 0 ? ELBOW_LEFT : ELBOW_RIGHT] = Placed(elbow, sign * SHOULDER_SIDE);
        pose[side == 0 ? HAND_LEFT : HAND_RIGHT] = Placed(key.hand[side], sign * SHOULDER_SIDE);
        pose[side == 0 ? HIP_LEFT : HIP_RIGHT] = Placed(key.pelvis, sign * HIP_SIDE);
        pose[side == 0 ? KNEE_LEFT : KNEE_RIGHT] = Placed(knee, sign * HIP_SIDE);
        pose[side == 0 ? FOOT_LEFT : FOOT_RIGHT] = Placed(key.foot[side], sign * HIP_SIDE);
      }
      return pose;
    }

    // -------------------------------------------------------------------------------------------------------------------------------------
    // La proyección. De lado, hacia delante es a la derecha. En vista elevada, el suelo se ve aplastado a la mitad en vertical: lo que se
    // avanza en pantalla por cada cuatro unidades hacia delante es un número entero en cada vista, para que un pie apoyado caiga siempre en
    // un píxel exacto.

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
    CharacterView LeftOf(CharacterView view) { return static_cast<CharacterView>((static_cast<std::size_t>(view) + 6) % CHARACTER_VIEW_COUNT); }

    // Un cuarto, redondeado al entero más cercano y con la mitad hacia arriba, también en los negativos.
    int Quarter(int value) {
      const int shifted = value + 2;
      return shifted >= 0 ? shifted / 4 : -((-shifted + 3) / 4);
    }

    CharacterPoint Project(const Kind &kind, CharacterView view, Local point) {
      if (kind.lateral) {
        return {kind.root.x + point.forward, kind.root.y - point.up};
      }
      const CharacterPoint ahead = Step(view);
      const CharacterPoint aside = Step(LeftOf(view));
      return {kind.root.x + Quarter(point.forward * ahead.x + point.left * aside.x), kind.root.y + Quarter(point.forward * ahead.y + point.left * aside.y) - point.up};
    }

    std::vector<CharacterPoint> PoseOf(const Kind &kind, const std::string &action, CharacterView view, int frame) {
      std::vector<CharacterPoint> pose;
      for (const Local &point : LocalPose(action, frame)) {
        pose.push_back(Project(kind, view, point));
      }
      return pose;
    }

    // El personaje enseña un costado: su lado izquierdo queda detrás.
    bool Sideways(const Kind &kind, CharacterView view) { return kind.lateral || view == CharacterView::E || view == CharacterView::NE || view == CharacterView::SE; }

    std::vector<std::string> OrderOf(const Kind &kind, CharacterView view) {
      if (Sideways(kind, view)) {
        return {"arm.left", "leg.left", "leg.right", "torso", "head", "arm.right"};
      }
      if (view == CharacterView::N) {
        return {"arm.left", "arm.right", "leg.left", "leg.right", "torso", "head"}; // de espaldas, los brazos que avanzan quedan tras el tronco
      }
      return {"leg.left", "leg.right", "torso", "arm.left", "arm.right", "head"};
    }

    // -------------------------------------------------------------------------------------------------------------------------------------
    // Las piezas. Cada fragmento es un hueso, del socket donde va su pivote al socket que debe tocar su extremo, con un dibujo por ángulo.

    enum class Shape { Limb, Shin, Torso, Head };

    struct Piece {
      std::string part;
      std::string fragment;
      std::string layer;
      Socket socket = ROOT;
      Socket end = ROOT;
      Shape shape = Shape::Limb;
      bool left = false;
    };

    std::vector<Piece> Pieces(const Kind &kind) {
      std::vector<Piece> pieces;
      const auto add = [&pieces](std::string part, std::string fragment, const char *layer, Socket socket, Socket end, Shape shape, bool left) {
        Piece piece;
        piece.part = std::move(part);
        piece.fragment = std::move(fragment);
        piece.layer = layer;
        piece.socket = socket;
        piece.end = end;
        piece.shape = shape;
        piece.left = left;
        pieces.push_back(std::move(piece));
      };
      if (kind.lateral) {
        // Seis piezas: cabeza, torso y cada brazo y cada pierna por separado.
        add("side.arm.left", "upper", "arm.left", SHOULDER_LEFT, ELBOW_LEFT, Shape::Limb, true);
        add("side.arm.left", "fore", "arm.left", ELBOW_LEFT, HAND_LEFT, Shape::Limb, true);
        add("side.leg.left", "thigh", "leg.left", HIP_LEFT, KNEE_LEFT, Shape::Limb, true);
        add("side.leg.left", "shin", "leg.left", KNEE_LEFT, FOOT_LEFT, Shape::Shin, true);
        add("side.leg.right", "thigh", "leg.right", HIP_RIGHT, KNEE_RIGHT, Shape::Limb, false);
        add("side.leg.right", "shin", "leg.right", KNEE_RIGHT, FOOT_RIGHT, Shape::Shin, false);
        add("side.torso", "torso", "torso", PELVIS, NECK, Shape::Torso, false);
        add("side.head", "head", "head", NECK, HEAD, Shape::Head, false);
        add("side.arm.right", "upper", "arm.right", SHOULDER_RIGHT, ELBOW_RIGHT, Shape::Limb, false);
        add("side.arm.right", "fore", "arm.right", ELBOW_RIGHT, HAND_RIGHT, Shape::Limb, false);
        return pieces;
      }
      // Dos mitades (04 §17): las piernas, y el torso con la cabeza y los brazos.
      add("iso.legs", "thigh.left", "leg.left", HIP_LEFT, KNEE_LEFT, Shape::Limb, true);
      add("iso.legs", "shin.left", "leg.left", KNEE_LEFT, FOOT_LEFT, Shape::Shin, true);
      add("iso.legs", "thigh.right", "leg.right", HIP_RIGHT, KNEE_RIGHT, Shape::Limb, false);
      add("iso.legs", "shin.right", "leg.right", KNEE_RIGHT, FOOT_RIGHT, Shape::Shin, false);
      add("iso.torso", "upper.left", "arm.left", SHOULDER_LEFT, ELBOW_LEFT, Shape::Limb, true);
      add("iso.torso", "fore.left", "arm.left", ELBOW_LEFT, HAND_LEFT, Shape::Limb, true);
      add("iso.torso", "torso", "torso", PELVIS, NECK, Shape::Torso, false);
      add("iso.torso", "head", "head", NECK, HEAD, Shape::Head, false);
      add("iso.torso", "upper.right", "arm.right", SHOULDER_RIGHT, ELBOW_RIGHT, Shape::Limb, false);
      add("iso.torso", "fore.right", "arm.right", ELBOW_RIGHT, HAND_RIGHT, Shape::Limb, false);
      return pieces;
    }

    // El slot de cada pieza: su nombre sin el prefijo del maniquí.
    std::string SlotOf(const Kind &kind, const std::string &part) { return part.substr(kind.name.size() + 1); }

    CharacterPoint Reach(const Piece &piece, const std::vector<CharacterPoint> &pose) { return {pose[piece.end].x - pose[piece.socket].x, pose[piece.end].y - pose[piece.socket].y}; }

    std::string ViewText(CharacterView view) { return std::string(CharacterViewName(view)); }

    // El dibujo de un hueso que va de su pivote a (x, y) en una vista: «thigh.e.3.m7».
    std::string DrawingId(const Piece &piece, CharacterView view, CharacterPoint reach) {
      const auto number = [](int value) { return (value < 0 ? "m" : "") + std::to_string(std::abs(value)); };
      return piece.fragment + "." + AeProject::Text::Lower(ViewText(view)) + "." + number(reach.x) + "." + number(reach.y);
    }

    std::vector<std::string> DrawingsOf(const Kind &kind, const Piece &piece, const ActionSpec &action, CharacterView view) {
      std::vector<std::string> drawings;
      for (int frame = 0; frame < action.frames; ++frame) {
        drawings.push_back(DrawingId(piece, view, Reach(piece, PoseOf(kind, action.id, view, frame))));
      }
      return drawings;
    }

    // -------------------------------------------------------------------------------------------------------------------------------------
    // El dibujo: formas del editor (líneas, elipses y rectángulos) con su relleno, un contorno de un píxel y pocas marcas. Los colores son
    // los del maniquí: gris claro, gris para el lado que queda detrás, contorno oscuro, visor azulado y naranja en las articulaciones.

    constexpr Rgba FILL{214, 218, 226, 255};
    constexpr Rgba SHADE{160, 166, 180, 255};
    constexpr Rgba LINE{42, 46, 58, 255};
    constexpr Rgba ACCENT{236, 132, 44, 255};
    constexpr Rgba VISOR{58, 70, 98, 255};

    using Pixels = std::map<Point, Rgba>; // en las coordenadas del pivote, que es el (0, 0)

    std::vector<Point> Disc(Point center, int diameter) {
      const int reach = (diameter - 1) / 2;
      return EllipsePoints(Point{center.x - reach, center.y - reach}, Point{center.x + reach, center.y + reach}, true);
    }

    // Una línea gruesa de punta redonda: un disco en cada punto de la línea.
    std::vector<Point> Capsule(Point from, Point to, int diameter) {
      std::vector<Point> points;
      for (const Point &step : LinePoints(from, to)) {
        const std::vector<Point> disc = Disc(step, diameter);
        points.insert(points.end(), disc.begin(), disc.end());
      }
      return Unique(std::move(points));
    }

    void Paint(Pixels &pixels, const std::vector<Point> &points, Rgba color) {
      for (const Point &point : points) {
        pixels[point] = color;
      }
    }

    // Cambia el color de lo que ya está pintado: una marca nunca se sale de su forma.
    void Mark(Pixels &pixels, const std::vector<Point> &points, Rgba color) {
      for (const Point &point : points) {
        if (const auto found = pixels.find(point); found != pixels.end()) {
          found->second = color;
        }
      }
    }

    // El contorno: cada píxel vacío que toca al relleno por un lado.
    void Outline(Pixels &pixels) {
      std::vector<Point> edge;
      for (const auto &[point, color] : pixels) {
        for (const Point &side : {Point{point.x - 1, point.y}, Point{point.x + 1, point.y}, Point{point.x, point.y - 1}, Point{point.x, point.y + 1}}) {
          if (!pixels.contains(side)) {
            edge.push_back(side);
          }
        }
      }
      Paint(pixels, edge, LINE);
    }

    // El zapato: un rectángulo corto desde el tobillo hacia donde mira el personaje.
    std::vector<Point> Shoe(const Kind &kind, CharacterView view, Point ankle) {
      if (kind.lateral || view == CharacterView::E) {
        return RectanglePoints(Point{ankle.x + 1, ankle.y}, Point{ankle.x + 3, ankle.y + 1}, true);
      }
      if (view == CharacterView::NE) {
        return RectanglePoints(Point{ankle.x + 1, ankle.y - 1}, Point{ankle.x + 2, ankle.y}, true);
      }
      if (view == CharacterView::SE) {
        return RectanglePoints(Point{ankle.x + 1, ankle.y}, Point{ankle.x + 2, ankle.y + 1}, true);
      }
      if (view == CharacterView::S) {
        return RectanglePoints(Point{ankle.x - 1, ankle.y + 1}, Point{ankle.x + 1, ankle.y + 2}, true);
      }
      return RectanglePoints(Point{ankle.x - 1, ankle.y - 1}, Point{ankle.x + 1, ankle.y}, true);
    }

    Pixels Draw(const Kind &kind, const Piece &piece, CharacterView view, CharacterPoint reach) {
      const Point origin{0, 0};
      const Point end{reach.x, reach.y};
      const Rgba body = piece.left && Sideways(kind, view) ? SHADE : FILL;
      Pixels pixels;
      switch (piece.shape) {
        case Shape::Limb:
        case Shape::Shin:
          // Un tubo del pivote al extremo, con su articulación marcada en el pivote.
          Paint(pixels, Capsule(origin, end, 3), body);
          if (piece.shape == Shape::Shin) {
            Paint(pixels, Shoe(kind, view, end), body);
          }
          Mark(pixels, {origin}, ACCENT);
          break;
        case Shape::Torso: {
          // Una cápsula de la pelvis al cuello, más ancha de frente que de lado, con una marca en el pecho que dice hacia dónde mira.
          const int diameter = view == CharacterView::N || view == CharacterView::S ? 9 : 7;
          const std::vector<Point> spine = LinePoints(origin, end);
          const std::size_t last = spine.size() - 1;
          const std::size_t inset = std::min(static_cast<std::size_t>((diameter - 1) / 2 - 1), last / 2);
          Paint(pixels, Capsule(spine[inset], spine[last - inset], diameter), FILL);
          const Point chest = spine[last * 2 / 3];
          if (kind.lateral || view == CharacterView::E) {
            Mark(pixels, RectanglePoints(Point{chest.x + 2, chest.y}, Point{chest.x + 3, chest.y + 1}, true), ACCENT);
          } else if (view == CharacterView::SE) {
            Mark(pixels, RectanglePoints(Point{chest.x + 1, chest.y}, Point{chest.x + 2, chest.y + 1}, true), ACCENT);
          } else if (view == CharacterView::S) {
            Mark(pixels, RectanglePoints(Point{chest.x - 1, chest.y}, Point{chest.x + 1, chest.y + 1}, true), ACCENT);
          } else if (view == CharacterView::N) {
            Mark(pixels, LinePoints(spine[last / 3], spine[last * 2 / 3]), SHADE); // de espaldas, la columna
          }
          break;
        }
        case Shape::Head: {
          // Un disco con el centro en su extremo, y un visor del lado hacia el que mira; de espaldas no se ve.
          Paint(pixels, Disc(end, 9), FILL);
          int from = 0;
          int to = -1;
          if (kind.lateral || view == CharacterView::E) {
            from = 1;
            to = 4;
          } else if (view == CharacterView::SE) {
            from = -1;
            to = 4;
          } else if (view == CharacterView::S) {
            from = -3;
            to = 3;
          } else if (view == CharacterView::NE) {
            from = 3;
            to = 4;
          }
          if (from <= to) {
            Mark(pixels, RectanglePoints(Point{end.x + from, end.y - 1}, Point{end.x + to, end.y}, true), VISOR);
          }
          break;
        }
      }
      Outline(pixels);
      return pixels;
    }

    // Un dibujo de un fragmento, recortado a lo que pinta: su esquina, su tamaño y dónde cae en la página.
    struct Region {
      std::string fragment;
      CharacterPoint reach;
      Pixels pixels;
      CharacterPoint low; // la esquina de lo pintado, desde el pivote
      CharacterPoint size;
      CharacterPoint place; // su esquina en la página
    };

    Region Cut(const Kind &kind, const Piece &piece, CharacterView view, CharacterPoint reach) {
      Region region;
      region.fragment = piece.fragment;
      region.reach = reach;
      region.pixels = Draw(kind, piece, view, reach);
      int right = 0;
      int bottom = 0;
      bool any = false;
      for (const auto &[point, color] : region.pixels) {
        region.low.x = any ? std::min(region.low.x, point.x) : point.x;
        region.low.y = any ? std::min(region.low.y, point.y) : point.y;
        right = any ? std::max(right, point.x) : point.x;
        bottom = any ? std::max(bottom, point.y) : point.y;
        any = true;
      }
      region.size = {right - region.low.x + 1, bottom - region.low.y + 1};
      return region;
    }

    // Todos los dibujos de un maniquí: de cada pieza, los de cada fragmento en cada ángulo que usan sus acciones, ya colocados en su página.
    struct Sheet {
      std::map<std::string, std::map<std::string, Region>> parts; // pieza -> dibujo -> región
      Bitmap page;
    };

    Sheet Drawn(const Kind &kind, int width, std::string &problem) {
      Sheet sheet;
      const std::vector<Piece> pieces = Pieces(kind);
      for (const Piece &piece : pieces) {
        for (const ActionSpec &action : Actions()) {
          for (const CharacterView view : kind.drawn) {
            for (int frame = 0; frame < action.frames; ++frame) {
              const std::vector<CharacterPoint> pose = PoseOf(kind, action.id, view, frame);
              const CharacterPoint reach = Reach(piece, pose);
              const std::string id = DrawingId(piece, view, reach);
              std::map<std::string, Region> &regions = sheet.parts[piece.part];
              if (!regions.contains(id)) {
                regions.emplace(id, Cut(kind, piece, view, reach));
              }
              // Cada dibujo, puesto en su socket, cabe en el lienzo.
              const Region &region = regions.at(id);
              const int left = pose[piece.socket].x + region.low.x;
              const int top = pose[piece.socket].y + region.low.y;
              if (left < 0 || top < 0 || left + region.size.x > kind.canvas.x || top + region.size.y > kind.canvas.y) {
                problem = "the drawing '" + id + "' of the " + kind.name + " mannequin leaves its canvas in the action '" + action.id + "', view " + ViewText(view) + ", frame " +
                          std::to_string(frame);
                return sheet;
              }
            }
          }
        }
      }
      // Por estantes, de izquierda a derecha, con un píxel de separación.
      int cursorX = 0;
      int cursorY = 0;
      int shelf = 0;
      for (auto &[part, regions] : sheet.parts) {
        for (auto &[id, region] : regions) {
          if (cursorX + region.size.x > width) {
            cursorX = 0;
            cursorY += shelf + 1;
            shelf = 0;
          }
          region.place = {cursorX, cursorY};
          cursorX += region.size.x + 1;
          shelf = std::max(shelf, region.size.y);
        }
      }
      sheet.page = Bitmap(width, cursorY + shelf);
      for (const auto &[part, regions] : sheet.parts) {
        for (const auto &[id, region] : regions) {
          for (const auto &[point, color] : region.pixels) {
            sheet.page.Set(region.place.x + point.x - region.low.x, region.place.y + point.y - region.low.y, color);
          }
        }
      }
      return sheet;
    }

    // Cuánto cambian el ancho y el alto de lo dibujado a lo largo de una acción, en la vista en que más cambian (04 §18).
    std::array<int, 2> Variation(const Kind &kind, const Sheet &sheet, const ActionSpec &action) {
      std::array<int, 2> most = {0, 0};
      const std::vector<Piece> pieces = Pieces(kind);
      for (const CharacterView view : kind.drawn) {
        std::array<int, 2> low = {0, 0};
        std::array<int, 2> high = {0, 0};
        for (int frame = 0; frame < action.frames; ++frame) {
          const std::vector<CharacterPoint> pose = PoseOf(kind, action.id, view, frame);
          int left = 0;
          int top = 0;
          int right = 0;
          int bottom = 0;
          bool any = false;
          for (const Piece &piece : pieces) {
            const Region &region = sheet.parts.at(piece.part).at(DrawingId(piece, view, Reach(piece, pose)));
            const int x = pose[piece.socket].x + region.low.x;
            const int y = pose[piece.socket].y + region.low.y;
            left = any ? std::min(left, x) : x;
            top = any ? std::min(top, y) : y;
            right = any ? std::max(right, x + region.size.x) : x + region.size.x;
            bottom = any ? std::max(bottom, y + region.size.y) : y + region.size.y;
            any = true;
          }
          const std::array<int, 2> size = {right - left, bottom - top};
          for (std::size_t axis = 0; axis < 2; ++axis) {
            low[axis] = frame == 0 ? size[axis] : std::min(low[axis], size[axis]);
            high[axis] = frame == 0 ? size[axis] : std::max(high[axis], size[axis]);
          }
        }
        most[0] = std::max(most[0], high[0] - low[0]);
        most[1] = std::max(most[1], high[1] - low[1]);
      }
      return most;
    }

    // -------------------------------------------------------------------------------------------------------------------------------------
    // El movimiento de cada acción (04 §18): qué pies apoyan y en qué cuadros, cuánto avanza y cuánto puede cambiar su silueta.

    CharacterSupport2D Support(const char *socket, int from, int to) {
      CharacterSupport2D support;
      support.socket = socket;
      support.from = from;
      support.to = to;
      return support;
    }

    CharacterMotion2D MotionOf(const Kind &kind, const ActionSpec &action) {
      CharacterMotion2D motion;
      if (action.stride != 0) {
        // Avanza lo que retrocede el pie apoyado. Al andar cada pie apoya medio ciclo; al correr, dos cuadros, y entre uno y otro vuela.
        const int planted = action.id == "walk" ? 4 : 2;
        for (const CharacterView view : kind.drawn) {
          const CharacterPoint step = kind.lateral ? CharacterPoint{4, 0} : Step(view);
          motion.advance[static_cast<std::size_t>(view)] = std::array<double, 2>{action.stride * action.frames * step.x / 4.0, action.stride * action.frames * step.y / 4.0};
        }
        motion.support.push_back(Support("foot.left", 0, planted - 1));
        motion.support.push_back(Support("foot.right", action.frames / 2, action.frames / 2 + planted - 1));
        // Lo que cambia la silueta con la zancada y el braceo, con un píxel de margen; en vista elevada, las piernas también suben y bajan.
        const double height = action.id == "walk" ? (kind.lateral ? 2.0 : 5.0) : (kind.lateral ? 4.0 : 6.0);
        motion.silhouette = std::array<double, 2>{10.0, height};
      } else if (action.id == "idle" || action.id == "land" || action.id == "crouch" || action.id == "hit") {
        // Con los dos pies en el suelo. En reposo la silueta casi no cambia; en las otras cambia porque lo pide la acción, y no se limita.
        motion.support.push_back(Support("foot.left", 0, action.frames - 1));
        motion.support.push_back(Support("foot.right", 0, action.frames - 1));
        if (action.id == "idle") {
          motion.silhouette = std::array<double, 2>{1.0, 1.0};
        }
      }
      return motion;
    }

    CharacterClip2D ClipOf(const ActionSpec &action) {
      CharacterClip2D clip;
      clip.id = ClipId(action.id);
      clip.frames = action.frames;
      clip.fps = action.fps;
      clip.loop = action.loop;
      if (action.stride != 0) {
        // Cada pie marca su pisada en el cuadro en que apoya.
        CharacterMark2D left;
        left.frame = 0;
        left.id = "step.left";
        CharacterMark2D right;
        right.frame = action.frames / 2;
        right.id = "step.right";
        clip.marks.push_back(left);
        clip.marks.push_back(right);
      }
      return clip;
    }

    // -------------------------------------------------------------------------------------------------------------------------------------
    // El rig en reposo, con las operaciones del panel Rig: esqueleto, capas, orden por vista, alternativas, articulaciones con su rango y el
    // reposo en cada vista dibujada.

    std::optional<RigDraft> RestingRig(const Kind &kind, std::string &problem) {
      std::optional<RigDocument> made = RigDocument::Create(kind.rig, kind.canvas, kind.root, kind.directions, kind.projection, problem);
      if (!made) {
        return std::nullopt;
      }
      RigDocument &document = *made;
      const ActionSpec &idle = Actions().front();
      bool done = true;
      for (std::size_t s = 1; s < SOCKETS.size(); ++s) {
        done = done && document.AddSocket(SOCKETS[s], PARENTS[s], problem);
      }
      for (const char *layer : LAYERS) {
        done = done && document.AddLayer(layer, problem);
      }
      done = done && document.AddAction(idle.id, ClipId(idle.id), problem);
      for (const CharacterView view : kind.drawn) {
        done = done && document.SetOrder(view, OrderOf(kind, view), problem) && document.AuthorView(idle.id, view, idle.frames, std::nullopt, problem);
        for (int frame = 0; done && frame < idle.frames; ++frame) {
          (void)document.SetPose(idle.id, view, static_cast<std::size_t>(frame), PoseOf(kind, idle.id, view, frame));
        }
      }
      if (kind.lateral) {
        // De lado: la contraria por espejo, y de frente y de espaldas se usa la misma.
        done = done && document.SetFallback(CharacterView::W, CharacterView::E, true, problem) && document.SetFallback(CharacterView::N, CharacterView::E, false, problem) &&
               document.SetFallback(CharacterView::S, CharacterView::E, false, problem);
      } else {
        done = done && document.SetFallback(CharacterView::SW, CharacterView::SE, true, problem) && document.SetFallback(CharacterView::W, CharacterView::E, true, problem) &&
               document.SetFallback(CharacterView::NW, CharacterView::NE, true, problem);
      }
      done = done && document.AddJoint("knee.left", "foot.left", problem) && document.AddJoint("knee.right", "foot.right", problem) &&
             document.AddJoint("elbow.left", "hand.left", problem) && document.AddJoint("elbow.right", "hand.right", problem);
      for (std::size_t joint = 0; joint < 4; ++joint) {
        for (const CharacterView view : kind.drawn) {
          // De frente y de espaldas, rodillas y codos se doblan hacia la cámara o desde ella: su ángulo en pantalla no dice nada, y un hueso
          // puede verse de punta. Esas vistas quedan sin rango.
          const std::optional<std::array<double, 2>> range = Sideways(kind, view) ? std::optional<std::array<double, 2>>(joint < 2 ? KNEE_RANGE : ELBOW_RANGE) : std::nullopt;
          done = done && document.SetLimits(joint, view, range, problem);
        }
      }
      done = done && document.SetMotion(idle.id, MotionOf(kind, idle), idle.frames, problem);
      if (!done) {
        problem = "the rig '" + kind.rig + "' could not be built: " + problem;
        return std::nullopt;
      }
      RigDraft draft = document.Rig();
      if (!kind.lateral) {
        // Dos pistas (04 §17): las piernas llevan al actor, y el torso se une a ellas por la pelvis con su propia acción.
        OrderedJson lower;
        lower["trackId"] = "lower";
        lower["layers"] = OrderedJson::array({"leg.left", "leg.right"});
        OrderedJson anchor;
        anchor["track"] = "lower";
        anchor["socket"] = "pelvis";
        OrderedJson upper;
        upper["trackId"] = "upper";
        upper["layers"] = OrderedJson::array({"arm.left", "torso", "head", "arm.right"});
        upper["anchor"] = std::move(anchor);
        draft.tracks = OrderedJson::array();
        draft.tracks.push_back(std::move(lower));
        draft.tracks.push_back(std::move(upper));
      }
      return draft;
    }

    // -------------------------------------------------------------------------------------------------------------------------------------
    // La raíz de partida: el proyecto con su catálogo 1.0.0, que trae los dos rigs en reposo y las piezas con todos sus dibujos.

    std::string Seed(const fs::path &root, const fs::path &generator, const std::map<std::string, Sheet> &sheets) {
      const fs::path content = root / "Content";
      const std::string folder = std::string("Characters/") + WORKSHOP + "/1.0.0";
      const ActionSpec &idle = Actions().front();
      std::ostringstream out;
      std::ostringstream err;
      AeProject::CliDefaults defaults;
      defaults.catalog = generator;
      defaults.options.push_back("AE_ENABLE_LAN=OFF");
      const std::vector<std::string> arguments = {"create",    "--catalog", AeProject::Text::PathToUtf8(generator), "--root",   AeProject::Text::PathToUtf8(root), "--id", WORKSHOP,
                                                  "--profile", "minimal@1", "--enable",                             "character-2d"};
      if (AeProject::RunCli(arguments, defaults, out, err) != 0) {
        return "ae-project could not create the root: " + out.str() + err.str();
      }
      const auto characters = [&](const std::string &file) { return content / AeProject::Text::PathFromUtf8(folder + "/" + file); };

      OrderedJson manifest;
      manifest["schemaVersion"] = 1;
      manifest["catalogId"] = WORKSHOP_CATALOG;
      manifest["catalogVersion"] = "1.0.0";
      manifest["shared"] = false;
      manifest["imports"] = OrderedJson::array();
      manifest["definitions"] = OrderedJson::array();
      manifest["parts"] = OrderedJson::array();
      manifest["rigs2d"] = OrderedJson::array();
      manifest["clips2d"] = OrderedJson::array({"clips/" + ClipId(idle.id) + ".json"});
      manifest["pages"] = OrderedJson::array();
      manifest["migrations"] = OrderedJson::array();
      AeProject::Files::Write(characters("clips/" + ClipId(idle.id) + ".json"), ClipBytes(ClipOf(idle)));

      for (const Kind &kind : Kinds()) {
        std::string problem;
        const std::optional<RigDraft> rig = RestingRig(kind, problem);
        if (!rig) {
          return problem;
        }
        AeProject::Files::Write(characters("rigs/" + kind.rig + ".json"), RigBytes(*rig));
        manifest["rigs2d"].push_back("rigs/" + kind.rig + ".json");

        const Sheet &sheet = sheets.at(kind.name);
        const std::optional<std::string> png = PngBytes(sheet.page);
        if (!png) {
          return "the page of the " + kind.name + " mannequin could not be encoded as PNG";
        }
        const std::string texture = std::string(WORKSHOP) + "/1.0.0/" + kind.name + ".png";
        AeProject::Files::Write(content / "Textures" / AeProject::Text::PathFromUtf8(texture), *png);
        OrderedJson page;
        page["pageId"] = kind.name;
        page["texture"] = texture;
        page["width"] = sheet.page.Width();
        page["height"] = sheet.page.Height();
        page["sha256"] = Sha256Hex(*png);
        manifest["pages"].push_back(std::move(page));

        const std::vector<Piece> pieces = Pieces(kind);
        OrderedJson slots = OrderedJson::array();
        for (const std::string &partId : kind.parts) {
          OrderedJson regions = OrderedJson::object();
          for (const auto &[id, region] : sheet.parts.at(partId)) {
            const Piece &piece = *std::ranges::find_if(pieces, [&](const Piece &candidate) { return candidate.part == partId && candidate.fragment == region.fragment; });
            // El pivote, donde va el socket del fragmento; el extremo, donde llega el hueso.
            OrderedJson item;
            item["page"] = kind.name;
            item["rect"] = OrderedJson::array({region.place.x, region.place.y, region.size.x, region.size.y});
            item["pivot"] = OrderedJson::array({-region.low.x, -region.low.y});
            item["ends"][SOCKETS[piece.end]] = OrderedJson::array({region.reach.x - region.low.x, region.reach.y - region.low.y});
            regions[id] = std::move(item);
          }
          OrderedJson fragments = OrderedJson::array();
          for (const Piece &piece : pieces) {
            if (piece.part != partId) {
              continue;
            }
            // Publicada, la pieza solo dibuja el reposo: lo demás lo elige la línea de tiempo cuadro a cuadro.
            OrderedJson poses = OrderedJson::object();
            for (const CharacterView view : kind.drawn) {
              poses[idle.id][ViewText(view)] = DrawingsOf(kind, piece, idle, view);
            }
            OrderedJson fragment;
            fragment["fragmentId"] = piece.fragment;
            fragment["layer"] = piece.layer;
            fragment["socket"] = SOCKETS[piece.socket];
            fragment["poses"] = std::move(poses);
            fragments.push_back(std::move(fragment));
          }
          OrderedJson art;
          art["projection"] = kind.projection;
          art["mirror"] = true;
          art["hides"] = OrderedJson::array();
          art["regions"] = std::move(regions);
          art["fragments"] = std::move(fragments);
          OrderedJson part;
          part["partId"] = partId;
          part["slot"] = SlotOf(kind, partId);
          part["families"] = OrderedJson::array({"mannequin"});
          part["variants"] = OrderedJson::array({"standard"});
          part["channels"] = OrderedJson::array();
          part["visibilityEditable"] = false;
          part["representations"]["2d"] = std::move(art);
          AeProject::Files::Write(characters("parts/" + partId + ".json"), part.dump(2) + "\n");
          manifest["parts"].push_back("parts/" + partId + ".json");
          OrderedJson slot;
          slot["slot"] = SlotOf(kind, partId);
          slot["required"] = true;
          slot["fallback"] = partId;
          slot["accepts"] = OrderedJson::array({partId});
          slots.push_back(std::move(slot));
        }
        OrderedJson definition;
        definition["definitionId"] = kind.definition;
        definition["familyId"] = "mannequin";
        definition["slots"] = std::move(slots);
        definition["representations"]["2d"] = kind.rig;
        AeProject::Files::Write(characters("definitions/" + kind.definition + ".json"), definition.dump(2) + "\n");
        manifest["definitions"].push_back("definitions/" + kind.definition + ".json");
      }
      AeProject::Files::Write(characters("catalog.json"), manifest.dump(2) + "\n");

      AeProject::CharacterCatalogRef reference;
      reference.catalogId = WORKSHOP_CATALOG;
      reference.catalogVersion = "1.0.0";
      reference.manifest = folder + "/catalog.json";
      const fs::path descriptor = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath(WORKSHOP));
      const std::optional<std::string> bytes = AeProject::Files::Read(descriptor);
      if (!bytes) {
        return "ae-project did not write the descriptor of " + std::string(WORKSHOP);
      }
      AeProject::Files::Write(descriptor, AeProject::SetCharacterCatalogInDescriptor(*bytes, reference));
      return std::string();
    }

    // -------------------------------------------------------------------------------------------------------------------------------------
    // Una acción entera hecha con las operaciones de la línea de tiempo: su clip, sus poses en cada vista dibujada, el dibujo de cada pieza
    // en cada cuadro, sus marcas y su movimiento. Es un solo paso del historial.

    bool Animate(RigDocument &document, const Kind &kind, const ActionSpec &action, bool fresh, std::string &problem) {
      document.Begin("action");
      // El segundo maniquí usa los clips que publicó el primero: los dos llevan las mismas acciones con el mismo ritmo.
      bool done = (!fresh || document.SetClip(ClipOf(action), problem)) && document.AddAction(action.id, ClipId(action.id), problem);
      for (const CharacterView view : kind.drawn) {
        done = done && document.AuthorView(action.id, view, action.frames, std::nullopt, problem);
        for (int frame = 0; done && frame < action.frames; ++frame) {
          std::string refused;
          (void)document.SetPose(action.id, view, static_cast<std::size_t>(frame), PoseOf(kind, action.id, view, frame), &refused);
          if (!refused.empty()) {
            problem = action.id + " " + ViewText(view) + " " + std::to_string(frame) + ": " + refused;
            done = false;
          }
        }
        for (const Piece &piece : Pieces(kind)) {
          done = done && document.SetPieceFrames(piece.part, piece.fragment, action.id, view, DrawingsOf(kind, piece, action, view), problem);
        }
      }
      const CharacterMotion2D motion = MotionOf(kind, action);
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

    std::vector<AeProject::Descriptor> Games(const AeProject::Catalog &generator, const fs::path &root, std::vector<std::string> &problems) {
      std::vector<AeProject::Problem> found;
      std::vector<AeProject::Descriptor> games;
      for (const AeProject::LoadedProject &project : AeProject::LoadProjects(generator, root, {}, AeProject::ResolveMode::Plan, found).projects) {
        games.push_back(project.descriptor);
      }
      for (const AeProject::Problem &problem : found) {
        problems.push_back(AeProject::Format(problem));
      }
      return games;
    }

    void Append(std::vector<std::string> &problems, const std::string &what, const std::vector<std::string> &causes) {
      problems.push_back(what);
      problems.insert(problems.end(), causes.begin(), causes.end());
    }

    std::string Number(double value) {
      std::ostringstream text;
      text << value;
      return text.str();
    }

    // Lo que mide un rig ya animado, para el resumen: cuánto se dobla cada articulación en las vistas con rango.
    void NoteBends(const Kind &kind, const RigDraft &rig, std::vector<std::string> &notes) {
      for (const RigJoint &joint : rig.joints) {
        for (const CharacterView view : kind.drawn) {
          if (!joint.limits[static_cast<std::size_t>(view)]) {
            continue;
          }
          double low = 0;
          double high = 0;
          bool any = false;
          for (const auto &[action, views] : rig.poses) {
            for (const std::vector<CharacterPoint> &frame : views[static_cast<std::size_t>(view)]) {
              if (const std::optional<double> bend = JointBend(rig, joint, frame)) {
                low = any ? std::min(low, *bend) : *bend;
                high = any ? std::max(high, *bend) : *bend;
                any = true;
              }
            }
          }
          const std::array<double, 2> &range = *joint.limits[static_cast<std::size_t>(view)];
          notes.push_back(kind.name + ": joint " + joint.socket + " in view " + ViewText(view) + " bends from " + Number(low) + " to " + Number(high) + " degrees, within [" +
                          Number(range[0]) + ", " + Number(range[1]) + "]");
        }
      }
    }

    void Collect(const fs::path &folder, const fs::path &content, std::map<std::string, std::string> &files) {
      std::error_code error;
      if (!fs::exists(folder, error)) {
        return;
      }
      for (auto it = fs::recursive_directory_iterator(folder, error); !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        std::error_code kind;
        if (it->is_regular_file(kind)) {
          if (const std::optional<std::string> bytes = AeProject::Files::Read(it->path())) {
            files[AeProject::Text::PathToUtf8(it->path().lexically_relative(content))] = *bytes;
          }
        }
      }
    }

    bool IsImage(const std::string &path) { return path.size() > 4 && path.compare(path.size() - 4, 4, ".png") == 0; }
  } // namespace

  const std::vector<ActionSpec> &Actions() {
    // Los cuadros y el ritmo de cada acción, que es lo único que se consulta de los paquetes base (04 §19): son datos sin dueño.
    static const std::vector<ActionSpec> actions = [] {
      std::vector<ActionSpec> made;
      const auto add = [&made](const char *id, int frames, int milliseconds, bool loop, int stride) {
        ActionSpec action;
        action.id = id;
        action.frames = frames;
        action.fps = static_cast<float>(static_cast<int>(1000000.0 / milliseconds + 0.5)) / 1000.f; // con tres decimales, como lo escribe un clip
        action.loop = loop;
        action.stride = stride;
        made.push_back(std::move(action));
      };
      add("idle", 7, 100, true, 0);
      add("walk", 8, 120, true, 4);
      add("run", 8, 100, true, 8);
      add("jump.rise", 1, 200, true, 0);
      add("jump.top", 1, 200, true, 0);
      add("jump.fall", 1, 200, true, 0);
      add("land", 2, 100, false, 0);
      add("crouch", 6, 150, false, 0);
      add("hit", 3, 70, false, 0);
      add("death", 9, 70, false, 0);
      return made;
    }();
    return actions;
  }

  const std::vector<Kind> &Kinds() {
    static const std::vector<Kind> kinds = [] {
      std::vector<Kind> made(2);
      Kind &side = made[0];
      side.name = "side";
      side.definition = "mannequin.side";
      side.rig = "mannequin.side.v1";
      side.rigTemplate = "mannequin.side";
      side.projection = "side-scroller";
      side.canvas = {64, 64};
      side.root = {32, 60};
      side.directions = 4;
      side.lateral = true;
      side.drawn = {CharacterView::E};
      side.outputs = {CharacterView::E, CharacterView::W};
      side.parts = {"side.head", "side.torso", "side.arm.left", "side.arm.right", "side.leg.left", "side.leg.right"};
      Kind &iso = made[1];
      iso.name = "iso";
      iso.definition = "mannequin.iso";
      iso.rig = "mannequin.iso.v1";
      iso.rigTemplate = "mannequin.iso";
      iso.projection = "isometric";
      iso.canvas = {48, 64};
      iso.root = {24, 56}; // el apoyo de las unidades de Plaguefront
      iso.directions = 8;
      iso.drawn = {CharacterView::N, CharacterView::NE, CharacterView::E, CharacterView::SE, CharacterView::S};
      iso.outputs = {CharacterView::N, CharacterView::NE, CharacterView::E, CharacterView::SE, CharacterView::S, CharacterView::SW, CharacterView::W, CharacterView::NW};
      iso.parts = {"iso.legs", "iso.torso"};
      return made;
    }();
    return kinds;
  }

  std::string ClipId(std::string_view action) { return "mannequin." + std::string(action); }

  std::string ClipTemplateId(const Kind &kind, std::string_view action) { return "mannequin." + kind.name + "." + std::string(action); }

  bool Build(const fs::path &root, const fs::path &generatorFolder, std::vector<std::string> &problems, std::vector<std::string> *notes) {
    try {
      std::error_code error;
      if (fs::exists(root, error) && !fs::is_empty(root, error)) {
        problems.push_back("the folder '" + AeProject::Text::PathToUtf8(root) + "' is not empty: the mannequins are built from scratch");
        return false;
      }
      const AeProject::Catalog generator = AeProject::LoadCatalog(generatorFolder);

      // 1. Los dibujos: cada hueso en cada ángulo que usan las acciones, en una página por maniquí.
      std::map<std::string, Sheet> sheets;
      for (const Kind &kind : Kinds()) {
        std::string problem;
        sheets.emplace(kind.name, Drawn(kind, kind.lateral ? 256 : 512, problem));
        if (!problem.empty()) {
          problems.push_back(problem);
          return false;
        }
        for (const ActionSpec &action : Actions()) {
          const std::array<int, 2> variation = Variation(kind, sheets.at(kind.name), action);
          if (notes != nullptr) {
            notes->push_back(kind.name + ": the silhouette of " + action.id + " changes " + std::to_string(variation[0]) + " px in width and " + std::to_string(variation[1]) +
                             " px in height");
          }
        }
      }

      // 2. La raíz de partida, con los rigs en reposo y las piezas.
      if (const std::string failure = Seed(root, generatorFolder, sheets); !failure.empty()) {
        problems.push_back(failure);
        return false;
      }
      std::vector<std::string> said;
      Workbench bench([&said](bool failed, const std::string &text) {
        if (failed) {
          said.push_back(text);
        }
      });
      int revision = 0;
      const auto reopen = [&](const std::string &version) {
        std::vector<std::string> found;
        bench.Sync(root, Games(generator, root, found), ++revision);
        if (revision == 1) {
          (void)bench.Select(WORKSHOP);
        }
        const std::shared_ptr<const CharacterCatalog2D> &catalog = bench.Catalog().catalog;
        if (catalog && catalog->Identity() == std::string(WORKSHOP_CATALOG) + "@" + version) {
          return true;
        }
        Append(problems, "the catalog " + std::string(WORKSHOP_CATALOG) + "@" + version + " did not open" + (catalog ? ": the project is at " + catalog->Identity() : std::string()),
               bench.Catalog().problems);
        problems.insert(problems.end(), found.begin(), found.end());
        problems.insert(problems.end(), said.begin(), said.end());
        return false;
      };
      if (!reopen("1.0.0")) {
        return false;
      }
      std::string version = "1.0.0";
      const auto publish = [&](const std::string &what, std::optional<PublishPlan> plan, const std::vector<std::string> &causes, bool rig) {
        if (!plan) {
          Append(problems, what + " could not be prepared", causes);
          return false;
        }
        const PublishResult result = rig ? bench.PublishRig(generator, *plan) : bench.PublishTemplate(generator, *plan);
        if (!result.ok) {
          problems.push_back(what + " could not be published: " + result.message);
          return false;
        }
        version = plan->to.catalogVersion;
        return reopen(version);
      };

      // 3. Cada maniquí: sus acciones con la línea de tiempo, sus huesos medidos, y su rig y sus acciones guardados como plantillas.
      for (const Kind &kind : Kinds()) {
        std::string problem;
        if (!bench.EditRig(kind.rig, problem) || bench.Rig() == nullptr) {
          problems.push_back("the rig '" + kind.rig + "' did not open: " + problem);
          return false;
        }
        for (const ActionSpec &action : Actions()) {
          if (action.id == Actions().front().id) {
            continue;
          }
          if (!Animate(*bench.Rig(), kind, action, bench.Clip(ClipId(action.id)) == nullptr, problem)) {
            problems.push_back("the action '" + action.id + "' of the " + kind.name + " mannequin could not be made: " + problem);
            return false;
          }
        }
        (void)bench.Rig()->MeasureBones(1.0);
        if (notes != nullptr) {
          NoteBends(kind, bench.Rig()->Rig(), *notes);
        }
        if (!bench.CheckRig()) {
          Append(problems, "the " + kind.name + " mannequin does not validate", bench.RigChecked().problems);
          return false;
        }
        std::vector<std::string> causes;
        std::optional<PublishPlan> plan = bench.PlanRigPublish(causes);
        if (!publish("the rig '" + kind.rig + "'", std::move(plan), causes, true)) {
          return false;
        }
        causes.clear();
        plan = bench.PlanTemplatePublish(kind.rigTemplate, causes);
        if (!publish("the rig template '" + kind.rigTemplate + "'", std::move(plan), causes, false)) {
          return false;
        }
        std::vector<ClipTemplateRequest> requests;
        for (const ActionSpec &action : Actions()) {
          ClipTemplateRequest request;
          request.action = action.id;
          request.templateId = ClipTemplateId(kind, action.id);
          requests.push_back(std::move(request));
        }
        causes.clear();
        plan = bench.PlanClipTemplatesPublish(requests, causes);
        if (!publish("the clip templates of the " + kind.name + " mannequin", std::move(plan), causes, false)) {
          return false;
        }
      }
      if (version != WORKSHOP_VERSION) {
        problems.push_back("the workshop catalog ended at " + version + " instead of " + WORKSHOP_VERSION);
        return false;
      }

      // 4. El paquete compartido: las piezas de los dos y sus plantillas, con los clips que nombran.
      std::vector<std::string> parts;
      std::vector<std::string> rigTemplates;
      std::vector<std::string> clipTemplates;
      for (const Kind &kind : Kinds()) {
        parts.insert(parts.end(), kind.parts.begin(), kind.parts.end());
        rigTemplates.push_back(kind.rigTemplate);
        for (const ActionSpec &action : Actions()) {
          clipTemplates.push_back(ClipTemplateId(kind, action.id));
        }
      }
      std::vector<std::string> causes;
      const std::optional<PackagePlan> package = bench.PlanPackage(PACKAGE, PACKAGE_FOLDER, parts, rigTemplates, clipTemplates, causes);
      if (!package) {
        Append(problems, "the shared package could not be prepared", causes);
        return false;
      }
      if (package->to.catalogVersion != PACKAGE_VERSION) {
        problems.push_back("the shared package would be " + package->to.catalogVersion + " instead of " + PACKAGE_VERSION);
        return false;
      }
      const PublishResult published = bench.PublishPackage(*package);
      if (!published.ok) {
        problems.push_back("the shared package could not be published: " + published.message);
        return false;
      }
      std::string closing;
      (void)bench.CloseRig(closing);
      return true;
    } catch (const AeProject::Failure &failure) {
      for (const AeProject::Problem &problem : failure.Problems()) {
        problems.push_back(AeProject::Format(problem));
      }
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the mannequins could not be built: ") + cause.what());
    }
    return false;
  }

  std::map<std::string, std::string> PackageFiles(const fs::path &root) {
    const fs::path content = root / "Content";
    std::map<std::string, std::string> files;
    Collect(content / "Characters" / PACKAGE_FOLDER, content, files);
    Collect(content / "Textures" / PACKAGE_FOLDER, content, files);
    return files;
  }

  std::map<std::string, std::string> ContentFiles(const fs::path &content) {
    std::map<std::string, std::string> files;
    Collect(content, content, files);
    return files;
  }

  std::vector<std::string> Differences(const std::map<std::string, std::string> &expected, const std::map<std::string, std::string> &found) {
    std::vector<std::string> lines;
    for (const auto &[path, bytes] : expected) {
      const auto other = found.find(path);
      if (other == found.end()) {
        lines.push_back("missing: " + path);
      } else if (IsImage(path) ? other->second != bytes : AeProject::Text::NormalizeNewlines(other->second) != AeProject::Text::NormalizeNewlines(bytes)) {
        lines.push_back("different: " + path);
      }
    }
    for (const auto &[path, bytes] : found) {
      if (!expected.contains(path)) {
        lines.push_back("unexpected: " + path);
      }
    }
    return lines;
  }

  bool ExportSheets(const fs::path &root, const fs::path &folder, int scale, std::vector<std::string> &problems) {
    const fs::path content = root / "Content";
    CharacterCatalogReference reference;
    reference.catalogId = WORKSHOP_CATALOG;
    reference.catalogVersion = WORKSHOP_VERSION;
    reference.manifest = std::string("Characters/") + WORKSHOP + "/" + WORKSHOP_VERSION + "/catalog.json";
    CharacterProblems loading;
    const std::shared_ptr<const CharacterCatalog2D> catalog = CharacterCatalog2D::Load(content, reference, loading);
    if (!catalog) {
      problems.push_back("the workshop catalog " + std::string(WORKSHOP_CATALOG) + "@" + WORKSHOP_VERSION + " does not validate in '" + AeProject::Text::PathToUtf8(root) + "'");
      for (const CharacterProblem &problem : loading) {
        problems.push_back(DescribeCharacterProblem(problem));
      }
      return false;
    }
    for (const Kind &kind : Kinds()) {
      for (const CharacterView view : kind.outputs) {
        // Una fila por acción, en su orden, con todos sus cuadros.
        std::optional<Bitmap> stacked;
        for (const ActionSpec &action : Actions()) {
          std::string problem;
          const std::optional<Bitmap> sheet = ContactSheet(catalog, content, kind.definition, action.id, view, scale, problem);
          if (!sheet) {
            problems.push_back(kind.definition + " " + action.id + " " + ViewText(view) + ": " + problem);
            return false;
          }
          stacked = stacked ? StackSheets(*stacked, *sheet) : *sheet;
        }
        const fs::path file = folder / AeProject::Text::PathFromUtf8(kind.name + "-" + ViewText(view) + ".png");
        std::error_code error;
        fs::create_directories(folder, error);
        if (const std::string failure = stacked ? WritePng(file, *stacked) : std::string("nothing to draw"); !failure.empty()) {
          problems.push_back(AeProject::Text::PathToUtf8(file) + ": " + failure);
          return false;
        }
      }
    }
    return true;
  }
} // namespace AeMannequins
