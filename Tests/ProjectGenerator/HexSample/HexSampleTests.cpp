#include "HexSample.h"
#include "TestSupport.h"

#include <SFML/Graphics/RenderWindow.hpp>

#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <vector>

// Muestra de tactical-hex@1 (6A): la plantilla hex-demo@1 rellenada para el juego HexSample, con su registro y sus capacidades.
// Comprueba lo que publica el perfil: cada casilla se selecciona con cualquier zoom y la ficha sigue la ruta más barata.
namespace {
  using HexGrid::Hex;
  using HexSample::Game;

  // Lo que la prueba sabe de cada casilla, leído del mapa de la configuración sin pasar por la escena.
  struct Square {
    char terrain = '.'; // letra de MAP_TERRAIN
    int height = 0; // dígito de MAP_HEIGHT
  };
  using Board = std::map<Hex, Square>;

  Board ReadBoard() {
    Board board;
    for (std::size_t row = 0; row < HexSample::MAP_TERRAIN.size(); ++row) {
      for (std::size_t column = 0; column < HexSample::MAP_TERRAIN[row].size(); ++column) {
        if (HexSample::MAP_TERRAIN[row][column] != ' ') {
          const int q = static_cast<int>(column);
          board[{q, static_cast<int>(row) - q / 2}] = {HexSample::MAP_TERRAIN[row][column], HexSample::MAP_HEIGHT[row][column] - '0'};
        }
      }
    }
    return board;
  }

  // La regla de la muestra, escrita aparte de la escena: coste del terreno de destino, sin roca y sin saltos de más de MAX_CLIMB.
  std::optional<int> Cost(const Board &board, Hex from, Hex to) {
    const auto origin = board.find(from);
    const auto target = board.find(to);
    if (origin == board.end() || target == board.end() || target->second.terrain == '#') {
      return std::nullopt;
    }
    if (std::abs(target->second.height - origin->second.height) > HexSample::MAX_CLIMB) {
      return std::nullopt;
    }
    return target->second.terrain == 'f' ? HexSample::TERRAIN_COST[1] : target->second.terrain == 'm' ? HexSample::TERRAIN_COST[2] : HexSample::TERRAIN_COST[0];
  }

  // Coste mínimo a cada casilla por relajación repetida (Bellman-Ford): otro algoritmo que el Dijkstra del motor.
  std::map<Hex, int> Cheapest(const Board &board, Hex start) {
    std::map<Hex, int> best = {{start, 0}};
    for (std::size_t round = 0; round < board.size(); ++round) {
      bool changed = false;
      for (const auto &[cell, square] : board) {
        const auto known = best.find(cell);
        if (known == best.end()) {
          continue;
        }
        for (const Hex neighbor : HexGrid::Neighbors(cell)) {
          const std::optional<int> step = Cost(board, cell, neighbor);
          if (step && (!best.contains(neighbor) || known->second + *step < best[neighbor])) {
            best[neighbor] = known->second + *step;
            changed = true;
          }
        }
      }
      if (!changed) {
        break;
      }
    }
    return best;
  }

  // Lo que hace el motor al salir de una escena: OnCleanup y después limpia lo suyo.
  void Leave(EngineContext &ctx, Scene &scene) {
    scene.OnCleanup();
    ctx.animations.Clear();
    ctx.input.Clear();
  }

  // Un frame con un evento de entrada, como lo entrega el motor: eventos, flancos y actualización de la escena.
  void Frame(EngineContext &ctx, Game &game, const std::optional<sf::Event> &event = std::nullopt) {
    ctx.input.BeginFrame();
    if (event) {
      ctx.input.ProcessEvent(*event);
    }
    ctx.input.Update();
    game.Update();
  }

  // Cada casilla del mapa se selecciona por el centro de su cara superior; devuelve cuántas fallan.
  int PickFailures(const Game &game, const Board &board) {
    int failures = 0;
    for (const auto &[cell, square] : board) {
      const std::optional<Hex> picked = game.CellAt(game.PointOf(cell));
      if (picked != cell) {
        ++failures;
        std::printf("  cell (%d, %d) at zoom %d picked (%d, %d)\n", cell.q, cell.r, game.Zoom(), picked ? picked->q : -99, picked ? picked->r : -99);
      }
    }
    return failures;
  }

  // El registro generado y las capacidades del perfil: las tres del tablero, sin las opcionales.
  void TestCapabilities() {
    std::printf("capabilities\n");
    namespace Capabilities = HexSample::Capabilities;
    EXPECT_TRUE(Capabilities::PROFILE == "tactical-hex@1");
    EXPECT_TRUE(Capabilities::HAS_HEX_GRID && Capabilities::HAS_WEIGHTED_SEARCH && Capabilities::HAS_AXONO_VIEW);
    EXPECT_TRUE(Capabilities::HAS_SCENE && Capabilities::HAS_INPUT && Capabilities::HAS_RENDER_2D);
    EXPECT_FALSE(Capabilities::HAS_CHARACTER_2D || Capabilities::HAS_SAVE_JSON || Capabilities::HAS_LAN);
  }

  // Selección: con cada escala entera y con el tablero desplazado, cada casilla se elige por su cara superior.
  void TestPicking(EngineContext &ctx, const Board &board) {
    std::printf("picking\n");
    Game game(ctx);
    game.Start();
    EXPECT_TRUE(game.Zoom() == HexSample::ZOOM_START && board.size() > 40);
    for (int zoom = HexSample::ZOOM_MIN; zoom <= HexSample::ZOOM_MAX; ++zoom) {
      for (const sf::Vector2f offset : {sf::Vector2f(0.f, 0.f), sf::Vector2f(37.f, -21.f), sf::Vector2f(-64.f, 48.f)}) {
        game.SetCamera(zoom, offset);
        EXPECT_TRUE(game.Zoom() == zoom && PickFailures(game, board) == 0);
      }
    }
    // Fuera de sus límites, la escala se queda en el extremo.
    game.SetCamera(HexSample::ZOOM_MAX + 5, {});
    EXPECT_TRUE(game.Zoom() == HexSample::ZOOM_MAX);
    game.SetCamera(HexSample::ZOOM_MIN - 5, {});
    EXPECT_TRUE(game.Zoom() == HexSample::ZOOM_MIN);

    // La escala es la que separa los centros: dos vecinas quedan el doble de lejos a escala 2 que a escala 1.
    const Hex first = board.begin()->first;
    const Hex second = HexGrid::Neighbors(first)[5]; // la de debajo, que existe en la primera columna
    EXPECT_TRUE(board.contains(second));
    game.SetCamera(1, {});
    const float single = (game.PointOf(second) - game.PointOf(first)).length();
    game.SetCamera(2, {});
    const float doubled = (game.PointOf(second) - game.PointOf(first)).length();
    EXPECT_TRUE(single > 1.f && std::abs(doubled - 2.f * single) < 0.01f);
    Leave(ctx, game);
  }

  // Relieve y huecos: la pared de una casilla elevada es suya, un hueco del mapa no elige nada y fuera del tablero tampoco.
  void TestOcclusion(EngineContext &ctx, const Board &board) {
    std::printf("occlusion\n");
    Game game(ctx);
    game.Start();
    // La casilla más alta del mapa: su pared baja de la cara superior hasta el suelo.
    Hex peak = board.begin()->first;
    for (const auto &[cell, square] : board) {
      if (square.height > board.at(peak).height) {
        peak = cell;
      }
    }
    EXPECT_TRUE(board.at(peak).height == 2);
    for (int zoom = HexSample::ZOOM_MIN; zoom <= HexSample::ZOOM_MAX; ++zoom) {
      game.SetCamera(zoom, {});
      const float scale = static_cast<float>(zoom);
      // Seis píxeles por debajo del borde inferior de la cara (a 14 del centro) ya es pared, y sigue siendo la misma casilla.
      EXPECT_TRUE(game.CellAt(game.PointOf(peak) + sf::Vector2f(0.f, 20.f * scale)) == peak);
      // Más abajo, esa pared y la cara de la casilla de delante se solapan: gana la de delante, que es la que se ve.
      const Hex front = HexGrid::Neighbors(peak)[5];
      EXPECT_TRUE(board.contains(front) && game.CellAt(game.PointOf(peak) + sf::Vector2f(0.f, 30.f * scale)) == front);
      // La casilla de detrás asoma por encima de la cara superior de la más alta: un píxel dentro de su propio borde.
      const Hex behind = HexGrid::Neighbors(peak)[2];
      EXPECT_TRUE(board.contains(behind) && game.CellAt(game.PointOf(behind) - sf::Vector2f(0.f, 12.f * scale)) == behind);
      // Un hueco del mapa (la esquina inferior izquierda) y un punto lejos del tablero no eligen nada.
      const Hex gap{0, 5};
      EXPECT_TRUE(!board.contains(gap) && !game.CellAt(game.PointOf(gap)).has_value());
      EXPECT_FALSE(game.CellAt({-5000.f, -5000.f}).has_value());
    }
    Leave(ctx, game);
  }

  // Rutas: cada casilla al alcance se recorre por el camino más barato, y lo que no se puede pisar o no alcanza se niega.
  void TestRoutes(EngineContext &ctx, const Board &board) {
    std::printf("routes\n");
    const Hex start = HexSample::TOKEN_START;
    const std::map<Hex, int> cheapest = Cheapest(board, start);
    Game game(ctx);
    int reachable = 0, detours = 0, tooFar = 0, blocked = 0, climbs = 0;
    for (const auto &[target, square] : board) {
      game.Start();
      EXPECT_TRUE(game.TokenCell() == start && !game.Moving());
      if (target == start) {
        EXPECT_FALSE(game.MoveTo(target)); // ya está ahí
        continue;
      }
      const auto best = cheapest.find(target);
      const bool expected = best != cheapest.end() && best->second <= HexSample::MOVE_BUDGET;
      const bool ordered = game.MoveTo(target);
      EXPECT_TRUE(ordered == expected);
      if (!ordered || !expected) {
        EXPECT_TRUE(game.TokenCell() == start && !game.Moving()); // una orden negada no mueve nada
        tooFar += best != cheapest.end() && best->second > HexSample::MOVE_BUDGET ? 1 : 0;
        blocked += best == cheapest.end() ? 1 : 0;
        continue;
      }
      ++reachable;
      // La ruta va de vecina en vecina, termina en el destino y cuesta el mínimo que da el otro algoritmo.
      const std::vector<Hex> route = game.Route();
      int cost = 0;
      bool connected = !route.empty() && route.back() == target;
      Hex previous = start;
      for (const Hex step : route) {
        const std::optional<int> price = Cost(board, previous, step);
        connected = connected && HexGrid::Distance(previous, step) == 1 && price.has_value();
        cost += price.value_or(0);
        climbs += board.at(step).height != board.at(previous).height ? 1 : 0;
        previous = step;
      }
      EXPECT_TRUE(connected && cost == best->second);
      if (!connected || cost != best->second) {
        std::printf("  target (%d, %d): route of %zu steps costs %d, cheapest is %d\n", target.q, target.r, route.size(), cost, best->second);
      }
      detours += static_cast<int>(route.size()) > HexGrid::Distance(start, target) ? 1 : 0;
      // Llega paso a paso: tras cada casilla, la ficha está en ella y le queda una menos.
      for (std::size_t step = 0; step < route.size(); ++step) {
        EXPECT_TRUE(game.Moving() && game.Route().size() == route.size() - step);
        game.Advance(1.f / HexSample::TOKEN_SPEED);
        EXPECT_TRUE(game.TokenCell() == route[step]);
      }
      EXPECT_TRUE(game.TokenCell() == target && !game.Moving());
    }
    std::printf("  %d reachable, %d detours, %d beyond the budget, %d blocked, %d steps that change height\n", reachable, detours, tooFar, blocked, climbs);
    // El mapa de la muestra enseña las cuatro cosas: rodeos por coste, casillas fuera de presupuesto, bloqueadas y desnivel.
    EXPECT_TRUE(reachable >= 10 && detours >= 1 && tooFar >= 1 && blocked >= 1 && climbs >= 1);

    // El desnivel: de una casilla baja no se sube de golpe a la más alta, aunque sean vecinas; se rodea por una intermedia.
    Hex peak = start;
    for (const auto &[cell, square] : board) {
      peak = square.height > board.at(peak).height ? cell : peak;
    }
    std::optional<Hex> low;
    for (const Hex neighbor : HexGrid::Neighbors(peak)) {
      if (board.contains(neighbor) && board.at(neighbor).height == 0 && board.at(neighbor).terrain != '#') {
        low = neighbor;
      }
    }
    EXPECT_TRUE(low.has_value() && board.at(peak).terrain != '#' && board.at(peak).height == 2);
    if (low) {
      game.Start();
      EXPECT_TRUE(game.MoveTo(*low));
      game.Advance(100.f);
      EXPECT_TRUE(game.TokenCell() == *low && game.MoveTo(peak));
      EXPECT_TRUE(game.Route().size() == 2 && game.Route().front() != peak && board.at(game.Route().front()).height == 1);
    }

    // Fuera del mapa no se puede ir.
    game.Start();
    EXPECT_FALSE(game.MoveTo({40, 40}));
    Leave(ctx, game);
  }

  // Mientras la ficha se mueve no acepta otra orden, y dibujar no hace avanzar nada.
  void TestMovement(EngineContext &ctx, const Board &board) {
    std::printf("movement\n");
    const std::map<Hex, int> cheapest = Cheapest(board, HexSample::TOKEN_START);
    Game game(ctx);
    game.Start();
    // El destino más caro que aún alcanza: la ruta más larga de la muestra.
    Hex target = HexSample::TOKEN_START;
    int cost = 0;
    for (const auto &[cell, best] : cheapest) {
      if (best <= HexSample::MOVE_BUDGET && best > cost) {
        target = cell;
        cost = best;
      }
    }
    EXPECT_TRUE(cost == HexSample::MOVE_BUDGET && game.MoveTo(target));
    const std::size_t steps = game.Route().size();
    EXPECT_TRUE(steps >= 2);
    game.Advance(0.5f / HexSample::TOKEN_SPEED); // media casilla
    EXPECT_TRUE(game.Moving() && game.TokenCell() == HexSample::TOKEN_START && game.Route().size() == steps);
    EXPECT_FALSE(game.MoveTo(HexSample::TOKEN_START)); // ni volver ni otra orden hasta llegar
    for (const Hex other : HexGrid::Neighbors(HexSample::TOKEN_START)) {
      EXPECT_FALSE(game.MoveTo(other));
    }
    game.Render();
    game.Render();
    EXPECT_TRUE(game.Moving() && game.TokenCell() == HexSample::TOKEN_START && game.Route().size() == steps);
    // Un frame del motor sin tiempo transcurrido (el reloj no corre en la prueba) tampoco la mueve.
    Frame(ctx, game);
    EXPECT_TRUE(game.TokenCell() == HexSample::TOKEN_START && game.Route().size() == steps);
    game.Advance(100.f);
    EXPECT_TRUE(!game.Moving() && game.TokenCell() == target);
    // Desde la casilla nueva el alcance es otro: volver a la de salida cuesta lo que diga el mapa en ese sentido.
    const std::map<Hex, int> back = Cheapest(board, target);
    EXPECT_TRUE(game.MoveTo(HexSample::TOKEN_START) == (back.contains(HexSample::TOKEN_START) && back.at(HexSample::TOKEN_START) <= HexSample::MOVE_BUDGET));
    // Start devuelve la ficha y la cámara a su estado inicial.
    game.SetCamera(HexSample::ZOOM_MAX, {50.f, 50.f});
    game.Start();
    EXPECT_TRUE(game.TokenCell() == HexSample::TOKEN_START && !game.Moving() && game.Zoom() == HexSample::ZOOM_START);
    EXPECT_TRUE(PickFailures(game, board) == 0);
    Leave(ctx, game);
  }

  // Zoom con la entrada del motor: la rueda y las teclas cambian la escala de una en una, y la selección sigue acertando.
  void TestZoomInput(EngineContext &ctx, const Board &board) {
    std::printf("zoom input\n");
    Game game(ctx);
    game.Start();
    const auto wheel = [](float delta) { return sf::Event(sf::Event::MouseWheelScrolled{sf::Mouse::Wheel::Vertical, delta, {0, 0}}); };
    const auto key = [](sf::Keyboard::Scan scan) {
      sf::Event::KeyPressed pressed;
      pressed.scancode = scan;
      return sf::Event(pressed);
    };
    int zoom = HexSample::ZOOM_START;
    for (int turn = 0; turn < 4; ++turn) { // hacia dentro hasta el tope, y una vez más
      Frame(ctx, game, wheel(1.f));
      zoom = std::min(zoom + 1, HexSample::ZOOM_MAX);
      EXPECT_TRUE(game.Zoom() == zoom && PickFailures(game, board) == 0);
    }
    for (int turn = 0; turn < 4; ++turn) { // hacia fuera hasta el tope, y una vez más
      Frame(ctx, game, wheel(-1.f));
      zoom = std::max(zoom - 1, HexSample::ZOOM_MIN);
      EXPECT_TRUE(game.Zoom() == zoom && PickFailures(game, board) == 0);
    }
    Frame(ctx, game); // sin evento, la escala se queda
    EXPECT_TRUE(game.Zoom() == HexSample::ZOOM_MIN);
    Frame(ctx, game, key(sf::Keyboard::Scan::E));
    EXPECT_TRUE(game.Zoom() == HexSample::ZOOM_MIN + 1 && PickFailures(game, board) == 0);
    Frame(ctx, game, key(sf::Keyboard::Scan::Q));
    EXPECT_TRUE(game.Zoom() == HexSample::ZOOM_MIN);
    Leave(ctx, game);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  const Board board = ReadBoard();
  TestCapabilities();
  {
    // Ventana oculta: la prueba no toma el foco ni mueve el ratón; la escena se maneja por sus consultas y por eventos.
    sf::RenderWindow window(sf::VideoMode({320, 240}), "tools.project_hex_sample", sf::Style::None);
    window.setVisible(false);
    EngineContext ctx(window);
    TestPicking(ctx, board);
    TestOcclusion(ctx, board);
    TestRoutes(ctx, board);
    TestMovement(ctx, board);
    TestZoomInput(ctx, board);
  }
  return TestSupport::Result();
}
