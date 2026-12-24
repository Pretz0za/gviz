cmake_minimum_required(VERSION 3.20)
project(gviz CXX C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ENABLE_ASAN "Enable AddressSanitizer" OFF)

if(ENABLE_ASAN)
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
endif()

# --- Release-only perf flags (profile-driven; see task notes for details) ---
# LTO/IPO: lets the compiler inline across static-library boundaries (e.g.
# the one-line Graph::GetWeight accessor, called from header-only hot code
# in a different translation unit/library). Must be set before the targets
# below are created, since that's when CMAKE_INTERPROCEDURAL_OPTIMIZATION is
# read as each target's default. Only turned on where the toolchain actually
# supports it, so configuring elsewhere doesn't hard-fail.
include(CheckIPOSupported)
check_ipo_supported(RESULT GVIZ_IPO_SUPPORTED OUTPUT GVIZ_IPO_ERROR)
if(GVIZ_IPO_SUPPORTED AND CMAKE_BUILD_TYPE STREQUAL "Release")
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif()

# -march=native: this-machine-only codegen for the hand-written vector math
# in include/ds/vector.hpp (Distance()/Vecaxpy(), called per-node per-
# iteration by the layout engine), which otherwise only gets SSE2. Applies
# to CMAKE_C_FLAGS_RELEASE too since vendored `planar` (third-party/
# boyerMyrvold/*.c) is C. Compiler support is checked so a toolchain that
# rejects the flag doesn't hard-break configuration.
include(CheckCCompilerFlag)
include(CheckCXXCompilerFlag)
check_c_compiler_flag("-march=native" GVIZ_C_HAS_MARCH_NATIVE)
check_cxx_compiler_flag("-march=native" GVIZ_CXX_HAS_MARCH_NATIVE)
if(GVIZ_C_HAS_MARCH_NATIVE)
    string(APPEND CMAKE_C_FLAGS_RELEASE " -march=native")
endif()
if(GVIZ_CXX_HAS_MARCH_NATIVE)
    string(APPEND CMAKE_CXX_FLAGS_RELEASE " -march=native")
endif()
# --- end Release-only perf flags ---

option(ENABLE_TSAN "Enable ThreadSanitizer" OFF)

if(ENABLE_TSAN)
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
endif()

option(GVIZ_DEBUG_CHARTS "Enable ChartRecorder instrumentation of component pools" OFF)

# gviz (and everything it statically links, e.g. `planar` below) builds as a
# shared library, so every object file needs position-independent code even
# on platforms where that isn't the default for static archives.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Vendored Boyer-Myrvold planarity testing (stays C, linked into gviz).
add_library(planar STATIC
    third-party/boyerMyrvold/graphEmbed.c
    third-party/boyerMyrvold/graphIO.c
    third-party/boyerMyrvold/graphIsolator.c
    third-party/boyerMyrvold/graphNonplanar.c
    third-party/boyerMyrvold/graphPreprocess.c
    third-party/boyerMyrvold/graphStructure.c
    third-party/boyerMyrvold/listcoll.c
    third-party/boyerMyrvold/stack.c
)
target_include_directories(planar PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third-party/)

# Vendored pugixml (MIT), used by the gexf loader to parse XML.
add_library(pugixml STATIC
    third-party/pugixml/src/pugixml.cpp
)
target_include_directories(pugixml PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third-party/pugixml/src)

add_library(gviz ${GVIZ_LIB_TYPE}
	# cpp files here
	src/ecs/index_space.cpp

	src/graph/graph.cpp
	src/graph/subgraph.cpp
	src/graph/io/gexf_loader.cpp
	src/graph/io/gexf_arena.cpp
	src/graph/io/gexf_stream_scanner.cpp
	src/graph/io/gexf_writer.cpp

	src/ds/bfs_scratch.cpp

	src/concurrency/thread_pool.cpp

	src/layout/placement/helpers.cpp
	src/graph/decorations/boyer_myrvold.cpp
)

target_include_directories(gviz
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include/
)

set_target_properties(gviz PROPERTIES
    VERSION 0.1.0
    SOVERSION 0
    # MSVC/MinGW shared libs need explicit exports; auto-export every symbol
    # rather than hand-annotating ~20 public headers with __declspec. No
    # effect on non-Windows targets.
    WINDOWS_EXPORT_ALL_SYMBOLS ON
)

target_link_libraries(gviz
    PRIVATE
    m
    planar
    pugixml
)

# ThreadPool (include/concurrency/, src/concurrency/) needs std::thread.
find_package(Threads REQUIRED)
target_link_libraries(gviz PRIVATE Threads::Threads)

if(GVIZ_DEBUG_CHARTS)
    target_compile_definitions(gviz PUBLIC GVIZ_DEBUG_CHARTS)
endif()

add_executable(openOrdBenchmark examples/openOrdBenchmark.cpp)
target_link_libraries(openOrdBenchmark PRIVATE gviz)

option(GVIZ_BUILD_RENDER "Build the WebGPU/GLFW graph renderer + demo" OFF)

if(GVIZ_BUILD_RENDER)
    if(APPLE)
        enable_language(OBJC)
        enable_language(OBJCXX)
    endif()

    set(GVIZ_WGPU_NATIVE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third-party/wgpu-native" CACHE PATH
        "Path to extracted wgpu-native release (must contain include/ and lib/)")
    if(NOT EXISTS "${GVIZ_WGPU_NATIVE_DIR}/include/webgpu/webgpu.h")
        message(FATAL_ERROR
            "wgpu-native not found at ${GVIZ_WGPU_NATIVE_DIR}.\n"
            "Run ./scripts/setup-deps.sh once, or set -DGVIZ_WGPU_NATIVE_DIR=...")
    endif()

    add_library(wgpu_native STATIC IMPORTED)
    if(WIN32)
        set_target_properties(wgpu_native PROPERTIES
            IMPORTED_LOCATION "${GVIZ_WGPU_NATIVE_DIR}/lib/wgpu_native.lib")
    else()
        set_target_properties(wgpu_native PROPERTIES
            IMPORTED_LOCATION "${GVIZ_WGPU_NATIVE_DIR}/lib/libwgpu_native.a")
    endif()
    target_include_directories(wgpu_native INTERFACE "${GVIZ_WGPU_NATIVE_DIR}/include")

    if(APPLE)
        target_link_libraries(wgpu_native INTERFACE
            "-framework CoreFoundation"
            "-framework QuartzCore"
            "-framework Metal"
        )
    elseif(WIN32)
        target_link_libraries(wgpu_native INTERFACE
            d3dcompiler ws2_32 userenv bcrypt ntdll opengl32 Propsys RuntimeObject)
    else()
        target_link_libraries(wgpu_native INTERFACE m dl)
    endif()

    set(GVIZ_GLFW_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third-party/glfw" CACHE PATH
        "Path to GLFW source tree")
    if(NOT EXISTS "${GVIZ_GLFW_DIR}/CMakeLists.txt")
        message(FATAL_ERROR
            "GLFW not found at ${GVIZ_GLFW_DIR}.\n"
            "Run ./scripts/setup-deps.sh once, or set -DGVIZ_GLFW_DIR=...")
    endif()

    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    add_subdirectory("${GVIZ_GLFW_DIR}" glfw-build EXCLUDE_FROM_ALL)

    set(GVIZ_WGSL_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/render/gpu/shaders")
    set(GVIZ_WGSL_SOURCES
        "${GVIZ_WGSL_SHADER_DIR}/common.wgsl"
        "${GVIZ_WGSL_SHADER_DIR}/node.wgsl"
        "${GVIZ_WGSL_SHADER_DIR}/edge.wgsl"
        "${GVIZ_WGSL_SHADER_DIR}/bezier.wgsl"
    )
    set(GVIZ_WGSL_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated/render")
    set(GVIZ_WGSL_GENERATED_HEADER "${GVIZ_WGSL_GENERATED_DIR}/gpu/shaders.hpp")

    list(JOIN GVIZ_WGSL_SOURCES "|" GVIZ_WGSL_SOURCES_JOINED)
    add_custom_command(
        OUTPUT "${GVIZ_WGSL_GENERATED_HEADER}"
        COMMAND ${CMAKE_COMMAND}
            "-DWGSL_INPUTS=${GVIZ_WGSL_SOURCES_JOINED}"
            "-DWGSL_OUTPUT=${GVIZ_WGSL_GENERATED_HEADER}"
            "-DWGSL_VARNAME=kRenderWgslSource"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenerateWgslHeader.cmake"
        DEPENDS ${GVIZ_WGSL_SOURCES} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenerateWgslHeader.cmake"
        COMMENT "Embedding WGSL shaders into shaders.hpp"
        VERBATIM
    )
    add_custom_target(gviz_shaders DEPENDS "${GVIZ_WGSL_GENERATED_HEADER}")

    add_library(gvizRender STATIC
        src/render/renderer.cpp
        src/render/gpu/device.cpp
        src/render/gpu/screenshot.cpp
        src/render/camera/camera_control.cpp
        src/render/frame/frame.cpp
    )
    add_dependencies(gvizRender gviz_shaders)

    if(GVIZ_DEBUG_CHARTS)
        set(GVIZ_IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third-party/imgui" CACHE PATH
            "Path to a Dear ImGui source tree (with backends/)")
        if(NOT EXISTS "${GVIZ_IMGUI_DIR}/imgui.h")
            message(FATAL_ERROR
                "Dear ImGui not found at ${GVIZ_IMGUI_DIR}.\n"
                "Run ./scripts/setup-deps.sh once, or set -DGVIZ_IMGUI_DIR=...")
        endif()

        add_library(imgui STATIC
            "${GVIZ_IMGUI_DIR}/imgui.cpp"
            "${GVIZ_IMGUI_DIR}/imgui_draw.cpp"
            "${GVIZ_IMGUI_DIR}/imgui_tables.cpp"
            "${GVIZ_IMGUI_DIR}/imgui_widgets.cpp"
            "${GVIZ_IMGUI_DIR}/backends/imgui_impl_glfw.cpp"
            "${GVIZ_IMGUI_DIR}/backends/imgui_impl_wgpu.cpp"
        )
        target_include_directories(imgui PUBLIC
            "${GVIZ_IMGUI_DIR}"
            "${GVIZ_IMGUI_DIR}/backends"
        )
        target_compile_definitions(imgui PUBLIC IMGUI_IMPL_WEBGPU_BACKEND_WGPU)
        target_link_libraries(imgui PUBLIC wgpu_native glfw)

        target_sources(gvizRender PRIVATE
            src/render/debug/chart_window.cpp
            src/render/debug/chart_overlay.cpp
            src/render/debug/config_window.cpp
        )
        # PUBLIC: the debug chart templates in include/render/debug/ pull in
        # <imgui.h> wherever a caller instantiates ChartWindow::With<T>, so
        # imgui's include dirs must reach consumers of gvizRender too.
        target_link_libraries(gvizRender PUBLIC imgui)
    endif()
    if(APPLE)
        target_sources(gvizRender PRIVATE src/render/gpu/surface_cocoa.mm)
        target_link_libraries(gvizRender PRIVATE "-framework AppKit")
    elseif(UNIX)
        target_sources(gvizRender PRIVATE src/render/gpu/surface_linux.cpp)
    endif()

    target_include_directories(gvizRender
        PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
        PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/render
        PRIVATE ${GVIZ_WGSL_GENERATED_DIR}
    )
    target_link_libraries(gvizRender
        PUBLIC gviz wgpu_native
        PRIVATE glfw
    )
    if(NOT MSVC)
        target_compile_options(gvizRender PRIVATE -Wall -Wextra)
    endif()

    add_executable(renderDemo examples/renderDemo.cpp)
    target_link_libraries(renderDemo PRIVATE gvizRender gviz)

    add_executable(gexfViewDemo examples/gexfViewDemo.cpp)
    target_link_libraries(gexfViewDemo PRIVATE gvizRender gviz)

    add_executable(treeDemo examples/treeDemo.cpp)
    target_link_libraries(treeDemo PRIVATE gvizRender gviz)

    add_executable(sankeyDemo examples/sankeyDemo.cpp)
    target_link_libraries(sankeyDemo PRIVATE gvizRender gviz)

    add_executable(schnyderDemo examples/schnyderDemo.cpp)
    target_link_libraries(schnyderDemo PRIVATE gvizRender gviz)

    add_executable(springDemo examples/springDemo.cpp)
    target_link_libraries(springDemo PRIVATE gvizRender gviz)

    add_executable(rtDemo examples/rtDemo.cpp)
    target_link_libraries(rtDemo PRIVATE gvizRender gviz)
endif()

option(GVIZ_BUILD_TESTS "Build the gviz unit test suite" OFF)

if(GVIZ_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
