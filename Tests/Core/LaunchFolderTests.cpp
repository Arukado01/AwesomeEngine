#include "TestSupport.h"
#include "Utils/LaunchFolder.h"

#include <cstdlib>
#include <filesystem>
#include <system_error>

// Carpeta del ejecutable y cuándo entrar en ella.
int main() {
  namespace fs = std::filesystem;
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  const fs::path start = fs::current_path();

  // La ruta del ejecutable es absoluta y existe.
  const fs::path executable = LaunchFolder::Executable();
  EXPECT_TRUE(!executable.empty() && executable.is_absolute() && fs::is_regular_file(executable));
  EXPECT_TRUE(executable.stem() == "ae_launch_folder_tests");

  // Se va a la carpeta superior.
  std::error_code error;
  const fs::path elsewhere = executable.parent_path().parent_path();
  fs::current_path(elsewhere, error);
  EXPECT_TRUE(!error && !fs::equivalent(fs::current_path(), executable.parent_path()));

  // Sin la entrada al lado no cambia de carpeta.
  EXPECT_FALSE(LaunchFolder::EnterIfHolds("ae-no-such-entry"));
  EXPECT_TRUE(fs::equivalent(fs::current_path(), elsewhere));

  // Vacío o ruta absoluta no cambian de carpeta.
  EXPECT_FALSE(LaunchFolder::EnterIfHolds({}));
  EXPECT_FALSE(LaunchFolder::EnterIfHolds(executable));
  EXPECT_TRUE(fs::equivalent(fs::current_path(), elsewhere));

  // Con la entrada al lado entra en la carpeta.
  EXPECT_TRUE(LaunchFolder::EnterIfHolds(executable.filename()));
  EXPECT_TRUE(fs::equivalent(fs::current_path(), executable.parent_path()));
  EXPECT_TRUE(fs::is_regular_file(fs::current_path() / executable.filename()));

  // Ya en ella, entrar otra vez no cambia nada.
  EXPECT_TRUE(LaunchFolder::EnterIfHolds(executable.filename()));
  EXPECT_TRUE(fs::equivalent(fs::current_path(), executable.parent_path()));

  fs::current_path(start, error); // la prueba deja el directorio de trabajo como lo encontró
  return TestSupport::Result();
}
