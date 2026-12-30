#version 330

// Los datos de cada vértice, en el mismo orden que en Mesh.cpp
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoords;

// Lo que le pasa a Model.frag, la GPU lo mezcla para cada píxel
out vec3 vPosition;
out vec3 vNormal;
out vec2 vTexCoords;

uniform mat4 uModel; // La matriz del Transform

// Las matrices de la cámara, las llena SetCamera
layout(std140) uniform Camera {
  mat4 uView;
  mat4 uProjection;
};

// Corre una vez por vértice y dice en qué lugar de la ventana va
void main() {
  vPosition = vec3(uModel * vec4(aPosition, 1.0)); // Del modelo al mundo
  vNormal = mat3(transpose(inverse(uModel))) * aNormal; // Gira con el modelo y sigue recta aunque lo estires
  vTexCoords = aTexCoords;

  // Del mundo a la ventana, visto desde la cámara
  gl_Position = uProjection * uView * vec4(vPosition, 1.0);
}
