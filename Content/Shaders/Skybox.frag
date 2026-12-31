#version 330

in vec3 vDirection; // Lo que manda Skybox.vert

out vec4 FragColor; // El color final del píxel

uniform samplerCube uSkybox; // Las seis imágenes

// Busca en el cubo el color que hay en esa dirección
void main() {
  FragColor = texture(uSkybox, normalize(vDirection));
}
