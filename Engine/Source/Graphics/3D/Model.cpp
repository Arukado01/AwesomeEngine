// Copyright (c) 2026 Carlos Cortina

#include "Graphics/3D/Model.h"

#include <tiny_obj_c.h>
#include <glm/gtc/type_ptr.hpp>

#include <filesystem>
#include <span>

#include "Utils/Log.h"

// Arma un vértice con su posición, su normal y su textura
static Vertex BuildVertex(const tobj_attrib_f &attrib, const tobj_index &index) {
  Vertex vertex{};

  // attrib guarda los números del archivo en filas, sin separar un vértice de otro
  // index dice cuál tomar, no en qué casilla empieza
  // Ej. un plano de 4 vértices son 12 números [-1, -1, 0,   1, -1, 0,   1, 1, 0,   -1, 1, 0]
  // Cada posición ocupa 3 casillas (x, y, z), así que el tercer vértice (índice 2) empieza en la 3 * 2 = 6
  vertex.position = glm::make_vec3(&attrib.vertices.ptr[3 * index.vertex_index]);

  // Si el índice es -1, el archivo no trae normal
  if (index.normal_index >= 0) {
    vertex.normal = glm::make_vec3(&attrib.normals.ptr[3 * index.normal_index]); // Cada normal también ocupa 3 (x, y, z)
  }

  // La textura solo tiene 2 números (u, v): se multiplica por 2 y se usa make_vec2
  if (index.texcoord_index >= 0) {
    vertex.texCoords = glm::make_vec2(&attrib.texcoords.ptr[2 * index.texcoord_index]);
    vertex.texCoords.y = 1 - vertex.texCoords.y; // En el .obj el 0 está abajo, en SFML está arriba
  }

  // Voltea la X para que el modelo no salga en espejo
  vertex.position.x *= -1;
  vertex.normal.x *= -1;

  return vertex;
}

// Arma una pieza del modelo con todos sus vértices
static Mesh BuildMesh(const tobj_attrib_f &attrib, const tobj_shape_f &shape) {
  std::vector<Vertex> vertices;

  vertices.reserve(shape.mesh.num_indices); // Aparta el espacio de una vez

  // Crea un vértice por cada índice, span permite recorrer el puntero como un vector
  for (const auto &index : std::span(shape.mesh.indices, shape.mesh.num_indices)) {
    vertices.push_back(BuildVertex(attrib, index));
  }

  Mesh mesh(vertices); // Aquí los vértices pasan a la GPU

  // Guarda qué material usa la pieza, -1 significa ninguno
  if (shape.mesh.num_faces > 0 && shape.mesh.material_ids[0] >= 0) {
    mesh.materialIndex = shape.mesh.material_ids[0];
  }

  return mesh;
}

// Carga una imagen y la prepara para usarla en 3D
static sf::Texture BuildTexture(const std::string &filename) {
  sf::Texture texture;

  // Si no la puede leer, avisa y devuelve una textura vacía
  if (!texture.loadFromFile(filename)) {
    LOG_ERROR("Failed to load texture: {}", filename);
    return {};
  }

  texture.setSmooth(true); // Evita que se vea pixelada de cerca

  // Crea copias más pequeñas para cuando se ve de lejos
  if (!texture.generateMipmap()) {
    LOG_WARNING("Failed to generate mipmaps for texture: {}", filename);
  }

  return texture;
}

// Arma un material
static Material BuildMaterial(const tobj_material_f &data, const std::string &directory) {
  Material material;
  const std::string texture = data.diffuse_texname; // Nombre de la imagen, vacío si no tiene

  // La imagen se busca a partir de la carpeta del modelo
  if (!texture.empty()) {
    material.diffuse = BuildTexture(directory + '/' + texture);
  }

  return material;
}

// Lee un archivo .obj y llena el modelo con sus piezas y materiales
bool ModelLoader::Load(Model &model, const std::string &filename) {
  tobj_scene_f scene{}; // Aquí queda todo lo leído del archivo
  tobj_diag diag{}; // Aquí quedan los avisos y errores
  const tobj_load_config config = tobj_default_config(); // Convierte las caras en triángulos

  // La librería lee el .obj y su .mtl. Llena scene
  const tobj_result result = tobj_load_obj_from_file_f(&scene, filename.c_str(), &config, &diag);

  // Si falla, lo escribe en el log y no carga nada
  if (result != TOBJ_OK) {
    LOG_ERROR("Failed to load OBJ: {} ({})", filename, diag.err ? diag.err : tobj_result_string(result));
    tobj_diag_free(&diag, nullptr);
    return false;
  }

  // Un aviso no impide cargar el modelo
  if (diag.warn) {
    LOG_WARNING("OBJ warning: {} ({})", filename, diag.warn);
  }

  // Una vez se analiza el archivo, calculamos el directorio del archivo obj
  const std::string directory = std::filesystem::path(filename).parent_path().string();

  // Agrega cada material del archivo
  for (const auto &data : std::span(scene.materials, scene.num_materials)) {
    model.materials.push_back(BuildMaterial(data, directory));
  }

  // Agrega cada forma del archivo
  for (const auto &shape : std::span(scene.shapes, scene.num_shapes)) {
    model.meshes.push_back(BuildMesh(scene.attrib, shape));
  }

  // Libera la memoria de la librería
  tobj_scene_free_f(&scene);
  tobj_diag_free(&diag, nullptr);

  return true;
}
