#pragma once
#include "Navigation/HexGrid.h"

#include <functional>
#include <map>
#include <optional>
#include <vector>

// Dijkstra determinista sobre hexágonos.
namespace WeightedSearch {
  // Coste de pasar a una vecina, vacío si está bloqueada.
  using StepCost = std::function<std::optional<int>(HexGrid::Hex from, HexGrid::Hex to)>;

  struct Result {
    std::map<HexGrid::Hex, int> cost; // coste mínimo desde el inicio de cada casilla alcanzada
    std::map<HexGrid::Hex, HexGrid::Hex> previous; // casilla de la que se llegó
  };

  struct Path {
    std::vector<HexGrid::Hex> cells; // del inicio al destino, los dos incluidos
    int cost = 0; // suma de los costes de cada paso
  };

  // Explora desde start dentro del presupuesto.
  Result Search(HexGrid::Hex start, const StepCost &stepCost, std::optional<int> budget = std::nullopt,
                std::optional<HexGrid::Hex> target = std::nullopt);

  std::map<HexGrid::Hex, int> Reachable(HexGrid::Hex start, int budget, const StepCost &stepCost); // casillas al alcance y su coste
  std::optional<Path> FindPath(HexGrid::Hex start, HexGrid::Hex target, const StepCost &stepCost,
                               std::optional<int> budget = std::nullopt); // vacío si no se llega o no alcanza
  std::optional<Path> Reconstruct(const Result &result, HexGrid::Hex start, HexGrid::Hex target); // ruta a partir de los predecesores
} // namespace WeightedSearch
