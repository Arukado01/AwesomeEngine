#include "Utils/LaunchFolder.h"

// El juego arranca desde la carpeta de su ejecutable.
namespace {
  struct LaunchFolderEntry {
    // Solo si lleva su Content/ al lado.
    LaunchFolderEntry() { LaunchFolder::EnterIfHolds("Content"); }
  };

  // Se construye antes que gConfig.
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4073) // el objeto se inicia con las bibliotecas
#pragma init_seg(lib)
  const LaunchFolderEntry entry; // antes que los objetos globales del programa
#pragma warning(pop)
#else
  const LaunchFolderEntry entry __attribute__((init_priority(101))); // antes que los objetos globales sin prioridad
#endif
} // namespace
