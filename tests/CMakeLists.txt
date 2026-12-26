# These don't need Blur: what goes from PC to PC in a local network, the files with the pictures of all add-ons, and what
# an add-on says to BlurAdvancedCamera.
add_executable(exchange_test ExchangeMain.cpp)
target_link_libraries(exchange_test PRIVATE addons)
add_executable(camera_test CameraMain.cpp)
target_link_libraries(camera_test PRIVATE addons)
add_executable(pictures_test PicturesMain.cpp)
target_link_libraries(pictures_test PRIVATE addons)

# The others test the plugin against the real code of Blur.exe without starting the game. They need your own Blur.exe;
# nothing of the game is part of this project.
add_library(rig STATIC rig/BlurImage.cpp rig/GameData.cpp rig/GameFiles.cpp rig/GamePictures.cpp rig/GameUi.cpp)
target_include_directories(rig PUBLIC rig)
target_link_libraries(rig PUBLIC addons d3d9)

# The game's code only works at 0x00400000, so these programs have to stay out of the way.
function(add_rig_program name)
    add_executable(${name} ${ARGN} rig/rig.manifest)
    target_link_libraries(${name} PRIVATE rig)
    target_link_options(${name} PRIVATE /BASE:0x50000000 /FIXED /DYNAMICBASE:NO /NXCOMPAT:NO /SAFESEH:NO)
endfunction()

# Lets the game read add-ons, see tests/packs.py.
add_rig_program(blur_packs rig/PacksMain.cpp)

# A LAN session with an add-on car, see tests/lan.py.
add_rig_program(blur_lan rig/LanMain.cpp)

# The finished plugin in the ASI loader, see tests/plugin.py.
add_rig_program(blur_plugin rig/PluginMain.cpp)

# "ctest --preset release" runs all of them, like tests/all.py.
set(BLUR_FOLDER "" CACHE PATH "The folder with your Blur.exe, only read")
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND AND EXISTS "${BLUR_FOLDER}/Blur.exe")
    add_test(NAME all COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/all.py" "${BLUR_FOLDER}")
    set_tests_properties(all PROPERTIES TIMEOUT 900)
endif()
