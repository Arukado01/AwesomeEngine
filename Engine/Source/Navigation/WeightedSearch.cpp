#include "Navigation/WeightedSearch.h"

#include <algorithm>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

namespace WeightedSearch {
  Result Search(HexGrid::Hex start, const StepCost &stepCost, std::optional<int> budget,
                std::optional<HexGrid::Hex> target) {
    Result result;
    if (budget && *budget < 0) {
      return result; // sin presupuesto no cabe ni el inicio
    }

    // Cola de mínimos con desempate estable.
    using Entry = std::pair<int, HexGrid::Hex>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> frontier;
    result.cost[start] = 0;
    frontier.push({0, start});

    while (!frontier.empty()) {
      const auto [spent, current] = frontier.top();
      frontier.pop();
      if (target && current == *target) {
        break; // el primer coste que sale ya es el mínimo
      }
      if (spent != result.cost.at(current)) {
        continue; // entrada vieja
      }

      for (const HexGrid::Hex next : HexGrid::Neighbors(current)) {
        const std::optional<int> step = stepCost(current, next);
        if (!step || *step < 0 || *step > std::numeric_limits<int>::max() - spent) {
          continue; // salta casillas bloqueadas o sin coste válido
        }
        const int candidate = spent + *step;
        if (budget && candidate > *budget) {
          continue;
        }
        // En un empate se conserva el primer camino.
        if (const auto known = result.cost.find(next); known == result.cost.end() || candidate < known->second) {
          result.cost[next] = candidate;
          result.previous[next] = current;
          frontier.push({candidate, next});
        }
      }
    }
    return result;
  }

  std::map<HexGrid::Hex, int> Reachable(HexGrid::Hex start, int budget, const StepCost &stepCost) {
    return Search(start, stepCost, budget).cost;
  }

  std::optional<Path> FindPath(HexGrid::Hex start, HexGrid::Hex target, const StepCost &stepCost,
                               std::optional<int> budget) {
    return Reconstruct(Search(start, stepCost, budget, target), start, target);
  }

  std::optional<Path> Reconstruct(const Result &result, HexGrid::Hex start, HexGrid::Hex target) {
    const auto reached = result.cost.find(target);
    if (reached == result.cost.end() || !result.cost.contains(start)) {
      return std::nullopt; // destino inaccesible o resultado de otra búsqueda
    }

    Path path{{target}, reached->second};
    while (path.cells.back() != start) {
      const auto previous = result.previous.find(path.cells.back());
      if (previous == result.previous.end() || path.cells.size() > result.cost.size()) {
        return std::nullopt; // ruta incompleta
      }
      path.cells.push_back(previous->second);
    }
    std::ranges::reverse(path.cells);
    return path;
  }
} // namespace WeightedSearch
