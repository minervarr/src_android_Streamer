# gui/ — the phone (Android) interface of Streamer (Vulkan/vk_canvas). It is this platform's own: the interface is NOT
# shared between desktop and phone (doc_Streamer/UI_REDESIGN.tex). It uses the presenters and the backend of
# src_Streamer (target streamer_core) and nothing else of it.
#
# STREAMER_ROOT is the root of THIS repository (assets/fonts lives here). VK_CANVAS_DIR / FONT_ENGINE_DIR and the
# glue directory are set by the top-level CMakeLists.txt.
set(STREAMER_ROOT   ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(VK_CANVAS_ROOT  ${VK_CANVAS_DIR})
set(APP_SHELL_ROOT  ${VK_CANVAS_DIR}/app_shell)

add_subdirectory(${VK_CANVAS_ROOT} ${CMAKE_BINARY_DIR}/vk_canvas_core)

# app_shell: the application shell (window, pump, input, file locations, text size, orientation).
set(APP_SHELL_APP_NAME     "streamer"        CACHE STRING "" FORCE)
set(APP_SHELL_WIN_CLASS    "StreamerMain"    CACHE STRING "" FORCE)
set(APP_SHELL_WINDOW_TITLE "streamer"        CACHE STRING "" FORCE)
set(APP_SHELL_APP_ID       "io.nava.streamer" CACHE STRING "" FORCE)
# native_app_glue ships as SOURCE inside the NDK, so only we know where it is.
set(APP_SHELL_NATIVE_APP_GLUE_DIR ${ANDROID_NDK}/sources/android/native_app_glue CACHE PATH "" FORCE)
add_subdirectory(${APP_SHELL_ROOT} ${CMAKE_BINARY_DIR}/app_shell_build)

include(${VK_CANVAS_ROOT}/cmake/VceShaders.cmake)

# Shaders and fonts are written where the program reads them at run time.
# AndroidAssetReader reads them out of the APK; AGP packages only what is under src/main/assets.
if(NOT STREAMER_ANDROID_ASSETS_DIR)
    message(FATAL_ERROR "STREAMER_ANDROID_ASSETS_DIR is not set: the top-level CMakeLists.txt must pass <repo>/app/src/main/assets.")
endif()
set(GUI_ASSETS_DIR ${STREAMER_ANDROID_ASSETS_DIR})

vce_compile_slang(gui_shared_shaders ${GUI_ASSETS_DIR}/shaders ${FONT_ENGINE_DIR}/shaders_src
    text_vert text_frag glyph_area glyph_resolve)
vce_compile_slang_stage(gui_compute_shaders ${GUI_ASSETS_DIR}/shaders ${VK_CANVAS_ROOT}/shaders_src compute
    tiling coverage)
vce_compile_slang(gui_shaders ${GUI_ASSETS_DIR}/shaders ${VK_CANVAS_ROOT}/shaders_src
    composite_vert composite_frag overlay_vert overlay_frag image_vert image_frag shape_vert shape_frag)

set(NATIVE_APP_GLUE ${ANDROID_NDK}/sources/android/native_app_glue)
if(NOT STREAMER_GLUE_ANDROID_DIR)
    message(FATAL_ERROR "STREAMER_GLUE_ANDROID_DIR is not set (the top-level CMakeLists.txt passes glue/android).")
endif()
add_subdirectory(${STREAMER_GLUE_ANDROID_DIR}/app_shell ${CMAKE_BINARY_DIR}/app_shell_android)
set(_gui_host_sources
    src/os/android_main.cc
    ${STREAMER_GLUE_ANDROID_DIR}/android_platform.cc
    ${NATIVE_APP_GLUE}/android_native_app_glue.c
)

# The executable lands next to its assets/ (single-config and multi-config generators alike).
foreach(_cfg "" _DEBUG _RELEASE _RELWITHDEBINFO _MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY${_cfg} ${CMAKE_CURRENT_BINARY_DIR})
endforeach()

set(_gui_sources
    src/gui_main.cc
    src/streamer_app.cc
    src/fonts.cc
    src/library_view.cc
    src/downloads_view.cc
    src/signin_view.cc
    src/table_apa.cc
    src/views.cc
    ${_gui_host_sources}
)
# No executable on Android: NativeActivity dlopen()s this .so, named as android.app.lib_name in AndroidManifest.xml.
add_library(streamer_gui SHARED ${_gui_sources})
add_dependencies(streamer_gui gui_shared_shaders gui_compute_shaders gui_shaders)

target_include_directories(streamer_gui PRIVATE ${VK_CANVAS_ROOT}/app_shell ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(streamer_gui PRIVATE vk_canvas_engine vk_canvas_text vk_canvas_ui streamer_core app_shell)
target_include_directories(streamer_gui PRIVATE ${STREAMER_GLUE_ANDROID_DIR} ${NATIVE_APP_GLUE})
target_link_libraries(streamer_gui PRIVATE app_shell_android android log vulkan)
# ANativeActivity_onCreate is reached through dlsym only; without this the linker drops it (black screen at launch).
target_link_options(streamer_gui PRIVATE -u ANativeActivity_onCreate)
# The CA bundle (assets/cacert.pem) is versioned in app/src/main/assets: libcurl there has no system trust store.

# Fonts alongside the shaders, wherever those went (GUI_ASSETS_DIR).
add_custom_command(TARGET streamer_gui POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${GUI_ASSETS_DIR}/fonts
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${STREAMER_ROOT}/assets/fonts/newcomputermodern/NewCM10-Book.otf
        ${STREAMER_ROOT}/assets/fonts/newcomputermodern/NewCM10-Bold.otf
        ${STREAMER_ROOT}/assets/fonts/newcomputermodern/NewCM10-BookItalic.otf
        ${STREAMER_ROOT}/assets/fonts/fandol/FandolSong-Regular.otf
        ${STREAMER_ROOT}/assets/fonts/fandol/FandolSong-Bold.otf
        ${STREAMER_ROOT}/assets/fonts/haranoaji/HaranoAjiMincho-Regular.otf
        ${STREAMER_ROOT}/assets/fonts/haranoaji/HaranoAjiMincho-Bold.otf
        ${STREAMER_ROOT}/assets/fonts/unfonts-core/UnBatang.ttf
        ${STREAMER_ROOT}/assets/fonts/unfonts-core/UnBatangBold.ttf
        ${GUI_ASSETS_DIR}/fonts/
)
