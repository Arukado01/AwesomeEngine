#include "TestSupport.h"
#include "Utils/LaunchFolder.h"

#include <cstdlib>
#include <filesystem>
#include <system_error>

// La carpeta del ejecutable: la prueba sabe cuál es la suya y, desde otro directorio de trabajo, solo entra en ella si tiene lo que se le pide.
int main() {
  namespace fs = std::filesystem;
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  const fs::path start = fs::current_path();

  // La ruta del ejecutable: absoluta, de un archivo que existe y con el nombre de esta prueba.
  const fs::path executable = LaunchFolder::Executable();
  EXPECT_TRUE(!executable.empty() && executable.is_absolute() && fs::is_regular_file(executable));
  EXPECT_TRUE(executable.stem() == "ae_launch_folder_tests");

  // La prueba se va a otra carpeta: la de arriba de la del ejecutable.
  std::error_code error;
  const fs::path elsewhere = executable.parent_path().parent_path();
  fs::current_path(elsewhere, error);
  EXPECT_TRUE(!error && !fs::equivalent(fs::current_path(), executable.parent_path()));

  // Sin lo que se pide junto al ejecutable, el directorio de trabajo no cambia.
  EXPECT_FALSE(LaunchFolder::EnterIfHolds("ae-no-such-entry"));
  EXPECT_TRUE(fs::equivalent(fs::current_path(), elsewhere));

  // Un nombre vacío o una ruta absoluta no son algo que esté «junto al ejecutable»: tampoco cambia.
  EXPECT_FALSE(LaunchFolder::EnterIfHolds({}));
  EXPECT_FALSE(LaunchFolder::EnterIfHolds(executable));
  EXPECT_TRUE(fs::equivalent(fs::current_path(), elsewhere));

  // Con ello al lado (aquí, el propio ejecutable), el directorio de trabajo pasa a ser su carpeta.
  EXPECT_TRUE(LaunchFolder::EnterIfHolds(executable.filename()));
  EXPECT_TRUE(fs::equivalent(fs::current_path(), executable.parent_path()));
  EXPECT_TRUE(fs::is_regular_file(fs::current_path() / executable.filename()));

  // Ya en ella, entrar otra vez no cambia nada.
  EXPECT_TRUE(LaunchFolder::EnterIfHolds(executable.filename()));
  EXPECT_TRUE(fs::equivalent(fs::current_path(), executable.parent_path()));

  fs::current_path(start, error); // la prueba deja el directorio de trabajo como lo encontró
  return TestSupport::Result();
}
