#include "HexSample.h"
#include "TestSupport.h"

#include <SFML/Graphics/RenderWindow.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <vector>

// Muestra de tactical-hex@1 con selección y rutas.
namespace {
  using HexGrid::Hex;
  using HexSample::Game;

  // Datos de cada casilla leídos de la configuración.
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

  // Regla de coste escrita aparte de la escena.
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

  // Coste mínimo con Bellman-Ford, distinto del motor.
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

  // Sale de la escena como el motor.
  void Leave(EngineContext &ctx, Scene &scene) {
    scene.OnCleanup();
    ctx.animations.Clear();
    ctx.input.Clear();
  }

  // Un frame con evento, como lo da el motor.
  void Frame(EngineContext &ctx, Game &game, const std::optional<sf::Event> &event = std::nullopt) {
    ctx.input.BeginFrame();
    if (event) {
      ctx.input.ProcessEvent(*event);
    }
    ctx.input.Update();
    game.Update();
  }

  // Cuenta las casillas que no se eligen por su cara.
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

  // Registro y las tres capacidades del tablero.
  void TestCapabilities() {
    std::printf("capabilities\n");
    namespace Capabilities = HexSample::Capabilities;
    EXPECT_TRUE(Capabilities::PROFILE == "tactical-hex@1");
    EXPECT_TRUE(Capabilities::HAS_HEX_GRID && Capabilities::HAS_WEIGHTED_SEARCH && Capabilities::HAS_AXONO_VIEW);
    EXPECT_TRUE(Capabilities::HAS_SCENE && Capabilities::HAS_INPUT && Capabilities::HAS_RENDER_2D);
    EXPECT_FALSE(Capabilities::HAS_CHARACTER_2D || Capabilities::HAS_SAVE_JSON || Capabilities::HAS_LAN);
  }

  // Cada casilla se elige con cualquier escala.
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
    // Fuera de límites la escala queda en el extremo.
    game.SetCamera(HexSample::ZOOM_MAX + 5, {});
    EXPECT_TRUE(game.Zoom() == HexSample::ZOOM_MAX);
    game.SetCamera(HexSample::ZOOM_MIN - 5, {});
    EXPECT_TRUE(game.Zoom() == HexSample::ZOOM_MIN);

    // A escala 2 los centros quedan al doble.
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

  // Paredes, huecos y fuera del tablero.
  void TestOcclusion(EngineContext &ctx, const Board &board) {
    std::printf("occlusion\n");
    Game game(ctx);
    game.Start();
    // La casilla más alta y su pared hasta el suelo.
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
      // Seis píxeles bajo la cara ya es su pared.
      EXPECT_TRUE(game.CellAt(game.PointOf(peak) + sf::Vector2f(0.f, 20.f * scale)) == peak);
      // Donde se solapan gana la casilla de delante.
      const Hex front = HexGrid::Neighbors(peak)[5];
      EXPECT_TRUE(board.contains(front) && game.CellAt(game.PointOf(peak) + sf::Vector2f(0.f, 30.f * scale)) == front);
      // La casilla de detrás asoma sobre la más alta.
      const Hex behind = HexGrid::Neighbors(peak)[2];
      EXPECT_TRUE(board.contains(behind) && game.CellAt(game.PointOf(behind) - sf::Vector2f(0.f, 12.f * scale)) == behind);
      // Un hueco o un punto lejano no eligen nada.
      const Hex gap{0, 5};
      EXPECT_TRUE(!board.contains(gap) && !game.CellAt(game.PointOf(gap)).has_value());
      EXPECT_FALSE(game.CellAt({-5000.f, -5000.f}).has_value());
    }
    Leave(ctx, game);
  }

  // Rutas más baratas y destinos negados.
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
      // La ruta es continua y cuesta el mínimo.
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
      // La ficha avanza casilla a casilla.
      for (std::size_t step = 0; step < route.size(); ++step) {
        EXPECT_TRUE(game.Moving() && game.Route().size() == route.size() - step);
        game.Advance(1.f / HexSample::TOKEN_SPEED);
        EXPECT_TRUE(game.TokenCell() == route[step]);
      }
      EXPECT_TRUE(game.TokenCell() == target && !game.Moving());
    }
    std::printf("  %d reachable, %d detours, %d beyond the budget, %d blocked, %d steps that change height\n", reachable, detours, tooFar, blocked, climbs);
    // El mapa enseña rodeos, alcance, bloqueos y desnivel.
    EXPECT_TRUE(reachable >= 10 && detours >= 1 && tooFar >= 1 && blocked >= 1 && climbs >= 1);

    // Un desnivel grande se rodea por una intermedia.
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

  // En marcha no acepta órdenes y dibujar no avanza.
  void TestMovement(EngineContext &ctx, const Board &board) {
    std::printf("movement\n");
    const std::map<Hex, int> cheapest = Cheapest(board, HexSample::TOKEN_START);
    Game game(ctx);
    game.Start();
    // El destino más caro aún alcanzable.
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
    // Un frame sin tiempo tampoco la mueve.
    Frame(ctx, game);
    EXPECT_TRUE(game.TokenCell() == HexSample::TOKEN_START && game.Route().size() == steps);
    game.Advance(100.f);
    EXPECT_TRUE(!game.Moving() && game.TokenCell() == target);
    // Desde la casilla nueva el alcance cambia.
    const std::map<Hex, int> back = Cheapest(board, target);
    EXPECT_TRUE(game.MoveTo(HexSample::TOKEN_START) == (back.contains(HexSample::TOKEN_START) && back.at(HexSample::TOKEN_START) <= HexSample::MOVE_BUDGET));
    // Start repone ficha y cámara.
    game.SetCamera(HexSample::ZOOM_MAX, {50.f, 50.f});
    game.Start();
    EXPECT_TRUE(game.TokenCell() == HexSample::TOKEN_START && !game.Moving() && game.Zoom() == HexSample::ZOOM_START);
    EXPECT_TRUE(PickFailures(game, board) == 0);
    Leave(ctx, game);
  }

  // Rueda y teclas cambian el zoom de uno en uno.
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

  // Bytes de un archivo, vacío si no abre.
  std::optional<std::string> Bytes(const std::filesystem::path &file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
      return std::nullopt;
    }
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }

  // El build copia la apariencia pero no lo del jugador.
  void TestContent() {
    std::printf("content\n");
    const std::filesystem::path root = std::filesystem::path(AE_TEST_HEX_ROOT) / "Content";
    const auto copied = [&](const std::string &file) {
      const std::optional<std::string> source = Bytes(root / file);
      const std::optional<std::string> run = Bytes(std::filesystem::path("Content") / file);
      return source && run && *source == *run;
    };
    EXPECT_TRUE(copied("Slots/character-hexsample-guardia.json"));
    EXPECT_FALSE(copied("Save.json"));
    EXPECT_FALSE(copied("Slots/hexsample.json"));
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  const Board board = ReadBoard();
  TestCapabilities();
  TestContent();
  {
    // Ventana oculta, sin foco ni ratón.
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
