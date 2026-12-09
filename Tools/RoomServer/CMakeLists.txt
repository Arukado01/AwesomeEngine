# ae-rooms, el punto de encuentro de las salas por internet (7C.2): C++20 y los sockets del sistema, sin SFML ni el motor.
# Dos formas: dentro del build del motor con AE_ENABLE_LAN=ON, o suelto para un servidor (cmake -S Tools/RoomServer -B build).
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  cmake_minimum_required(VERSION 3.25)
  project(AeRooms CXX)
  set(AE_ROOMS_STANDALONE ON)
  set(AE_ROOMS_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../..")
  # Suelto: el protocolo y el SHA-256 del motor se compilan aquí mismo, sin bajar nada.
  add_library(ae_room_protocol STATIC "${AE_ROOMS_ENGINE_DIR}/Engine/Source/Network/RoomProtocol.cpp")
  target_include_directories(ae_room_protocol PUBLIC "${AE_ROOMS_ENGINE_DIR}/Engine/Include")
  target_compile_features(ae_room_protocol PUBLIC cxx_std_20)
  add_library(ae_sha256 STATIC "${AE_ROOMS_ENGINE_DIR}/Engine/Source/Utils/Sha256.cpp")
  target_include_directories(ae_sha256 PUBLIC "${AE_ROOMS_ENGINE_DIR}/Engine/Include")
  target_compile_features(ae_sha256 PUBLIC cxx_std_20)
  foreach(target IN ITEMS ae_room_protocol ae_sha256)
    if(MSVC)
      target_compile_options(${target} PRIVATE /W4 /utf-8)
    else()
      target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
  endforeach()
else()
  set(AE_ROOMS_STANDALONE OFF)
  set(AE_ROOMS_ENGINE_DIR "${PROJECT_SOURCE_DIR}")
endif()

add_library(ae_room_server STATIC
    Source/Cli.cpp
    Source/Server.cpp
    Source/Sockets.cpp
    Source/System.cpp
)
target_include_directories(ae_room_server
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/Include
)
target_compile_features(ae_room_server PUBLIC cxx_std_20)
target_link_libraries(ae_room_server
    PUBLIC ae_room_protocol
    PRIVATE ae_sha256
)
if(WIN32)
  # Sockets, el azar del sistema y la memoria del proceso; nada más de Windows.
  target_link_libraries(ae_room_server PUBLIC ws2_32 PRIVATE bcrypt psapi)
endif()
if(MSVC)
  target_compile_options(ae_room_server PRIVATE /W4 /utf-8)
else()
  target_compile_options(ae_room_server PRIVATE -Wall -Wextra)
endif()

add_executable(ae-rooms Source/Main.cpp)
target_link_libraries(ae-rooms PRIVATE ae_room_server)
if(MSVC)
  target_compile_options(ae-rooms PRIVATE /W4 /utf-8)
else()
  target_compile_options(ae-rooms PRIVATE -Wall -Wextra)
endif()
# Junto a los ejecutables del build, como ae-project.
set_target_properties(ae-rooms PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

# Suelto, con sus pruebas si el árbol las trae: las mismas que el build del motor, para comprobar el servidor en Linux.
if(AE_ROOMS_STANDALONE)
  include(CTest)
  set(AE_ROOMS_TESTS "${AE_ROOMS_ENGINE_DIR}/Tests")
  if(BUILD_TESTING AND EXISTS "${AE_ROOMS_TESTS}/RoomServer/ServerTests.cpp")
    foreach(suite IN ITEMS protocol server cli)
      if(suite STREQUAL "protocol")
        set(source "${AE_ROOMS_TESTS}/Network/RoomProtocolTests.cpp")
        set(name network.room_protocol)
      elseif(suite STREQUAL "server")
        set(source "${AE_ROOMS_TESTS}/RoomServer/ServerTests.cpp")
        set(name network.room_server)
      else()
        set(source "${AE_ROOMS_TESTS}/RoomServer/CliTests.cpp")
        set(name tools.room_server_cli)
      endif()
      add_executable(ae_room_${suite}_tests ${source})
      target_include_directories(ae_room_${suite}_tests PRIVATE "${AE_ROOMS_TESTS}")
      target_link_libraries(ae_room_${suite}_tests PRIVATE ae_room_server)
      if(MSVC)
        target_compile_options(ae_room_${suite}_tests PRIVATE /W4 /utf-8)
      else()
        target_compile_options(ae_room_${suite}_tests PRIVATE -Wall -Wextra)
      endif()
      add_test(NAME ${name} COMMAND ae_room_${suite}_tests)
      set_tests_properties(${name} PROPERTIES LABELS "lan;headless" TIMEOUT 300)
    endforeach()
    add_test(NAME network.room_server.detects_failure COMMAND ae_room_server_tests)
    set_tests_properties(network.room_server.detects_failure PROPERTIES
        ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
        WILL_FAIL TRUE
        LABELS "lan;headless;negative"
    )
  endif()
endif()
