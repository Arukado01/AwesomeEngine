// Copyright (c) 2026 Carlos Cortina

#include "Graphics/3D/Skybox.h"

#include <SFML/Graphics/Image.hpp>

#include <glad/glad.h>

#include "Utils/Log.h"

// Carga una imagen en una cara del cubo
static bool LoadFace(const std::string &filename, GLenum target) {
  sf::Image image;
  if (!image.loadFromFile(filename)) {
    LOG_ERROR("Failed to load cubemap face: {}", filename);
    return false;
  }

  // Copia los píxeles a la GPU
  const sf::Vector2u size = image.getSize();
  glTexImage2D(target, 0, GL_RGBA8, size.x, size.y, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.getPixelsPtr());

  return true;
}

// Carga las seis imágenes de una carpeta
bool SkyboxLoader::Load(Skybox &skybox, const std::string &folder) {
  glGenVertexArrays(1, &skybox.vao); // Se queda vacío, no hay vértices que guardar

  // Qué imagen va en cada cara
  const std::pair<std::string, GLenum> faces[] =
      {
          {"right.png", GL_TEXTURE_CUBE_MAP_POSITIVE_X},
          {"left.png", GL_TEXTURE_CUBE_MAP_NEGATIVE_X},
          {"top.png", GL_TEXTURE_CUBE_MAP_POSITIVE_Y},
          {"bottom.png", GL_TEXTURE_CUBE_MAP_NEGATIVE_Y},
          {"front.png", GL_TEXTURE_CUBE_MAP_POSITIVE_Z},
          {"back.png", GL_TEXTURE_CUBE_MAP_NEGATIVE_Z},
      };

  // Una sola textura con las seis caras
  glGenTextures(1, &skybox.cubemap);
  glBindTexture(GL_TEXTURE_CUBE_MAP, skybox.cubemap);

  for (const auto &[face, target] : faces) {
    if (!LoadFace(folder + '/' + face, target)) {
      return false; // Sin las seis no hay cielo
    }
  }

  // Suaviza la imagen al cambiarla de tamaño
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

  // Evita que se vean líneas entre las caras
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

  return true;
}
