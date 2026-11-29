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
  // Tablero con el coste de entrada de cada casilla.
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

  // Disco de casillas con el mismo coste.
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

  // Comprueba que la ruta es continua y suma su coste.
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
  // En un empate gana el orden histórico.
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

  // Cada ruta es continua y suma su coste.
  {
    Board board = Disc(4, 1);
    for (auto &[hex, cost] : board.cells) {
      cost = 1 + ((hex.q * 2 + hex.r * 5) % 3 + 3) % 3; // costes de 1 a 3 sin restos negativos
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

  // La ruta rodea una casilla bloqueada.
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

  // Un destino aislado se rechaza.
  {
    Board board = Disc(2, 1);
    board.cells[{6, 6}] = 1;
    EXPECT_FALSE(WeightedSearch::FindPath({0, 0}, {6, 6}, board.Cost()).has_value());
    EXPECT_FALSE(WeightedSearch::Reachable({0, 0}, 100, board.Cost()).contains({6, 6}));
  }

  // Radio cero da solo el inicio.
  {
    const Board board = Disc(2, 1);
    const auto reachable = WeightedSearch::Reachable({0, 0}, 0, board.Cost());
    EXPECT_TRUE(reachable.size() == 1 && reachable.at({0, 0}) == 0);
    const auto self = WeightedSearch::FindPath({0, 0}, {0, 0}, board.Cost(), 0);
    EXPECT_TRUE((self && self->cells == std::vector<Hex>{{0, 0}} && self->cost == 0));
    EXPECT_FALSE(WeightedSearch::FindPath({0, 0}, {1, 0}, board.Cost(), 0).has_value());
    EXPECT_TRUE(WeightedSearch::Reachable({0, 0}, -1, board.Cost()).empty()); // presupuesto negativo
  }

  // El destino a coste 3 pide presupuesto 3.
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

  // Cada unidad tiene sus costes y su ruta.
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

  // Con coste cero la búsqueda termina.
  {
    const Board board = Disc(2, 0);
    const auto reachable = WeightedSearch::Reachable({0, 0}, 0, board.Cost());
    EXPECT_TRUE(reachable.size() == 19);
    for (const auto &[hex, cost] : reachable) {
      EXPECT_TRUE(cost == 0);
    }
  }

  // Un coste negativo cuenta como bloqueo.
  {
    Board board = Disc(2, 1);
    board.cells[{1, 0}] = -5;
    const auto reachable = WeightedSearch::Reachable({0, 0}, 10, board.Cost());
    EXPECT_FALSE(reachable.contains({1, 0}));
    for (const auto &[hex, cost] : reachable) {
      EXPECT_TRUE(cost >= 0);
    }
  }

  // En un mapa con huecos la ruta los rodea.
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

  // Un coste enorme no desborda el entero.
  {
    Board board = Disc(2, 1);
    board.cells[{1, 0}] = std::numeric_limits<int>::max();
    const auto result = WeightedSearch::Search({0, 0}, board.Cost());
    EXPECT_TRUE(result.cost.contains({1, 0}) && result.cost.at({1, 0}) == std::numeric_limits<int>::max());
    for (const auto &[hex, cost] : result.cost) {
      EXPECT_TRUE(cost >= 0);
    }
  }

  // Con datos incompletos no inventa rutas.
  {
    WeightedSearch::Result broken;
    broken.cost = {{{0, 0}, 0}, {{2, 0}, 2}}; // sin predecesores
    EXPECT_FALSE(WeightedSearch::Reconstruct(broken, {0, 0}, {2, 0}).has_value());
    EXPECT_FALSE(WeightedSearch::Reconstruct(broken, {0, 0}, {5, 5}).has_value());
    EXPECT_FALSE(WeightedSearch::Reconstruct(broken, {9, 9}, {2, 0}).has_value());
  }

  return TestSupport::Result();
}
