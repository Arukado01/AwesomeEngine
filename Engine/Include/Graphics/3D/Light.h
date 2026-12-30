// Copyright (c) 2026 Carlos Cortina

#pragma once

#include <glm/vec3.hpp>

// Los tipos de luz, mismo orden que en Model.frag
enum class LightType {
  Directional, // El sol
  Point, // Un bombillo
  Spot // Una linterna
};

// Mismo orden que en Model.frag, en grupos de 16 bytes
struct alignas(16) Light {
  glm::vec3 color{1};
  LightType type{LightType::Directional};

  glm::vec3 position{0};
  float intensity{1}; // Qué tan fuerte alumbra

  glm::vec3 direction{0, -1, 0};
  float range{20}; // En Point es distancia, en Spot son grados
};

inline const int gMaxLights = 8; // El mismo número que en Model.frag
