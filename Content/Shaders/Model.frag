#version 330

// Lo que manda Model.vert.
in vec3 vPosition;
in vec3 vNormal;
in vec2 vTexCoords;

out vec4 FragColor; // El color final del píxel

uniform vec3 uColor; // El color que recibe Draw
uniform sampler2D uDiffuse; // La imagen de la pieza

// Corre una vez por píxel y dice de qué color es
void main() {
  // El color de la imagen por el de Draw, blanco no cambia nada
  vec3 albedo = texture(uDiffuse, vTexCoords).rgb * uColor;

  FragColor = vec4(albedo, 1.0); // 1.0 es sin transparencia
}
