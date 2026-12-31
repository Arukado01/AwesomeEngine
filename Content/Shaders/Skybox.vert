#version 330

out vec3 vDirection; // Hacia dónde mira cada píxel

// Las mismas matrices de Model.vert
layout(std140) uniform Camera {
  mat4 uView;
  mat4 uProjection;
};

// Corre tres veces, una por vértice
void main() {
  // Un triángulo tan grande que tapa toda la ventana
  const vec2 triangle[3] = vec2[3](
      vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));

  gl_Position = vec4(triangle[gl_VertexID], 1.0, 1.0); // gl_VertexID es 0, 1 o 2

  // De la ventana al mundo, mat3 deja solo el giro de la cámara
  vDirection = mat3(transpose(uView)) * (inverse(uProjection) * gl_Position).xyz;
}
