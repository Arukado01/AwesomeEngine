#include "Navigation/WeightedSearch.h"
#include "TestSupport.h"

#include <limits>
#include <map>
#include <set>
#include <vector>

using HexGrid::Hex;
using WeightedSearch::Path;
using WeightedSearch::StepCost;

namespace {
  // Tablero de prueba: casillas existentes con su coste de entrada; lo que no está no existe.
  struct Board {
    std::map<Hex, int> cells;
    std::set<Hex> blocked; // casillas que existen pero no se pueden pisar

    StepCost Cost() const {
      return [this](Hex, Hex to) -> std::optional<int> {
        const auto cell = cells.find(to);
        if (cell == cells.end() || blocked.contains(to)) {
          return std::nullopt;
        }
        return cell->second;
      };
    }
  };

  // Disco de casillas alrededor del origen, todas con el mismo coste.
  Board Disc(int radius, int cost) {
    Board board;
    for (int q = -radius; q <= radius; ++q) {
      for (int r = -radius; r <= radius; ++r) {
        if (HexGrid::Distance({0, 0}, {q, r}) <= radius) {
          board.cells[{q, r}] = cost;
        }
      }
    }
    return board;
  }

  // Recorre la ruta paso a paso: debe ser continua y su suma igual al coste que dio la búsqueda.
  bool Consistent(const Path &path, const StepCost &cost) {
    int sum = 0;
    for (std::size_t i = 1; i < path.cells.size(); ++i) {
      const auto step = cost(path.cells[i - 1], path.cells[i]);
      if (HexGrid::Distance(path.cells[i - 1], path.cells[i]) != 1 || !step) {
        return false;
      }
      sum += *step;
    }
    return sum == path.cost;
  }
} // namespace

int main() {
  // 1. Empate de dos rutas: gana la del orden histórico, y dos ejecuciones dan lo mismo.
  {
    const Board board = Disc(3, 1);
    const auto first = WeightedSearch::FindPath({0, 0}, {2, -1}, board.Cost());
    const auto second = WeightedSearch::FindPath({0, 0}, {2, -1}, board.Cost());
    EXPECT_TRUE(first.has_value());
    if (first && second) {
      EXPECT_TRUE((first->cells == std::vector<Hex>{{0, 0}, {1, -1}, {2, -1}}));
      EXPECT_TRUE(first->cost == 2);
      EXPECT_TRUE(first->cells == second->cells);
    }

    const auto other = WeightedSearch::FindPath({0, 0}, {-1, 2}, board.Cost()); // por (-1,1) o por (0,1)
    EXPECT_TRUE(other && (other->cells == std::vector<Hex>{{0, 0}, {-1, 1}, {-1, 2}}));
  }

  // 2. Cada casilla alcanzable tiene una ruta continua cuyo coste coincide con el registrado.
  {
    Board board = Disc(4, 1);
    for (auto &[hex, cost] : board.cells) {
      cost = 1 + ((hex.q * 2 + hex.r * 5) % 3 + 3) % 3; // costes 1..3 repartidos; el doble % evita restos negativos
    }
    board.blocked = {{1, 0}, {0, 1}, {-2, 2}};
    const auto result = WeightedSearch::Search({0, 0}, board.Cost(), 6);
    EXPECT_TRUE(result.cost.size() > 10);
    for (const auto &[hex, cost] : result.cost) {
      const auto path = WeightedSearch::Reconstruct(result, {0, 0}, hex);
      EXPECT_TRUE(path && path->cells.front() == Hex{} && path->cells.back() == hex);
      EXPECT_TRUE(path && path->cost == cost && cost <= 6 && Consistent(*path, board.Cost()));
    }
    for (const Hex wall : board.blocked) {
      EXPECT_FALSE(result.cost.contains(wall));
    }
  }

  // 3. Una casilla bloqueada obliga a rodear y la ruta nunca la pisa.
  {
    Board board = Disc(3, 1);
    board.blocked = {{1, 0}, {1, -1}};
    const auto path = WeightedSearch::FindPath({0, 0}, {2, -1}, board.Cost());
    EXPECT_TRUE(path && path->cost == 4 && Consistent(*path, board.Cost()));
    if (path) {
      for (const Hex hex : path->cells) {
        EXPECT_FALSE(board.blocked.contains(hex));
      }
    }
  }

  // 4. Una casilla aislada existe pero no se alcanza: el destino inaccesible se rechaza.
  {
    Board board = Disc(2, 1);
    board.cells[{6, 6}] = 1;
    EXPECT_FALSE(WeightedSearch::FindPath({0, 0}, {6, 6}, board.Cost()).has_value());
    EXPECT_FALSE(WeightedSearch::Reachable({0, 0}, 100, board.Cost()).contains({6, 6}));
  }

  // 5. Radio cero: solo la casilla de inicio, con coste cero.
  {
    const Board board = Disc(2, 1);
    const auto reachable = WeightedSearch::Reachable({0, 0}, 0, board.Cost());
    EXPECT_TRUE(reachable.size() == 1 && reachable.at({0, 0}) == 0);
    const auto self = WeightedSearch::FindPath({0, 0}, {0, 0}, board.Cost(), 0);
    EXPECT_TRUE((self && self->cells == std::vector<Hex>{{0, 0}} && self->cost == 0));
    EXPECT_FALSE(WeightedSearch::FindPath({0, 0}, {1, 0}, board.Cost(), 0).has_value());
    EXPECT_TRUE(WeightedSearch::Reachable({0, 0}, -1, board.Cost()).empty()); // presupuesto negativo
  }

  // 6. Presupuesto insuficiente: el destino a coste 3 no se alcanza con 2 y sí con 3.
  {
    const Board board = Disc(4, 1);
    EXPECT_FALSE(WeightedSearch::FindPath({0, 0}, {3, 0}, board.Cost(), 2).has_value());
    const auto path = WeightedSearch::FindPath({0, 0}, {3, 0}, board.Cost(), 3);
    EXPECT_TRUE(path && path->cost == 3);
    const auto reachable = WeightedSearch::Reachable({0, 0}, 2, board.Cost());
    EXPECT_TRUE(reachable.size() == 19); // disco de radio 2
    for (const auto &[hex, cost] : reachable) {
      EXPECT_TRUE(cost <= 2 && cost == HexGrid::Distance({0, 0}, hex));
    }
  }

  // 7. Costes por unidad: el bosque frena a la infantería y no al jinete, y cada uno elige su ruta.
  {
    Board board = Disc(4, 1);
    const std::set<Hex> forest = {{1, 0}, {2, 0}};
    const StepCost infantry = [&](Hex from, Hex to) -> std::optional<int> {
      const auto base = board.Cost()(from, to);
      return base ? std::optional<int>(forest.contains(to) ? 3 : *base) : std::nullopt;
    };
    const auto walk = WeightedSearch::FindPath({0, 0}, {3, 0}, infantry);
    const auto ride = WeightedSearch::FindPath({0, 0}, {3, 0}, board.Cost());
    EXPECT_TRUE(walk && walk->cost == 4 && Consistent(*walk, infantry));
    EXPECT_TRUE(ride && ride->cost == 3);
    if (walk && ride) {
      EXPECT_FALSE(walk->cells == ride->cells);
      for (const Hex hex : walk->cells) {
        EXPECT_FALSE(forest.contains(hex));
      }
    }
  }

  // 8. Coste cero permitido: la búsqueda termina y todo el disco queda a coste cero.
  {
    const Board board = Disc(2, 0);
    const auto reachable = WeightedSearch::Reachable({0, 0}, 0, board.Cost());
    EXPECT_TRUE(reachable.size() == 19);
    for (const auto &[hex, cost] : reachable) {
      EXPECT_TRUE(cost == 0);
    }
  }

  // 9. Un coste negativo no se admite: se trata como bloqueo y no aparecen distancias negativas.
  {
    Board board = Disc(2, 1);
    board.cells[{1, 0}] = -5;
    const auto reachable = WeightedSearch::Reachable({0, 0}, 10, board.Cost());
    EXPECT_FALSE(reachable.contains({1, 0}));
    for (const auto &[hex, cost] : reachable) {
      EXPECT_TRUE(cost >= 0);
    }
  }

  // 10. Mapa irregular con huecos: la ruta los rodea y sigue siendo coherente.
  {
    Board board = Disc(3, 1);
    board.cells.erase({1, -1});
    board.cells.erase({1, 0});
    board.cells.erase({0, 1});
    const auto path = WeightedSearch::FindPath({0, 0}, {2, 0}, board.Cost());
    EXPECT_TRUE(path && Consistent(*path, board.Cost()));
    if (path) {
      for (const Hex hex : path->cells) {
        EXPECT_TRUE(board.cells.contains(hex));
      }
    }
  }

  // 11. Un coste enorme no desborda el entero: lo que quedaría fuera de rango no se alcanza.
  {
    Board board = Disc(2, 1);
    board.cells[{1, 0}] = std::numeric_limits<int>::max();
    const auto result = WeightedSearch::Search({0, 0}, board.Cost());
    EXPECT_TRUE(result.cost.contains({1, 0}) && result.cost.at({1, 0}) == std::numeric_limits<int>::max());
    for (const auto &[hex, cost] : result.cost) {
      EXPECT_TRUE(cost >= 0);
    }
  }

  // 12. Reconstruir con datos incompletos no inventa rutas.
  {
    WeightedSearch::Result broken;
    broken.cost = {{{0, 0}, 0}, {{2, 0}, 2}}; // sin predecesores
    EXPECT_FALSE(WeightedSearch::Reconstruct(broken, {0, 0}, {2, 0}).has_value());
    EXPECT_FALSE(WeightedSearch::Reconstruct(broken, {0, 0}, {5, 5}).has_value());
    EXPECT_FALSE(WeightedSearch::Reconstruct(broken, {9, 9}, {2, 0}).has_value());
  }

  return TestSupport::Result();
}
