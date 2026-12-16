cmake_minimum_required(VERSION 3.25)
project(rr3-client VERSION 0.1.0 LANGUAGES C CXX)
# the pre-release label (alpha.1, beta.2, rc.1), empty for a final release
set(RR3_PRERELEASE "alpha.1")
if(RR3_PRERELEASE)
  set(RR3_RELEASE "${PROJECT_VERSION}-${RR3_PRERELEASE}")
else()
  set(RR3_RELEASE "${PROJECT_VERSION}")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# every executable is position independent (PIE), so the system can randomize where it loads
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
include(CheckPIESupported)
check_pie_supported()

include(FetchContent)

find_package(ZLIB REQUIRED)
find_package(Boost 1.57 REQUIRED)
find_package(OpenSSL REQUIRED)

# dynarmic: the ARM64 JIT of the engine (azahar-emu fork), pinned, with its bundled externals
set(DYNARMIC_USE_BUNDLED_EXTERNALS ON CACHE BOOL "" FORCE)
set(DYNARMIC_TESTS OFF CACHE BOOL "" FORCE)
set(DYNARMIC_FRONTENDS A64 CACHE STRING "" FORCE)
set(DYNARMIC_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(dynarmic
  GIT_REPOSITORY https://github.com/azahar-emu/dynarmic.git
  GIT_TAG a46601580d5512d324104f985b5f0209dc980ddc
  GIT_SUBMODULES_RECURSE ON
  SYSTEM)

# GoogleTest, pinned
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_Declare(googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.15.2
  SYSTEM)

# SDL2: the game's window, its OpenGL ES context (through the system's EGL) and input, pinned
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(sdl2
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG release-2.30.9
  SYSTEM)

# nlohmann/json: the game's JSON settings files, pinned
FetchContent_Declare(json
  URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
  URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
  SYSTEM)


# FreeType and HarfBuzz: the game's text, measured and drawn on the same pixels on every PC, pinned
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
FetchContent_Declare(freetype
  GIT_REPOSITORY https://github.com/freetype/freetype.git
  GIT_TAG 0a0221a1347e2f1e07c395263540026e9a0aa7c7 # VER-2-14-3
  SYSTEM)
# stb_image: the pictures the game hands over to decode (avatars, downloaded images), pinned
FetchContent_Declare(stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG 6b5799bae8a1fe3792691ef4b72ae26434c3e799
  SYSTEM)
FetchContent_Declare(harfbuzz
  GIT_REPOSITORY https://github.com/harfbuzz/harfbuzz.git
  GIT_TAG 56feae4035bdd48f62ba2b8d8c16232d4d89b3a4 # 14.2.1
  SYSTEM)

FetchContent_MakeAvailable(dynarmic googletest json freetype)
FetchContent_GetProperties(stb)
if(NOT stb_POPULATED)
  FetchContent_Populate(stb)
endif()
add_library(rr3-stb INTERFACE)
target_include_directories(rr3-stb SYSTEM INTERFACE ${stb_SOURCE_DIR})
FetchContent_GetProperties(harfbuzz)
if(NOT harfbuzz_POPULATED)
  FetchContent_Populate(harfbuzz)
endif()
# HarfBuzz as one amalgamated source on the fetched FreeType
add_library(rr3-harfbuzz STATIC ${harfbuzz_SOURCE_DIR}/src/harfbuzz.cc)
target_include_directories(rr3-harfbuzz SYSTEM PUBLIC ${harfbuzz_SOURCE_DIR}/src)
target_compile_definitions(rr3-harfbuzz PRIVATE HAVE_FREETYPE=1)
target_link_libraries(rr3-harfbuzz PUBLIC freetype)
set_target_properties(rr3-harfbuzz PROPERTIES POSITION_INDEPENDENT_CODE ON)

# the window needs the X11 extension headers (BUILDING.md): without them the client builds without it
find_path(RR3_XEXT_HEADER X11/extensions/Xext.h)
if(RR3_XEXT_HEADER)
  FetchContent_MakeAvailable(sdl2)
  set(RR3_WINDOW ON)
else()
  message(WARNING "X11 extension headers missing: the client is built without its game window")
  set(RR3_WINDOW OFF)
endif()

# the client's own code: every warning is an error (the fetched libraries keep their own flags)
set(RR3_WARNINGS -Wall -Wextra -Wpedantic -Werror)
# hardening of the client's own code: stack protection, checked libc calls in optimized builds,
# bounds checks of the standard library in debug builds
set(RR3_HARDENING -fstack-protector-strong -fstack-clash-protection
  "$<$<NOT:$<CONFIG:Debug>>:-U_FORTIFY_SOURCE;-D_FORTIFY_SOURCE=3>"
  "$<$<CONFIG:Debug>:-D_GLIBCXX_ASSERTIONS>")
# hardening of the executables: relocations read only once loaded
set(RR3_LINK_HARDENING -Wl,-z,relro,-z,now)

# platform: everything that depends on the operating system, one implementation per system
add_library(rr3-platform STATIC
  src/platform/linux/LinuxPlatform.cpp src/platform/linux/LinuxMemory.cpp src/platform/linux/LinuxFiles.cpp
  src/platform/linux/LinuxNetwork.cpp
  src/platform/linux/BeastHttp.cpp
  src/platform/linux/AsioLoopback.cpp
  src/platform/linux/LinuxSecrets.cpp
  src/platform/linux/FileSecrets.cpp
  src/platform/linux/LinuxProcess.cpp)
target_compile_options(rr3-platform PRIVATE ${RR3_WARNINGS} ${RR3_HARDENING})
target_link_libraries(rr3-platform PRIVATE Boost::boost OpenSSL::SSL OpenSSL::Crypto nlohmann_json::nlohmann_json)
target_include_directories(rr3-platform PUBLIC src)
# the desktop's keyring for sign-in tokens (BUILDING.md): without libsecret a file only the player can read
find_package(PkgConfig)
if(PkgConfig_FOUND)
  pkg_check_modules(LIBSECRET IMPORTED_TARGET libsecret-1)
endif()
if(LIBSECRET_FOUND)
  target_sources(rr3-platform PRIVATE src/platform/linux/SecretServiceSecrets.cpp)
  target_link_libraries(rr3-platform PRIVATE PkgConfig::LIBSECRET)
  set(RR3_KEYRING_DEPENDS ", libsecret-1-0")
else()
  message(WARNING "libsecret-1-dev missing: sign-in tokens are kept in a file only the player can read")
  target_sources(rr3-platform PRIVATE src/platform/linux/NoSecretService.cpp)
  set(RR3_KEYRING_DEPENDS "")
endif()
if(RR3_WINDOW)
  target_sources(rr3-platform PRIVATE src/platform/linux/SdlWindow.cpp src/platform/linux/SdlAudio.cpp)
  target_link_libraries(rr3-platform PRIVATE SDL2::SDL2-static)
  target_compile_definitions(rr3-platform PUBLIC RR3_WINDOW=1)
else()
  target_sources(rr3-platform PRIVATE src/platform/linux/NoAudio.cpp)
endif()

# gamefiles: the player's own copy of the game, checked before the game starts
add_library(rr3-gamefiles STATIC
  src/gamefiles/domain/ApkVersion.cpp
  src/gamefiles/domain/GameCheck.cpp
  src/gamefiles/domain/StandIns.cpp
  src/gamefiles/domain/EventDates.cpp
  src/gamefiles/domain/EventArt.cpp
  src/gamefiles/application/CheckGame.cpp
  src/gamefiles/infrastructure/ZipArchive.cpp
  src/gamefiles/infrastructure/BinaryXml.cpp
  src/gamefiles/infrastructure/FolderGame.cpp
  src/gamefiles/infrastructure/UnpackResources.cpp
  src/gamefiles/infrastructure/Md5.cpp
  src/gamefiles/infrastructure/AssetCache.cpp
  src/gamefiles/infrastructure/StandInFiles.cpp
  src/gamefiles/infrastructure/GameCipher.cpp
  src/gamefiles/infrastructure/EventOverlay.cpp
  src/gamefiles/infrastructure/Tweaks.cpp)
target_compile_options(rr3-gamefiles PRIVATE ${RR3_WARNINGS} ${RR3_HARDENING})
target_include_directories(rr3-gamefiles PUBLIC src)
target_link_libraries(rr3-gamefiles PRIVATE ZLIB::ZLIB nlohmann_json::nlohmann_json)

# engine: the game's ARM64 libraries loaded and run on the host
add_library(rr3-engine STATIC
  src/engine/loader/Elf.cpp
  src/engine/cpu/DynarmicCpu.cpp
  src/engine/runtime/Runtime.cpp
  src/engine/runtime/Android.cpp
  src/engine/runtime/AndroidPaths.cpp
  src/engine/runtime/Memo.cpp
  src/engine/runtime/gles/Gles.cpp
  src/engine/runtime/gles/Frames.cpp
  src/engine/runtime/libc/Files.cpp
  src/engine/runtime/libc/Descriptors.cpp
  src/engine/runtime/libc/Stdio.cpp
  src/engine/runtime/libc/Strings.cpp
  src/engine/runtime/libc/Memory.cpp
  src/engine/runtime/libc/Math.cpp
  src/engine/runtime/libc/Startup.cpp
  src/engine/runtime/libc/Format.cpp
  src/engine/runtime/libc/Threads.cpp
  src/engine/runtime/libc/Syscalls.cpp
  src/engine/runtime/libc/Locale.cpp
  src/engine/runtime/libc/Process.cpp
  src/engine/runtime/libc/Time.cpp
  src/engine/runtime/libc/Signals.cpp
  src/engine/runtime/libc/Jumps.cpp
  src/engine/runtime/libc/Scan.cpp
  src/engine/runtime/libc/Dynamic.cpp
  src/engine/runtime/libc/Addresses.cpp
  src/engine/runtime/libc/Network.cpp
  src/engine/runtime/libc/OpenSl.cpp
  src/engine/jni/Java.cpp
  src/engine/jni/Jni.cpp
  src/engine/jni/classes/Language.cpp
  src/engine/jni/classes/Game.cpp
  src/engine/jni/classes/Collections.cpp
  src/engine/jni/classes/Glu.cpp
  src/engine/jni/classes/Nimble.cpp
  src/engine/jni/classes/Text.cpp
  src/engine/jni/classes/CloudCell.cpp
  src/engine/application/LoadGame.cpp
  src/engine/application/StartGame.cpp
  src/engine/text/Font.cpp)
target_compile_options(rr3-engine PRIVATE ${RR3_WARNINGS} ${RR3_HARDENING})
target_include_directories(rr3-engine PUBLIC src)
target_link_libraries(rr3-engine PUBLIC rr3-platform PRIVATE dynarmic atomic nlohmann_json::nlohmann_json rr3-harfbuzz freetype rr3-stb)

# offline: the game's online services answered on the player's PC (play with no server)
add_library(rr3-offline STATIC src/offline/Envelope.cpp src/offline/OfflineServer.cpp)
target_compile_options(rr3-offline PRIVATE ${RR3_WARNINGS} ${RR3_HARDENING})
target_include_directories(rr3-offline PUBLIC src)
target_link_libraries(rr3-offline PUBLIC ZLIB::ZLIB PRIVATE nlohmann_json::nlohmann_json)

# saves: a profile's progress kept in step with the server
add_library(rr3-saves STATIC src/saves/domain/SaveSet.cpp src/saves/application/SaveSync.cpp)
target_compile_options(rr3-saves PRIVATE ${RR3_WARNINGS} ${RR3_HARDENING})
target_include_directories(rr3-saves PUBLIC src)
target_link_libraries(rr3-saves PUBLIC rr3-platform ZLIB::ZLIB PRIVATE nlohmann_json::nlohmann_json)

# diagnostics: a session folder for every game start
add_library(rr3-diagnostics STATIC src/diagnostics/SessionLog.cpp src/diagnostics/Telemetry.cpp)
target_compile_options(rr3-diagnostics PRIVATE ${RR3_WARNINGS} ${RR3_HARDENING})
target_include_directories(rr3-diagnostics PUBLIC src)
target_link_libraries(rr3-diagnostics PUBLIC rr3-platform PRIVATE nlohmann_json::nlohmann_json)

# bridge: the game's online calls to the chosen RR3-server
add_library(rr3-bridge STATIC src/bridge/ServerBridge.cpp src/bridge/TokenSource.cpp src/bridge/Jwt.cpp)
target_compile_options(rr3-bridge PRIVATE ${RR3_WARNINGS} ${RR3_HARDENING})
target_include_directories(rr3-bridge PUBLIC src)
target_link_libraries(rr3-bridge PUBLIC rr3-offline rr3-platform PRIVATE nlohmann_json::nlohmann_json)

# launcher: the native desktop app (Qt Quick) that chooses a server, signs in and plays
add_library(rr3-launcher-core STATIC src/launcher/domain/Profile.cpp src/launcher/application/Accounts.cpp
  src/launcher/application/Pkce.cpp src/launcher/infrastructure/ProfileStore.cpp)
target_compile_options(rr3-launcher-core PRIVATE ${RR3_WARNINGS} ${RR3_HARDENING})
target_include_directories(rr3-launcher-core PUBLIC src)
target_link_libraries(rr3-launcher-core PUBLIC rr3-platform rr3-bridge PRIVATE OpenSSL::Crypto nlohmann_json::nlohmann_json)

find_package(Qt6 6.4 COMPONENTS Quick QuickControls2 Widgets Network OPTIONAL_COMPONENTS)
if(Qt6Quick_FOUND AND Qt6QuickControls2_FOUND AND Qt6Widgets_FOUND AND Qt6Network_FOUND)
  qt_standard_project_setup()
  set_source_files_properties(src/launcher/ui/qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
  foreach(page Btn Card CardHead CareersPage Chip Field FileViewerDialog FocusRing HelpPage HomePage Icon IconBtn Kpi LineChart LogsPage Main ModalDialog NavItem PageHeader PerformancePage ScrollBarH ScrollBarV Section Segmented SelectBox SettingRow SettingsPage SliderBar TextViewer Theme Toggle ToolTipBubble WheelScroll)
    set_source_files_properties(src/launcher/ui/qml/${page}.qml PROPERTIES QT_RESOURCE_ALIAS ${page}.qml)
  endforeach()
  qt_add_executable(rr3-launcher src/launcher/ui/main.cpp src/launcher/ui/Backend.cpp)
  qt_add_qml_module(rr3-launcher URI Rr3Launcher VERSION 1.0
    QML_FILES
    src/launcher/ui/qml/Btn.qml
    src/launcher/ui/qml/Card.qml
    src/launcher/ui/qml/CardHead.qml
    src/launcher/ui/qml/CareersPage.qml
    src/launcher/ui/qml/Chip.qml
    src/launcher/ui/qml/Field.qml
    src/launcher/ui/qml/FileViewerDialog.qml
    src/launcher/ui/qml/FocusRing.qml
    src/launcher/ui/qml/HelpPage.qml
    src/launcher/ui/qml/HomePage.qml
    src/launcher/ui/qml/Icon.qml
    src/launcher/ui/qml/IconBtn.qml
    src/launcher/ui/qml/Kpi.qml
    src/launcher/ui/qml/LineChart.qml
    src/launcher/ui/qml/LogsPage.qml
    src/launcher/ui/qml/Main.qml
    src/launcher/ui/qml/ModalDialog.qml
    src/launcher/ui/qml/NavItem.qml
    src/launcher/ui/qml/PageHeader.qml
    src/launcher/ui/qml/PerformancePage.qml
    src/launcher/ui/qml/ScrollBarH.qml
    src/launcher/ui/qml/ScrollBarV.qml
    src/launcher/ui/qml/Section.qml
    src/launcher/ui/qml/Segmented.qml
    src/launcher/ui/qml/SelectBox.qml
    src/launcher/ui/qml/SettingRow.qml
    src/launcher/ui/qml/SettingsPage.qml
    src/launcher/ui/qml/SliderBar.qml
    src/launcher/ui/qml/TextViewer.qml
    src/launcher/ui/qml/Theme.qml
    src/launcher/ui/qml/Toggle.qml
    src/launcher/ui/qml/ToolTipBubble.qml
    src/launcher/ui/qml/WheelScroll.qml
    RESOURCES
    src/launcher/ui/docs/01-getting-started.md
    src/launcher/ui/docs/02-installing.md
    src/launcher/ui/docs/03-game-data.md
    src/launcher/ui/docs/04-playing.md
    src/launcher/ui/docs/05-careers.md
    src/launcher/ui/docs/06-playing-online.md
    src/launcher/ui/docs/07-backups.md
    src/launcher/ui/docs/08-export-import.md
    src/launcher/ui/docs/09-settings.md
    src/launcher/ui/docs/10-performance.md
    src/launcher/ui/docs/11-logs.md
    src/launcher/ui/docs/12-troubleshooting.md
    src/launcher/ui/docs/13-files-and-commands.md
    RESOURCE_PREFIX /)
  target_compile_options(rr3-launcher PRIVATE ${RR3_WARNINGS} ${RR3_HARDENING})
  target_link_options(rr3-launcher PRIVATE ${RR3_LINK_HARDENING})
  target_compile_definitions(rr3-launcher PRIVATE RR3_VERSION="${RR3_RELEASE}")
  target_link_libraries(rr3-launcher PRIVATE rr3-launcher-core rr3-gamefiles rr3-saves rr3-platform Qt6::Quick Qt6::QuickControls2
    Qt6::Widgets Qt6::Network nlohmann_json::nlohmann_json)
else()
  message(WARNING "Qt 6 Quick missing: the client is built without its launcher (see BUILDING.md)")
endif()

add_executable(rr3-client src/app/main.cpp src/app/Session.cpp)
target_compile_options(rr3-client PRIVATE ${RR3_WARNINGS} ${RR3_HARDENING})
target_link_options(rr3-client PRIVATE ${RR3_LINK_HARDENING})
target_compile_definitions(rr3-client PRIVATE RR3_VERSION="${RR3_RELEASE}")
target_link_libraries(rr3-client PRIVATE rr3-gamefiles rr3-engine rr3-platform rr3-offline rr3-bridge rr3-saves rr3-diagnostics nlohmann_json::nlohmann_json)

enable_testing()
add_executable(rr3-client-tests
  tests/gamefiles/ApkVersionTest.cpp
  tests/gamefiles/BinaryXmlTest.cpp
  tests/gamefiles/ZipArchiveTest.cpp
  tests/gamefiles/GameCheckTest.cpp
  tests/gamefiles/TestApk.cpp
  tests/engine/EngineTest.cpp
  tests/engine/RuntimeTest.cpp
  tests/engine/AndroidPathsTest.cpp
  tests/engine/JniTest.cpp
  tests/engine/GlesTest.cpp
  tests/gamefiles/PrepareTest.cpp
  tests/gamefiles/StandInsTest.cpp
  tests/gamefiles/EventDatesTest.cpp
  tests/gamefiles/EventRepairsTest.cpp
  tests/engine/JavaClassesTest.cpp
  tests/engine/TextTest.cpp
  tests/engine/MemoTest.cpp
  tests/engine/NetworkTest.cpp
  tests/engine/ScanTest.cpp
  tests/offline/OfflineServerTest.cpp
  tests/bridge/ServerBridgeTest.cpp
  tests/saves/SaveSyncTest.cpp
  tests/diagnostics/SessionLogTest.cpp
  tests/launcher/AccountsTest.cpp
  tests/platform/LoopbackTest.cpp
  tests/platform/SecretsTest.cpp)
target_compile_options(rr3-client-tests PRIVATE ${RR3_WARNINGS} ${RR3_HARDENING})
target_link_options(rr3-client-tests PRIVATE ${RR3_LINK_HARDENING})
target_include_directories(rr3-client-tests PRIVATE src tests)
target_link_libraries(rr3-client-tests PRIVATE
  rr3-gamefiles rr3-engine rr3-platform rr3-offline rr3-bridge rr3-saves rr3-diagnostics rr3-launcher-core ZLIB::ZLIB GTest::gtest_main nlohmann_json::nlohmann_json)

# a tiny ARM64 library the engine's tests load and run, built by clang for ARM64
find_program(RR3_ARM64_CC NAMES clang clang-18 REQUIRED)
set(RR3_SAMPLE_LIBRARY ${CMAKE_BINARY_DIR}/sample.so)
add_custom_command(OUTPUT ${RR3_SAMPLE_LIBRARY}
  COMMAND ${RR3_ARM64_CC} --target=aarch64-linux-gnu -fuse-ld=lld -O2 -fPIC -shared -nostdlib
          -fno-stack-protector -o ${RR3_SAMPLE_LIBRARY} ${CMAKE_SOURCE_DIR}/tests/engine/guest/sample.c
  DEPENDS ${CMAKE_SOURCE_DIR}/tests/engine/guest/sample.c)
add_custom_target(rr3-sample-library DEPENDS ${RR3_SAMPLE_LIBRARY})
add_dependencies(rr3-client-tests rr3-sample-library)
target_compile_definitions(rr3-client-tests PRIVATE RR3_SAMPLE_LIBRARY="${RR3_SAMPLE_LIBRARY}"
  RR3_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

include(GoogleTest)
gtest_discover_tests(rr3-client-tests)
add_test(NAME architecture COMMAND sh ${CMAKE_SOURCE_DIR}/tests/architecture/check.sh ${CMAKE_SOURCE_DIR})
add_test(NAME game-folder-ignored COMMAND sh ${CMAKE_SOURCE_DIR}/tests/architecture/ignored.sh ${CMAKE_SOURCE_DIR})
add_test(NAME launcher-pages COMMAND sh ${CMAKE_SOURCE_DIR}/tests/launcher/pages.sh ${CMAKE_SOURCE_DIR})
add_test(NAME launcher-help COMMAND sh ${CMAKE_SOURCE_DIR}/tests/launcher/help.sh ${CMAKE_SOURCE_DIR})
add_test(NAME launcher-settings COMMAND sh ${CMAKE_SOURCE_DIR}/tests/launcher/settings.sh ${CMAKE_SOURCE_DIR})
add_test(NAME client-version COMMAND rr3-client --version)
set_tests_properties(client-version PROPERTIES PASS_REGULAR_EXPRESSION "^rr3-client ${RR3_RELEASE}\n$")
if(TARGET rr3-launcher)
  add_test(NAME launcher-version COMMAND rr3-launcher --version)
  set_tests_properties(launcher-version PROPERTIES PASS_REGULAR_EXPRESSION "^rr3-launcher ${RR3_RELEASE}\n$")
endif()
add_test(NAME repository-files COMMAND sh ${CMAKE_SOURCE_DIR}/tests/architecture/repository.sh ${CMAKE_SOURCE_DIR})
add_test(NAME no-other-project COMMAND sh ${CMAKE_SOURCE_DIR}/tests/architecture/leftovers.sh ${CMAKE_SOURCE_DIR})

# packaging: the client and its launcher, never a file of the game (the player brings their own)
include(GNUInstallDirs)
install(TARGETS rr3-client RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT client)
if(TARGET rr3-launcher)
  install(TARGETS rr3-launcher RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT client)
  install(FILES packaging/rr3-launcher.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications COMPONENT client)
  install(FILES packaging/rr3-launcher.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
          COMPONENT client)
  install(FILES packaging/rr3-launcher.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo COMPONENT client)
endif()
# only the client's own files (the fetched libraries' install rules stay out)
set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};rr3-client;client;/")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_PACKAGE_NAME rr3-client)
set(CPACK_PACKAGE_VENDOR "Dhiya Kellouche")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Client of the Real Racing 3 restoration: plays the player's own copy of the game")
set(CPACK_PACKAGE_DESCRIPTION
  "RR3-client runs the player's own copy of Real Racing 3 (Android, ARM64) natively on Linux x86-64. \
It plays offline, or online on an RR3-server with browser sign-in and cloud saves. \
The package holds no file of the game: each player brings their own legally obtained copy. \
It needs a GPU with OpenGL ES 3, about 8 GB of disk for the game data, and an internet connection \
only for online play. An independent community project, not affiliated with Electronic Arts.")
set(CPACK_PACKAGE_CONTACT "Dhiya Kellouche <admin@dhiya.me>")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Dhiya Kellouche <admin@dhiya.me>")
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/proXDhiya/RR3-client")
# the package version: 0.1.0~alpha.1 sorts before 0.1.0, so the final release upgrades a pre-release
if(RR3_PRERELEASE)
  set(CPACK_DEBIAN_PACKAGE_VERSION "${PROJECT_VERSION}~${RR3_PRERELEASE}")
else()
  set(CPACK_DEBIAN_PACKAGE_VERSION "${PROJECT_VERSION}")
endif()
set(CPACK_PACKAGE_FILE_NAME "rr3-client-${RR3_RELEASE}-linux-x86_64")
set(CPACK_GENERATOR "DEB;TGZ")
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE amd64)
set(CPACK_DEBIAN_PACKAGE_SECTION games)
set(CPACK_DEBIAN_PACKAGE_DEPENDS
  "libc6, libstdc++6, zlib1g, libssl3 | libssl3t64, libegl1, libgles2, libqt6quick6, libqt6quickcontrols2-6, \
qml6-module-qtquick, qml6-module-qtquick-controls, qml6-module-qtquick-layouts, qml6-module-qtquick-dialogs, \
qml6-module-qtquick-templates, qml6-module-qtquick-window, qml6-module-qtqml-workerscript, qml6-module-qtcore, \\
qml6-module-qtquick-shapes${RR3_KEYRING_DEPENDS}")
include(CPack)
add_test(NAME package-holds-no-game-file COMMAND sh ${CMAKE_SOURCE_DIR}/packaging/check-package.sh ${CMAKE_BINARY_DIR})
