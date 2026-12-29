// Copyright (c) 2026 Carlos Cortina

#pragma once

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <optional>
#include <span>

struct Vertex {
  glm::vec3 position; // Indica donde está el punto en local space
  glm::vec3 normal; // Indica la dirección hacia la que esta orientada la superficie de ese punto
  glm::vec2 texCoords; // Coordenadas de textura que se usan para mapear
};

struct Mesh {
  unsigned vao; //Vertex Array Object (instrucciones para leer los datos; posición, normal, coordenadas de texturas)
  unsigned vbo; // Vertex Buffer Object (Los datos de los vertices)
  int vertexCount;
  std::optional<int> materialIndex;

  Mesh(std::span<const Vertex> vertices);
};
