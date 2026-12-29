// Copyright (c) 2026 Carlos Cortina

#include "Managers/RenderManager3D.h"

#define GLAD_GL_IMPLEMENTATION
#include <glad/glad.h>

#include <SFML/Window/Context.hpp>

#include "Utils/Verify.h"

RenderManager3D::RenderManager3D() {
  VERIFY(gladLoadGL(sf::Context::getFunction));
}

void RenderManager3D::Begin3D() {
  glEnable(GL_DEPTH_TEST);
  glClear(GL_DEPTH_BUFFER_BIT);
}

void RenderManager3D::End3D() {
  glDisable(GL_DEPTH_TEST);
}
