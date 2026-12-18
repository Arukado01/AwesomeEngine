#pragma once

#include "Config/IslaConfig.h"

namespace Isla {
  // Acciones lógicas del juego; Start las enlaza a teclado y mando.
  enum Action {
    MoveLeft,
    MoveRight,
    MoveUp,
    MoveDown
  };

  // Comportamiento de ejemplo: mueve su objeto con las acciones y lo tiñe mientras está en una meta.
  class PlayerController : public DocumentWorld::Behavior {
  private:
    DocumentScene &scene; // da acceso a ctx y a los sonidos del nivel
    float speed; // parámetro "speed" del nivel, en píxeles por segundo
    SceneDocument::Color color{255, 255, 255, 255}; // el de su sprite al empezar, para devolvérselo al salir de la meta

  public:
    PlayerController(DocumentScene &scene, const DocumentWorld::Params &params);

    void Start(DocumentWorld &world, DocumentWorld::Instance &self) override;
    void Update(DocumentWorld &world, DocumentWorld::Instance &self, float deltaTime) override;
    void OnTriggerEnter(DocumentWorld &world, DocumentWorld::Instance &self, DocumentWorld::Instance &other) override;
    void OnTriggerExit(DocumentWorld &world, DocumentWorld::Instance &self, DocumentWorld::Instance &other) override;
  };
} // namespace Isla
