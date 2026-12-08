#include "Utils/LaunchFolder.h"

// El arranque del runner: el juego se sitúa en la carpeta de su ejecutable antes de leer Content/, y así arranca igual lanzado desde cualquier carpeta.
namespace {
  struct LaunchFolderEntry {
    // Solo si lleva su Content/ al lado: el ejecutable mínimo del motor no lo lleva y lee el del directorio de trabajo.
    LaunchFolderEntry() { LaunchFolder::EnterIfHolds("Content"); }
  };

  // gConfig lee Content/Config.json al construirse, antes de main: este objeto tiene que construirse antes que él.
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4073) // avisa de que el objeto se inicia con las bibliotecas, que es lo que se busca
#pragma init_seg(lib)
  const LaunchFolderEntry entry; // antes que los objetos globales del programa
#pragma warning(pop)
#else
  const LaunchFolderEntry entry __attribute__((init_priority(101))); // antes que los objetos globales sin prioridad
#endif
} // namespace
