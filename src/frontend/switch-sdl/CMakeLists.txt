cmake_minimum_required(VERSION 3.16)

find_package(Threads REQUIRED)
find_package(SDL2 REQUIRED)

set(SWITCH_APP_NAME "Honeydew" CACHE STRING "Title shown in hbmenu")
set(SWITCH_APP_AUTHOR "FrcJules" CACHE STRING "Author shown in hbmenu")
set(SWITCH_APP_VERSION "0.5.1" CACHE STRING "Version shown in hbmenu and in the menu")

add_executable(honeydew
    main.cpp
    Gfx.cpp
    Controls.cpp
    Layout.cpp
    RomInfo.cpp
    Png.cpp
    Ui.cpp
    UiHome.cpp
    I18n.cpp
    ../ScreenLayout.cpp
    Platform.cpp
)
target_compile_definitions(honeydew PRIVATE SWITCH_APP_VERSION="${SWITCH_APP_VERSION}")

# date and time of the build, shown in the menu: BuildStamp.h is rewritten at every build
add_custom_target(build_stamp
    BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/BuildStamp.h
    COMMAND ${CMAKE_COMMAND} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/BuildStamp.h -P ${CMAKE_CURRENT_SOURCE_DIR}/BuildStamp.cmake)
add_dependencies(honeydew build_stamp)
target_include_directories(honeydew PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

# timing profilers (prof=/glprof= columns of the log); they read the system counter in the hot loops
option(SWITCH_PROFILE "Build the emulation-loop and GL profilers (MELONDS_PROF, MELONDS_GL_PROFILE)" ON)

if (ENABLE_OGLRENDERER)
    # GLES 3 renderer (Mesa/nouveau on the console): same definitions as the WebGL build
    target_compile_definitions(core PUBLIC "MELONDS_GL_HEADER=<GLES3/gl3.h>" MELONDS_GLES)
    if (SWITCH_PROFILE)
        target_compile_definitions(core PUBLIC MELONDS_GL_PROFILE)
    endif()
    target_include_directories(core PUBLIC $ENV{DEVKITPRO}/portlibs/switch/include)
endif()

# GL 2D renderer: count of mid-frame screen sections (main.cpp switches heavy games to software rendering)
target_compile_definitions(core PUBLIC MELONDS_GL_SECTION_COUNT)

# one emulator instance, always run from the main thread (see NDS::Current)
target_compile_definitions(core PUBLIC MELONDS_SINGLE_NDS_THREAD)

# optional timing of the emulation loop (src/Prof.h), read by main.cpp
if (SWITCH_PROFILE)
    target_compile_definitions(core PUBLIC MELONDS_PROF)
endif()

target_include_directories(honeydew PRIVATE ${SDL2_INCLUDE_DIRS})
target_link_libraries(honeydew PRIVATE core Threads::Threads jansson SDL2_ttf freetype harfbuzz png16 bz2 z lz4 ${SDL2_LIBRARIES} EGL GLESv2 glapi drm_nouveau nx)

# .nro (needs devkitPro: nacptool, elf2nro)
find_program(NACPTOOL nacptool HINTS $ENV{DEVKITPRO}/tools/bin)
find_program(ELF2NRO elf2nro HINTS $ENV{DEVKITPRO}/tools/bin)
if (NACPTOOL AND ELF2NRO)
    add_custom_command(TARGET honeydew POST_BUILD
        COMMAND ${NACPTOOL} --create "${SWITCH_APP_NAME}" "${SWITCH_APP_AUTHOR}" "${SWITCH_APP_VERSION}" honeydew.nacp
        COMMAND ${ELF2NRO} $<TARGET_FILE:honeydew> honeydew.nro --nacp=honeydew.nacp --icon=${CMAKE_CURRENT_SOURCE_DIR}/icon.jpg --romfsdir=${CMAKE_CURRENT_SOURCE_DIR}/romfs
        COMMENT "Creating honeydew.nro")
endif()
