// Copyright (c) 2026 Carlos Cortina

#include "Graphics/3D/Transform.h"

// Junta scale, rotation y position en una sola matriz, que coloca cada punto del modelo en el mundo
glm::mat4 Transform::GetMatrix() const {
  // Se lee de derecha a izquierda: primero escala, luego gira y al final mueve
  // Mover va de último porque siempre se gira alrededor del cero
  return glm::scale(glm::translate(glm::mat4(1), position) * glm::mat4(rotation), scale);
}

// Hacia dónde queda su derecha. Sin giro es X
glm::vec3 Transform::GetRight() const {
  return rotation * glm::vec3(1, 0, 0);
}

// Hacia dónde queda su arriba. Sin giro es Y
glm::vec3 Transform::GetUp() const {
  return rotation * glm::vec3(0, 1, 0);
}

// Hacia dónde mira. Sin giro es Z
glm::vec3 Transform::GetForward() const {
  return rotation * glm::vec3(0, 0, 1);
}
