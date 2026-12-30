// Copyright (c) 2026 Carlos Cortina

#include "Graphics/3D/Camera.h"

// Dice dónde queda cada punto del mundo, visto desde la cámara
glm::mat4 Camera::GetViewMatrix() const {
  // Se lee de derecha a izquierda: primero resta la posición y luego deshace el giro con conjugate
  // Mover va primero porque es el camino contrario de GetMatrix
  return glm::translate(glm::mat4(glm::conjugate(transform.rotation)), -transform.position);
}

// Pasa lo que ve la cámara a la pantalla, lo lejano queda más pequeño
glm::mat4 Camera::GetProjectionMatrix() const {
  // Orden: ángulo de arriba abajo, ancho / alto de la ventana (1 es cuadrada), lo más cerca y lo más lejos que se dibuja
  // LH significa que Z positivo va hacia adelante
  return glm::perspectiveLH(glm::radians(60.f), 1.f, 0.1f, 5000.f);
}
