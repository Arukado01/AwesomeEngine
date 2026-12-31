// Copyright (c) 2026 Carlos Cortina

#pragma once

#include <string>

// El cielo, seis imágenes alrededor de la cámara
struct Skybox {
  unsigned vao = 0; // Vacío, los vértices los pone Skybox.vert
  unsigned cubemap = 0; // Las seis imágenes en la GPU
};

namespace SkyboxLoader {
  bool Load(Skybox &skybox, const std::string &folder); // false si falta una imagen
}
