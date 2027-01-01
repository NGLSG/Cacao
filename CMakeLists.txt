cmake_minimum_required(VERSION 4.0)
project(Cacao LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(cmake/CPM.cmake)

if(ANDROID)
    # No C++ modules are used. A host clang-scan-deps cannot read the NDK's PCH.
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
    set(SLANG_ENABLE_SLANG_RHI OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_GFX OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANGD OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANGC OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANGI OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_PREBUILT_BINARIES OFF CACHE BOOL "" FORCE)
endif()

CPMAddPackage(
        NAME slang
        GITHUB_REPOSITORY shader-slang/slang
        GIT_TAG v2026.5.2
)

# Suppress Slang bootstrap memory leak assertions in Debug builds
if(TARGET slang-bootstrap)
    get_target_property(SLANG_BOOTSTRAP_IMPORTED slang-bootstrap IMPORTED)
    if(NOT SLANG_BOOTSTRAP_IMPORTED)
        target_compile_definitions(slang-bootstrap PRIVATE NDEBUG)
    endif()
endif()
if(TARGET slangc)
    target_compile_definitions(slangc PRIVATE NDEBUG)
endif()

# ==================== Backend Options ====================
option(CACAO_BACKEND_VULKAN   "Enable Vulkan backend"     ON)
option(CACAO_BACKEND_OPENGL   "Enable OpenGL 4.5 backend" OFF)
option(CACAO_BACKEND_OPENGLES "Enable OpenGL ES 3.2 backend" OFF)
option(CACAO_BACKEND_WEBGPU   "Enable WebGPU (Dawn) backend" ON)
if(WIN32)
    option(CACAO_BACKEND_D3D12 "Enable Direct3D 12 backend" ON)
    option(CACAO_BACKEND_D3D11 "Enable Direct3D 11 backend" ON)
else()
    option(CACAO_BACKEND_D3D12 "Enable Direct3D 12 backend" OFF)
    option(CACAO_BACKEND_D3D11 "Enable Direct3D 11 backend" OFF)
endif()

# ==================== Core Sources ====================
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS "src/*.cpp")
file(GLOB CORE_HEADERS CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp"
)

set(ALL_SOURCES ${CORE_SOURCES})
set(ALL_HEADERS ${CORE_HEADERS})

# ==================== Backend Sources ====================
if(CACAO_BACKEND_VULKAN)
    find_package(Vulkan REQUIRED)
    if(VULKAN_HEADERS_ROOT AND EXISTS "${VULKAN_HEADERS_ROOT}/include/vulkan/vulkan.hpp")
        set(CACAO_VULKAN_HPP_INCLUDE_DIR "${VULKAN_HEADERS_ROOT}/include")
    else()
        find_path(CACAO_VULKAN_HPP_INCLUDE_DIR vulkan/vulkan.hpp HINTS ${Vulkan_INCLUDE_DIRS})
    endif()
    if(NOT CACAO_VULKAN_HPP_INCLUDE_DIR)
        message(FATAL_ERROR "Vulkan-Hpp is required; set VULKAN_HEADERS_ROOT to a Vulkan-Headers checkout")
    endif()
    file(GLOB_RECURSE VK_SOURCES CONFIGURE_DEPENDS "src/Impls/Vulkan/*.cpp")
    file(GLOB_RECURSE VK_HEADERS CONFIGURE_DEPENDS "include/Impls/Vulkan/*.h")
    list(APPEND ALL_SOURCES ${VK_SOURCES})
    list(APPEND ALL_HEADERS ${VK_HEADERS})
endif()

if(CACAO_BACKEND_D3D12)
    file(GLOB_RECURSE D3D12_SOURCES CONFIGURE_DEPENDS "src/Impls/D3D12/*.cpp")
    file(GLOB_RECURSE D3D12_HEADERS CONFIGURE_DEPENDS "include/Impls/D3D12/*.h")
    list(APPEND ALL_SOURCES ${D3D12_SOURCES}
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/D3D12MA/D3D12MemAlloc.cpp")
    list(APPEND ALL_HEADERS ${D3D12_HEADERS}
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/D3D12MA/D3D12MemAlloc.h")
endif()

if(CACAO_BACKEND_D3D11)
    file(GLOB_RECURSE D3D11_SOURCES CONFIGURE_DEPENDS "src/Impls/D3D11/*.cpp")
    file(GLOB_RECURSE D3D11_HEADERS CONFIGURE_DEPENDS "include/Impls/D3D11/*.h")
    list(APPEND ALL_SOURCES ${D3D11_SOURCES})
    list(APPEND ALL_HEADERS ${D3D11_HEADERS})
endif()

if(CACAO_BACKEND_OPENGL OR CACAO_BACKEND_OPENGLES)
    file(GLOB_RECURSE GL_SOURCES CONFIGURE_DEPENDS "src/Impls/OpenGL/*.cpp")
    file(GLOB_RECURSE GL_HEADERS CONFIGURE_DEPENDS "include/Impls/OpenGL/*.h")
    list(APPEND ALL_SOURCES ${GL_SOURCES})
    list(APPEND ALL_HEADERS ${GL_HEADERS})
endif()

if(CACAO_BACKEND_WEBGPU)
    set(CACAO_DAWN_SDK "" CACHE PATH "Exact Skia/Dawn shared SDK root; empty uses the original standalone Windows Dawn")
    set(CACAO_DAWN_RUNTIME_DIR "" CACHE PATH "Android-only same-revision relinked shared Dawn runtime directory")
    if(CACAO_DAWN_RUNTIME_DIR AND NOT CACAO_DAWN_SDK)
        message(FATAL_ERROR "CACAO_DAWN_RUNTIME_DIR requires the exact CACAO_DAWN_SDK header/original-runtime root")
    endif()
    if(CACAO_DAWN_SDK)
        if(NOT ((WIN32 AND CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64") OR (ANDROID AND ANDROID_ABI STREQUAL "arm64-v8a")))
            message(FATAL_ERROR "CACAO_DAWN_SDK shared provider supports Windows x64 or Android arm64-v8a")
        endif()
        get_filename_component(CACAO_DAWN_SDK "${CACAO_DAWN_SDK}" REALPATH)
        set(CACAO_DAWN_GEN_INCLUDE "${CACAO_DAWN_SDK}/include/gen/third_party/externals/dawn/include")
        set(CACAO_DAWN_SOURCE_INCLUDE "${CACAO_DAWN_SDK}/include/third_party/externals/dawn/include")
        foreach(required IN ITEMS "${CACAO_DAWN_GEN_INCLUDE}/dawn/webgpu.h"
                "${CACAO_DAWN_GEN_INCLUDE}/dawn/dawn_proc_table.h"
                "${CACAO_DAWN_SOURCE_INCLUDE}/dawn/dawn_proc.h"
                "${CACAO_DAWN_SOURCE_INCLUDE}/dawn/native/DawnNative.h")
            if(NOT EXISTS "${required}")
                message(FATAL_ERROR "Incomplete exact Dawn SDK: ${required}")
            endif()
        endforeach()
        file(SHA256 "${CACAO_DAWN_GEN_INCLUDE}/dawn/webgpu.h" CACAO_DAWN_HEADER_SHA)
        message(STATUS "Cacao Dawn provider: exact shared SDK ${CACAO_DAWN_SDK}; WebGPU header SHA256=${CACAO_DAWN_HEADER_SHA}")
        set(CACAO_DAWN_BIN "${CACAO_DAWN_SDK}/bin")
        if(CACAO_DAWN_RUNTIME_DIR)
            if(NOT ANDROID)
                message(FATAL_ERROR "CACAO_DAWN_RUNTIME_DIR is only for same-revision Android relinking")
            endif()
            get_filename_component(CACAO_DAWN_BIN "${CACAO_DAWN_RUNTIME_DIR}" REALPATH)
            if(NOT EXISTS "${CACAO_DAWN_BIN}/relink-proof.json")
                message(FATAL_ERROR "Android Dawn replacement requires relink-proof.json with original/relinked SHA256 and exact exports")
            endif()
            file(READ "${CACAO_DAWN_BIN}/relink-proof.json" CACAO_DAWN_RELINK_PROOF)
        endif()
        foreach(component IN ITEMS dawn_native dawn_proc dawn_platform)
            add_library(cacao_dawn_${component} SHARED IMPORTED GLOBAL)
            if(WIN32)
                set(binary "${CACAO_DAWN_SDK}/bin/${component}.dll")
                set(import "${CACAO_DAWN_SDK}/lib/${component}.dll.lib")
                if(NOT EXISTS "${import}")
                    message(FATAL_ERROR "Missing Dawn shared import library ${import}")
                endif()
                set_target_properties(cacao_dawn_${component} PROPERTIES IMPORTED_IMPLIB "${import}")
            else()
                set(binary "${CACAO_DAWN_BIN}/lib${component}.so")
            endif()
            if(NOT EXISTS "${binary}")
                message(FATAL_ERROR "Missing Dawn shared runtime ${binary}")
            endif()
            set_target_properties(cacao_dawn_${component} PROPERTIES IMPORTED_LOCATION "${binary}")
            file(SHA256 "${binary}" component_hash)
            if(CACAO_DAWN_RUNTIME_DIR)
                set(soname "lib${component}.so")
                file(SHA256 "${CACAO_DAWN_SDK}/bin/${soname}" original_hash)
                string(JSON expected_original GET "${CACAO_DAWN_RELINK_PROOF}" targets "${soname}" original sha256)
                string(JSON expected_relinked GET "${CACAO_DAWN_RELINK_PROOF}" targets "${soname}" relinked sha256)
                string(JSON exports_exact GET "${CACAO_DAWN_RELINK_PROOF}" targets "${soname}" exportsExact)
                if(NOT exports_exact OR NOT original_hash STREQUAL expected_original OR NOT component_hash STREQUAL expected_relinked)
                    message(FATAL_ERROR "Dawn replacement does not match the exact source SDK or relink proof: ${binary}")
                endif()
            endif()
            message(STATUS "Cacao Dawn ${component}: SHA256=${component_hash}")
            list(APPEND CACAO_DAWN_PROVIDER_TARGETS cacao_dawn_${component})
        endforeach()
        set(CACAO_DAWN_PROVIDER_SKIA ON)
    else()
        if(NOT WIN32 OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64")
            message(FATAL_ERROR "The standalone WebGPU provider supports Windows x64 only; supply exact CACAO_DAWN_SDK for Android")
        endif()
        # Preserve the original standalone Dawn backend for existing consumers.
        CPMAddPackage(
            NAME dawn
            URL https://github.com/shader-slang/dawn/releases/download/webgpu_dawn-0/webgpu_dawn-windows-x64.zip
            DOWNLOAD_ONLY YES
        )
        if(NOT EXISTS "${dawn_SOURCE_DIR}/lib/cmake/dawn/dawnConfig.cmake")
            message(FATAL_ERROR "Dawn package is missing lib/cmake/dawn/dawnConfig.cmake")
        endif()
        list(PREPEND CMAKE_PREFIX_PATH "${dawn_SOURCE_DIR}")
        find_package(dawn CONFIG REQUIRED)
        set(CACAO_DAWN_PROVIDER_TARGETS dawn::dawn)
    endif()

    # The prebuilt package ships include/dawn/webgpu.h. Keep the webgpu/ include used by the backend.
    set(CACAO_WGPU_COMPAT_DIR "${CMAKE_BINARY_DIR}/wgpu-compat")
    file(MAKE_DIRECTORY "${CACAO_WGPU_COMPAT_DIR}/webgpu")
    file(WRITE "${CACAO_WGPU_COMPAT_DIR}/webgpu/webgpu.h" "#include <dawn/webgpu.h>\n")
    file(GLOB_RECURSE WGPU_SOURCES CONFIGURE_DEPENDS "src/Impls/WebGPU/*.cpp")
    file(GLOB_RECURSE WGPU_HEADERS CONFIGURE_DEPENDS "include/Impls/WebGPU/*.h")
    list(APPEND ALL_SOURCES ${WGPU_SOURCES})
    list(APPEND ALL_HEADERS ${WGPU_HEADERS})
endif()

# ==================== Library Target ====================
add_library(Cacao SHARED ${ALL_SOURCES} ${ALL_HEADERS})
target_precompile_headers(Cacao PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include/Core.h")
target_compile_definitions(Cacao PRIVATE CACAO_BUILD_DLL)
target_include_directories(Cacao PUBLIC include)

# ==================== Backend Definitions & Links ====================
if(CACAO_BACKEND_VULKAN)
    target_compile_definitions(Cacao PUBLIC CACAO_BACKEND_VULKAN=1)
    target_include_directories(Cacao PUBLIC "${CACAO_VULKAN_HPP_INCLUDE_DIR}")
    target_link_libraries(Cacao PUBLIC Vulkan::Vulkan)
endif()

if(CACAO_BACKEND_D3D12)
    target_compile_definitions(Cacao PUBLIC CACAO_BACKEND_D3D12=1)
    target_include_directories(Cacao PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/D3D12MA")
    target_link_libraries(Cacao PUBLIC d3d12 dxgi)
endif()

if(CACAO_BACKEND_D3D11)
    target_compile_definitions(Cacao PUBLIC CACAO_BACKEND_D3D11=1)
    target_link_libraries(Cacao PUBLIC d3d11 dxgi)
endif()

if(CACAO_BACKEND_OPENGL)
    add_library(glad STATIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/src/glad.c)
    set_target_properties(glad PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(glad PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/include)
    target_compile_definitions(Cacao PUBLIC CACAO_BACKEND_OPENGL=1 CACAO_GL=1)
    target_link_libraries(Cacao PUBLIC glad)
    if(WIN32)
        target_link_libraries(Cacao PUBLIC opengl32)
    else()
        find_package(OpenGL REQUIRED)
        target_link_libraries(Cacao PUBLIC OpenGL::GL)
    endif()
endif()

if(CACAO_BACKEND_OPENGLES)
    target_compile_definitions(Cacao PUBLIC CACAO_BACKEND_OPENGLES=1 CACAO_GLES=1)
    target_link_libraries(Cacao PUBLIC GLESv3 EGL)
endif()

if(CACAO_BACKEND_WEBGPU)
    target_compile_definitions(Cacao PUBLIC CACAO_BACKEND_WEBGPU=1)
    target_include_directories(Cacao PUBLIC "${CACAO_WGPU_COMPAT_DIR}")
    if(CACAO_DAWN_PROVIDER_SKIA)
        target_compile_definitions(Cacao PUBLIC CACAO_DAWN_PROVIDER_SKIA=1 WGPU_SHARED_LIBRARY DAWN_NATIVE_SHARED_LIBRARY)
        target_include_directories(Cacao PUBLIC "${CACAO_DAWN_GEN_INCLUDE}" "${CACAO_DAWN_SOURCE_INCLUDE}")
    endif()
    target_link_libraries(Cacao PUBLIC ${CACAO_DAWN_PROVIDER_TARGETS})
    foreach(provider IN LISTS CACAO_DAWN_PROVIDER_TARGETS)
        add_custom_command(TARGET Cacao POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:${provider}> $<TARGET_FILE_DIR:Cacao>)
    endforeach()

endif()

target_link_libraries(Cacao PUBLIC slang)
if(CACAO_DAWN_PROVIDER_SKIA AND WIN32)
    get_target_property(CACAO_SLANG_TARGET_TYPE slang TYPE)
    if(CACAO_SLANG_TARGET_TYPE STREQUAL "SHARED_LIBRARY")
        add_custom_command(TARGET Cacao POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:slang> $<TARGET_FILE_DIR:Cacao>)
    endif()
endif()

if(UNIX AND NOT ANDROID AND NOT APPLE)
    set(CACAO_LINUX_WINDOW_SYSTEM "XLIB" CACHE STRING "Linux window system integration (XLIB, XCB, or WAYLAND)")
    set_property(CACHE CACAO_LINUX_WINDOW_SYSTEM PROPERTY STRINGS XLIB XCB WAYLAND)
    if(CACAO_LINUX_WINDOW_SYSTEM STREQUAL "XLIB")
        target_compile_definitions(Cacao PUBLIC USE_XLIB=1)
    elseif(CACAO_LINUX_WINDOW_SYSTEM STREQUAL "XCB")
        target_compile_definitions(Cacao PUBLIC USE_XCB=1)
    elseif(CACAO_LINUX_WINDOW_SYSTEM STREQUAL "WAYLAND")
        target_compile_definitions(Cacao PUBLIC USE_WAYLAND=1)
    else()
        message(FATAL_ERROR "Unsupported CACAO_LINUX_WINDOW_SYSTEM: ${CACAO_LINUX_WINDOW_SYSTEM}")
    endif()
endif()

if(ANDROID)
    target_link_libraries(Cacao PUBLIC android log)
    set(ANDROID_NATIVE_APP_GLUE "${ANDROID_NDK}/sources/android/native_app_glue")
    add_library(cacao_android_smoke SHARED
        tests/android_render_smoke.cpp
        tests/android_ray_query.cpp
        tests/android_cornell_query.cpp
        "${ANDROID_NATIVE_APP_GLUE}/android_native_app_glue.c")
    target_include_directories(cacao_android_smoke PRIVATE "${ANDROID_NATIVE_APP_GLUE}")
    target_link_libraries(cacao_android_smoke PRIVATE Cacao android log)
endif()

if(NOT ANDROID)

# ==================== Test Executable ====================
add_executable(Test main.cpp)
target_link_libraries(Test PRIVATE Cacao)

# ==================== Hello Triangle Demo ====================
add_executable(HelloTriangle demos/hello_triangle.cpp)
# target_compile_definitions(HelloTriangle PRIVATE CACAO_USE_VULKAN)
target_link_libraries(HelloTriangle PRIVATE Cacao)
target_include_directories(HelloTriangle PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/D3D12MA")
add_custom_command(TARGET HelloTriangle POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/demos/hello_triangle.slang"
    "$<TARGET_FILE_DIR:HelloTriangle>/hello_triangle.slang")

# ==================== 3D Scene Demo ====================
add_executable(Scene3D demos/scene_3d.cpp)
target_link_libraries(Scene3D PRIVATE Cacao)
target_include_directories(Scene3D PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/D3D12MA")
add_custom_command(TARGET Scene3D POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/demos/scene_3d.slang"
    "$<TARGET_FILE_DIR:Scene3D>/scene_3d.slang")

# ==================== Textured Quad Demo ====================
add_executable(TexturedQuad demos/textured_quad.cpp)
target_link_libraries(TexturedQuad PRIVATE Cacao)
target_include_directories(TexturedQuad PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/D3D12MA")
add_custom_command(TARGET TexturedQuad POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/demos/textured_quad.slang"
    "$<TARGET_FILE_DIR:TexturedQuad>/textured_quad.slang")

# ==================== Cornell Box Ray Tracing Demo ====================
add_executable(CornellBox demos/cornell_box.cpp)
target_link_libraries(CornellBox PRIVATE Cacao)
target_include_directories(CornellBox PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/D3D12MA")
add_custom_command(TARGET CornellBox POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/demos/cornell_box.slang"
    "$<TARGET_FILE_DIR:CornellBox>/cornell_box.slang")

# ==================== Compute Demo ====================
add_executable(ComputeDemo demos/compute_demo.cpp)
# target_compile_definitions(ComputeDemo PRIVATE CACAO_USE_VULKAN)
target_link_libraries(ComputeDemo PRIVATE Cacao)
target_include_directories(ComputeDemo PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/D3D12MA")
add_custom_command(TARGET ComputeDemo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/demos/compute_demo.slang"
    "$<TARGET_FILE_DIR:ComputeDemo>/compute_demo.slang")


# ==================== Shadow Map Demo ====================
add_executable(ShadowMap demos/shadow_map.cpp)
target_compile_definitions(ShadowMap PRIVATE CACAO_USE_VULKAN)
target_link_libraries(ShadowMap PRIVATE Cacao)
target_include_directories(ShadowMap PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/D3D12MA")
add_custom_command(TARGET ShadowMap POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/demos/shadow_map.slang"
    "$<TARGET_FILE_DIR:ShadowMap>/shadow_map.slang")

# ==================== DX12 Raw Benchmark ====================
if(WIN32 AND CACAO_BACKEND_D3D12)
    add_executable(DX12Benchmark DX12Benchmark.cpp)
    target_link_libraries(DX12Benchmark PRIVATE d3d12 dxgi d3dcompiler)
endif()

# ==================== CTest Conformance Tests ====================
enable_testing()
add_executable(ConformanceTest tests/conformance_test.cpp)
target_link_libraries(ConformanceTest PRIVATE Cacao)
add_custom_command(TARGET ConformanceTest POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/sprite.slang"
    "$<TARGET_FILE_DIR:ConformanceTest>/sprite.slang")
add_test(NAME ConformanceTest COMMAND ConformanceTest)

if(WIN32)
    add_executable(BackendPresentationVertexTest tests/backend_presentation_vertex.cpp)
    target_link_libraries(BackendPresentationVertexTest PRIVATE Cacao)
    target_include_directories(BackendPresentationVertexTest PRIVATE third_party/D3D12MA)
    add_executable(PortableSceneTest tests/portable_scene.cpp)
    target_link_libraries(PortableSceneTest PRIVATE Cacao)
    target_include_directories(PortableSceneTest PRIVATE third_party/D3D12MA)
    foreach(backend IN ITEMS D3D11 D3D12 VULKAN WEBGPU OPENGL)
        if(CACAO_BACKEND_${backend})
            string(TOLOWER "${backend}" backend_name)
            add_test(NAME Backend.PortableScene.${backend_name} COMMAND PortableSceneTest
                    "${backend_name}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/portable_scene.slang"
                    "${CMAKE_CURRENT_BINARY_DIR}/shader_cache_portable_scene/${backend_name}"
                    "${CMAKE_CURRENT_BINARY_DIR}/portable-scene-${backend_name}.rgba")
            set_tests_properties(Backend.PortableScene.${backend_name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 90)
            foreach(test_mode IN ITEMS present vertex)
                add_test(NAME Backend.PresentationVertex.${backend_name}.${test_mode} COMMAND BackendPresentationVertexTest
                    "${backend_name}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/backend_presentation_vertex.slang"
                    "${CMAKE_CURRENT_BINARY_DIR}/shader_cache_presentation_vertex/${backend_name}" "${test_mode}")
                set_tests_properties(Backend.PresentationVertex.${backend_name}.${test_mode} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
            endforeach()
        endif()
    endforeach()
endif()

# Opt-in long queue/raster timing probe; CTest runs only the correctness cases.
if(CACAO_BACKEND_WEBGPU)
    add_executable(WebGPUQueueCompletionTest tests/webgpu_queue_completion.cpp)
    target_link_libraries(WebGPUQueueCompletionTest PRIVATE Cacao)
    if(WIN32)
        target_link_libraries(WebGPUQueueCompletionTest PRIVATE user32)
    endif()
    add_test(NAME Backend.WebGPU.QueueCompletion COMMAND WebGPUQueueCompletionTest --correctness)
    add_test(NAME Backend.WebGPU.DeviceLost COMMAND WebGPUQueueCompletionTest --lost)
    set_tests_properties(Backend.WebGPU.QueueCompletion Backend.WebGPU.DeviceLost
        PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
endif()

add_executable(ResourceRegressionTest tests/resource_regressions.cpp)
target_link_libraries(ResourceRegressionTest PRIVATE Cacao)
add_test(NAME Resources.Reflection COMMAND ResourceRegressionTest)
if(CACAO_BACKEND_D3D11)
    add_test(NAME Resources.D3D11 COMMAND ResourceRegressionTest d3d11)
    set_tests_properties(Resources.D3D11 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)
endif()
if(CACAO_BACKEND_D3D12)
    add_executable(D3D12ResourceTest tests/d3d12_resources.cpp)
    target_link_libraries(D3D12ResourceTest PRIVATE Cacao)
    target_include_directories(D3D12ResourceTest PRIVATE third_party/D3D12MA)
    add_test(NAME Resources.D3D12.Sparse COMMAND D3D12ResourceTest sparse)
    add_test(NAME Resources.D3D12.VRS COMMAND D3D12ResourceTest vrs)
    set_tests_properties(Resources.D3D12.Sparse Resources.D3D12.VRS PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)
endif()
endif()
