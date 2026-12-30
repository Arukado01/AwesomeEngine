#version 330

// Lo que manda Model.vert.
in vec3 vPosition;
in vec3 vNormal;
in vec2 vTexCoords;

out vec4 FragColor; // El color final del píxel

uniform vec3 uColor; // El color que recibe Draw
uniform sampler2D uDiffuse; // La imagen de la pieza
uniform vec3 uViewPosition; // Dónde está la cámara

// Los tipos de luz, mismo orden que LightType
#define LIGHT_DIRECTIONAL 0
#define LIGHT_POINT 1
#define LIGHT_SPOT 2

// Mismos datos y mismo orden que en Light.h
struct Light {
  vec3 color;
  int type;

  vec3 position;
  float intensity;

  vec3 direction;
  float range;
};

// Las luces de la escena, las llena SetLights
layout(std140) uniform Lights {
  int uLightCount; // Cuántas hay
  Light uLights[8]; // El mismo número que gMaxLights
};

// Cuánto suma una luz a este píxel
vec3 BlinnPhong(Light light, vec3 albedo, vec3 N, vec3 V, vec3 L, float factor) {
  vec3 H = normalize(L + V); // Justo en medio de L y V

  float diff = max(dot(N, L), 0.0); // 1 si mira a la luz, 0 si le da la espalda
  float spec = diff > 0.0 ? pow(max(dot(N, H), 0.0), 32.0) : 0.0; // El brillo, solo si le llega luz

  vec3 diffuse = albedo * diff * light.color;
  vec3 specular = spec * light.color * 0.3; // Sin albedo, el brillo es del color de la luz

  return (diffuse + specular) * (light.intensity * factor); // factor es cuánta luz llega hasta aquí
}

// Dirección y fuerza de la luz, según su tipo
vec3 ApplyLight(Light light, vec3 albedo, vec3 N, vec3 V) {
  // El sol alumbra igual en todas partes
  if (light.type == LIGHT_DIRECTIONAL) {
    vec3 L = normalize(-light.direction); // El menos la voltea, L apunta hacia la luz
    return BlinnPhong(light, albedo, N, V, L, 1.0);
  }

  vec3 toLight = light.position - vPosition;
  float dist = length(toLight); // A qué distancia está la luz
  vec3 L = toLight / dist;
  float factor = 1.0 / (1.0 + 0.09 * dist + 0.032 * dist * dist); // Más lejos, menos luz

  if (light.type == LIGHT_POINT) {
    factor *= clamp(1.0 - dist / light.range, 0.0, 1.0); // Al llegar a range se apaga del todo
    return BlinnPhong(light, albedo, N, V, L, factor);
  }

  // En Spot, range son grados, del centro al borde
  float outerCos = cos(radians(light.range)); // El borde, afuera no hay luz
  float innerCos = cos(radians(light.range * 0.8)); // De aquí hacia adentro alumbra completo
  float cosTheta = dot(L, normalize(-light.direction)); // Qué tan al centro está el píxel
  float cone = clamp((cosTheta - outerCos) / (innerCos - outerCos), 0.0, 1.0); // Entre los dos se suaviza

  return BlinnPhong(light, albedo, N, V, L, factor * cone);
}

// Corre una vez por píxel y dice de qué color es
void main() {
  // El color de la imagen por el de Draw, blanco no cambia nada
  vec3 albedo = texture(uDiffuse, vTexCoords).rgb * uColor;
  vec3 color = albedo * 0.1; // Luz mínima, para que la sombra no quede negra

  vec3 N = normalize(vNormal); // Hacia dónde mira la cara
  vec3 V = normalize(uViewPosition - vPosition); // Hacia dónde está la cámara

  // Suma lo de cada luz
  for (int i = 0; i < uLightCount; i++) {
    color += ApplyLight(uLights[i], albedo, N, V);
  }

  FragColor = vec4(color, 1.0); // 1.0 es sin transparencia
}
