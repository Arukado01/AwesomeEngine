#pragma once
#include "Navigation/HexGrid.h"

#include <functional>
#include <map>
#include <optional>
#include <vector>

// Dijkstra determinista sobre hexágonos: el juego pone los costes y el motor el orden, el presupuesto y la ruta.
namespace WeightedSearch {
  // Coste de pasar de una casilla a su vecina; vacío si está bloqueada o no existe. Debe ser >= 0.
  using StepCost = std::function<std::optional<int>(HexGrid::Hex from, HexGrid::Hex to)>;

  struct Result {
    std::map<HexGrid::Hex, int> cost; // coste mínimo desde el inicio de cada casilla alcanzada
    std::map<HexGrid::Hex, HexGrid::Hex> previous; // casilla desde la que se llegó a cada una; el inicio no tiene
  };

  struct Path {
    std::vector<HexGrid::Hex> cells; // del inicio al destino, los dos incluidos
    int cost = 0; // suma de los costes de cada paso
  };

  // Explora desde start sin pasar del presupuesto; con target se detiene en cuanto su coste es definitivo.
  Result Search(HexGrid::Hex start, const StepCost &stepCost, std::optional<int> budget = std::nullopt,
                std::optional<HexGrid::Hex> target = std::nullopt);

  std::map<HexGrid::Hex, int> Reachable(HexGrid::Hex start, int budget, const StepCost &stepCost); // casillas al alcance y su coste
  std::optional<Path> FindPath(HexGrid::Hex start, HexGrid::Hex target, const StepCost &stepCost,
                               std::optional<int> budget = std::nullopt); // vacío si no se llega o no alcanza
  std::optional<Path> Reconstruct(const Result &result, HexGrid::Hex start, HexGrid::Hex target); // ruta a partir de los predecesores
} // namespace WeightedSearch
