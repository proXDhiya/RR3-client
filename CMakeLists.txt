cmake_minimum_required(VERSION 3.25)
project(rr3-client VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wpedantic -Werror)

find_package(ZLIB REQUIRED)
find_package(GTest REQUIRED)

# platform: everything that depends on the operating system, one implementation per system
add_library(rr3-platform STATIC src/platform/linux/LinuxPlatform.cpp)
target_include_directories(rr3-platform PUBLIC src)

# gamefiles: the player's own copy of the game, checked before the game starts
add_library(rr3-gamefiles STATIC
  src/gamefiles/domain/ApkVersion.cpp
  src/gamefiles/domain/GameCheck.cpp
  src/gamefiles/application/CheckGame.cpp
  src/gamefiles/infrastructure/ZipArchive.cpp
  src/gamefiles/infrastructure/BinaryXml.cpp
  src/gamefiles/infrastructure/FolderGame.cpp)
target_include_directories(rr3-gamefiles PUBLIC src)
target_link_libraries(rr3-gamefiles PRIVATE ZLIB::ZLIB)

add_executable(rr3-client src/app/main.cpp)
target_link_libraries(rr3-client PRIVATE rr3-gamefiles rr3-platform)

enable_testing()
add_executable(rr3-client-tests
  tests/gamefiles/ApkVersionTest.cpp
  tests/gamefiles/BinaryXmlTest.cpp
  tests/gamefiles/ZipArchiveTest.cpp
  tests/gamefiles/GameCheckTest.cpp
  tests/gamefiles/TestApk.cpp)
target_include_directories(rr3-client-tests PRIVATE src tests)
target_link_libraries(rr3-client-tests PRIVATE rr3-gamefiles rr3-platform ZLIB::ZLIB GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(rr3-client-tests)
add_test(NAME architecture COMMAND sh ${CMAKE_SOURCE_DIR}/tests/architecture/check.sh ${CMAKE_SOURCE_DIR})
add_test(NAME game-folder-ignored COMMAND sh ${CMAKE_SOURCE_DIR}/tests/architecture/ignored.sh ${CMAKE_SOURCE_DIR})
