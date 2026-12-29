// Copyright (c) 2026 Carlos Cortina

#include "Graphics/3D/Mesh.h"

#include <glad/glad.h>

// Sube los vértices a la GPU y anota cómo leerlos
Mesh::Mesh(std::span<const Vertex> vertices)
    : vertexCount((int)vertices.size()) {

  // Crea y activa el VAO, que guardará cómo leer los datos
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);

  // Crea y activa el VBO, que guardará los datos
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);

  // Copia los vértices de la RAM a la GPU
  glBufferData(GL_ARRAY_BUFFER, vertexCount * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);

  // Enciende las entradas del vertex shader, vienen apagadas
  glEnableVertexAttribArray(0); // Position
  glEnableVertexAttribArray(1); // Normal
  glEnableVertexAttribArray(2); // TextCoord

  // Indica dónde está cada dato dentro del vértice. Orden: entrada, cuántos números, tipo, normalizar, bytes que avanza, byte inicial
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, position)); // Empieza en el byte 0 y toma 3
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, normal)); // Empieza en el byte 12 y toma 3
  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, texCoords)); // Empieza en el byte 24 y toma 2

  // Suelta el VAO, lo anotado queda guardado
  glBindVertexArray(0);

  // Suelta el VBO, si queda activo SFML deja de dibujar
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}
