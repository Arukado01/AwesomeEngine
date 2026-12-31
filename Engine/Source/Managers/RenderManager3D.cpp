// Copyright (c) 2026 Carlos Cortina

#include "Managers/RenderManager3D.h"
#include "Graphics/3D/Light.h"

// GLAD pone aquí todo su código, por eso va en un solo .cpp
#define GLAD_GL_IMPLEMENTATION
#include <glad/glad.h>

#include <SFML/Window/Context.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "Utils/Verify.h"

// Corre una sola vez, al arrancar el motor
RenderManager3D::RenderManager3D() {
  VERIFY(gladLoadGL(sf::Context::getFunction)); // Carga las funciones de OpenGL

  // Compila los shaders de los modelos y del cielo
  VERIFY(modelShader_.loadFromFile("Content/Shaders/Model.vert", "Content/Shaders/Model.frag"));
  VERIFY(skyboxShader_.loadFromFile("Content/Shaders/Skybox.vert", "Content/Shaders/Skybox.frag"));

  modelShader_.setUniform("uDiffuse", 0); // La imagen estará en la ranura 0
  skyboxShader_.setUniform("uSkybox", 0); // El cielo también

  const GLuint modelProgram = modelShader_.getNativeHandle(); // Su número en OpenGL
  const GLuint skyboxProgram = skyboxShader_.getNativeHandle();

  // Crea el buffer de la cámara, con espacio para dos matrices
  glGenBuffers(1, &cameraBuffer_);
  glBindBuffer(GL_UNIFORM_BUFFER, cameraBuffer_);
  glBufferData(GL_UNIFORM_BUFFER, 2 * sizeof(glm::mat4), nullptr, GL_DYNAMIC_DRAW);
  // Conecta el buffer y los dos shaders al mismo número, el 0
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, cameraBuffer_);
  glUniformBlockBinding(modelProgram, glGetUniformBlockIndex(modelProgram, "Camera"), 0);
  glUniformBlockBinding(skyboxProgram, glGetUniformBlockIndex(skyboxProgram, "Camera"), 0);

  // Crea el buffer para la cantidad y hasta 8 luces
  glGenBuffers(1, &lightsBuffer_);
  glBindBuffer(GL_UNIFORM_BUFFER, lightsBuffer_);
  glBufferData(GL_UNIFORM_BUFFER, alignof(Light) + gMaxLights * sizeof(Light), nullptr, GL_DYNAMIC_DRAW);
  // Usa el número 1, el 0 es de la cámara
  glBindBufferBase(GL_UNIFORM_BUFFER, 1, lightsBuffer_);
  glUniformBlockBinding(modelProgram, glGetUniformBlockIndex(modelProgram, "Lights"), 1);
}

// Prepara la GPU para dibujar en 3D
void RenderManager3D::Begin3D(const Camera &camera, const Skybox &skybox, std::span<const Light> lights) {
  SetCamera(camera);
  SetSkybox(skybox); // Va primero para quedar detrás de todo
  SetLights(lights);

  glGetIntegerv(GL_TEXTURE_BINDING_2D, &lastTexture_); // Guarda la textura del 2D
  glEnable(GL_DEPTH_TEST); // Lo que está cerca tapa lo que está lejos
  glClear(GL_DEPTH_BUFFER_BIT); // Borra las distancias del frame anterior

  glUseProgram(modelShader_.getNativeHandle()); // Desde aquí usa el shader de los modelos
}

// Copia las dos matrices de la cámara a la GPU
void RenderManager3D::SetCamera(const Camera &camera) {
  const GLsizeiptr size = sizeof(glm::mat4); // Lo que ocupa una matriz, 64 bytes
  glBindBuffer(GL_UNIFORM_BUFFER, cameraBuffer_);
  glBufferSubData(GL_UNIFORM_BUFFER, 0, size, glm::value_ptr(camera.GetViewMatrix())); // uView, desde el byte 0
  glBufferSubData(GL_UNIFORM_BUFFER, size, size, glm::value_ptr(camera.GetProjectionMatrix())); // uProjection, después de uView

  // Model.frag necesita la posición para calcular el brillo
  const glm::vec3 position = camera.transform.position;
  modelShader_.setUniform("uViewPosition", sf::Glsl::Vec3(position.x, position.y, position.z));
}

// Dibuja el cielo en toda la ventana
void RenderManager3D::SetSkybox(const Skybox &skybox) {
  glUseProgram(skyboxShader_.getNativeHandle());
  glBindTexture(GL_TEXTURE_CUBE_MAP, skybox.cubemap);
  glBindVertexArray(skybox.vao);
  glDrawArrays(GL_TRIANGLES, 0, 3); // Un solo triángulo
}

// Copia las luces a la GPU
void RenderManager3D::SetLights(std::span<const Light> lights) {
  const int count = std::min((int)lights.size(), gMaxLights); // De la novena en adelante no se usan
  glBindBuffer(GL_UNIFORM_BUFFER, lightsBuffer_);
  glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(int), &count); // uLightCount, desde el byte 0
  glBufferSubData(GL_UNIFORM_BUFFER, alignof(Light), count * sizeof(Light), lights.data()); // uLights, desde el byte 16
}

// Dibuja un modelo donde diga su Transform
void RenderManager3D::Draw(const Model &model, const Transform &transform, sf::Color color) {
  modelShader_.setUniform("uModel", sf::Glsl::Mat4(glm::value_ptr(transform.GetMatrix())));
  modelShader_.setUniform("uColor", sf::Glsl::Vec3(color.r, color.g, color.b) / 255.f); // El shader usa de 0 a 1, no de 0 a 255

  // Dibuja cada pieza con su imagen
  for (const Mesh &mesh : model.meshes) {
    // Sin material, queda la imagen de la pieza anterior
    if (mesh.materialIndex) {
      const Material &material = model.materials[*mesh.materialIndex];
      glBindTexture(GL_TEXTURE_2D, material.diffuse.getNativeHandle());
    }

    glBindVertexArray(mesh.vao); // Elige la pieza, su VAO sabe cómo leer los vértices
    glDrawArrays(GL_TRIANGLES, 0, mesh.vertexCount); // Cada tres vértices, un triángulo
  }
}

// Deja la GPU como estaba para que el 2D se vea bien
void RenderManager3D::End3D() {
  glBindVertexArray(0);
  glUseProgram(0);
  glBindTexture(GL_TEXTURE_2D, lastTexture_); // Le devuelve su textura al 2D

  glDisable(GL_DEPTH_TEST); // En 2D, lo último que se dibuja queda encima
}
