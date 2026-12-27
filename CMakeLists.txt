cmake_minimum_required(VERSION 3.22.1)
project(streamer_android LANGUAGES C CXX)

# The phone interface of Streamer. src_Streamer (a submodule of THIS repository) is the backend and the presenters
# (target streamer_core); everything that draws is gui/ of THIS repository (doc_Streamer/UI_REDESIGN.tex).
# [older text follows] src_Streamer (a submodule of THIS repository,
# the platform repository contains the essential one) already knows what to leave out here — its
# `if(NOT ANDROID)` blocks skip the vendored curl (this platform repository supplies CURL::libcurl, cross-compiled with
# mbedTLS for the missing NDK TLS, from src_android_ArchiveEngine; arc_tag needs no library), and gui/CMakeLists.txt builds libstreamer_gui.so instead of an executable. The
# developer CLI is not part of src_Streamer at all (it lives in test_Streamer).
#
# So there is one source of truth for how streamer is built, and Android is a branch inside it rather than a
# parallel description that drifts.
set(REPO_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/src_Streamer)

# src_VkCanvasLbLaw (with src_VulkanFontEngine) is bundled by THIS repository (third_party/src_VkCanvasLbLaw).
set(VK_CANVAS_DIR   "${CMAKE_CURRENT_LIST_DIR}/third_party/src_VkCanvasLbLaw" CACHE PATH "src_VkCanvasLbLaw (submodule)")
set(FONT_ENGINE_DIR "${VK_CANVAS_DIR}/src_VulkanFontEngine" CACHE PATH "src_VulkanFontEngine (nested)")
# The per-platform glue is NOT in the libraries nor in src_Streamer: it is this repository's own copy
# (glue/android, taken from test_VkCanvasLbLaw/glue/android; recipe doc_VkCanvasLbLaw/recipes/RECIPE_ANDROID.tex).
set(STREAMER_GLUE_ANDROID_DIR ${CMAKE_CURRENT_SOURCE_DIR}/glue/android CACHE PATH "" FORCE)
get_filename_component(MINERVARR_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

# Where src_Streamer's GUI build writes shaders, fonts (and where the APK reads them): the Gradle module's assets.
set(STREAMER_ANDROID_ASSETS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/app/src/main/assets CACHE PATH "" FORCE)

# ── ui_min_text_size.gen.h, borrowed from a desktop build ───────────────────
#
# app_shell's ui_metrics.hh includes this header, and its recipe builds and
# RUNS a host tool to measure the shipped fonts' outline geometry. Under the
# NDK toolchain that tool would be cross-compiled for arm64 and then executed
# on the build machine, which cannot work — so it is not regenerated here.
#
# Copying is correct rather than a shortcut: the output is derived from the
# font files, not from the compiler, so it is byte-identical on every platform.
#
# ANY desktop build tree will do, and it must be any of them — naming one would
# fail on a machine that happened to have built the other, and tell the
# developer to do something they had already done.
# The desktop build tree is that of test_Streamer (the sibling that builds src_Streamer on a desktop).
set(STREAMER_DESKTOP_BUILD_DIR "${MINERVARR_ROOT}/test_Streamer/build" CACHE PATH
    "Build directory of a desktop build of test_Streamer (holds generated/ui_min_text_size.gen.h)")
set(UI_MIN_TEXT_SIZE_CANDIDATES
    ${CMAKE_CURRENT_SOURCE_DIR}/generated/ui_min_text_size.gen.h   # committed copy (derived from the fonts only)
    ${STREAMER_DESKTOP_BUILD_DIR}/linux_debug/generated/ui_min_text_size.gen.h
    ${STREAMER_DESKTOP_BUILD_DIR}/linux/generated/ui_min_text_size.gen.h
    ${STREAMER_DESKTOP_BUILD_DIR}/generated/ui_min_text_size.gen.h)
set(UI_MIN_TEXT_SIZE_SRC "")
foreach(candidate ${UI_MIN_TEXT_SIZE_CANDIDATES})
    if(EXISTS ${candidate})
        set(UI_MIN_TEXT_SIZE_SRC ${candidate})
        break()
    endif()
endforeach()
if(NOT UI_MIN_TEXT_SIZE_SRC)
    message(FATAL_ERROR
        "ui_min_text_size.gen.h not found in any desktop build tree.\n"
        "It is generated from streamer's own fonts by a host tool that cannot "
        "run under the NDK cross-compiler, so a desktop build has to produce it "
        "first:\n"
        "  (in test_Streamer) scripts/linux/build.sh --debug -DSTREAMER_GUI=ON "
        "-DVCE_SLANGC=/opt/shader-slang/bin/slangc")
endif()
message(STATUS "ui_min_text_size.gen.h taken from ${UI_MIN_TEXT_SIZE_SRC}")
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/generated)
configure_file(${UI_MIN_TEXT_SIZE_SRC}
               ${CMAKE_BINARY_DIR}/generated/ui_min_text_size.gen.h COPYONLY)

# What the essential engine needs from Android: libcurl (arc_net), defined before src_Streamer is added.
include(${CMAKE_CURRENT_SOURCE_DIR}/src_android_ArchiveEngine/cmake/ArcAndroidCurl.cmake)

add_subdirectory(${REPO_ROOT} ${CMAKE_BINARY_DIR}/streamer)
add_subdirectory(gui)
