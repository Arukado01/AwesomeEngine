// Copyright (c) 2026 Carlos Cortina

#pragma once

#include <SFML/Graphics/Shader.hpp>

#include "Graphics/3D/Camera.h"
#include "Graphics/3D/Light.h"
#include "Graphics/3D/Model.h"

class RenderManager3D {
private:
  sf::Shader modelShader_; // Model.vert y Model.frag ya unidos

  unsigned cameraBuffer_; // Buffer de la GPU con las matrices de la cámara
  unsigned lightsBuffer_; // Buffer de la GPU con las luces
  int lastTexture_ = 0; // La textura que usaba el 2D

public:
  RenderManager3D();

  // Se usan en este orden: Begin3D, un Draw por cada modelo y End3D
  void Begin3D(const Camera &camera, std::span<const Light> lights); // Usa las primeras 8 luces
  void Draw(const Model &model, const Transform &transform, sf::Color color = sf::Color::White); // Blanco no cambia los colores
  void End3D();

private:
  void SetCamera(const Camera &camera); // La usa Begin3D
  void SetLights(std::span<const Light> lights); // También la usa Begin3D
};
