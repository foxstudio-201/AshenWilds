add_library(ashen_direct_renderer STATIC
    src/windows/DirectRenderer.cpp src/windows/DirectShader.cpp src/windows/DirectImages.cpp src/windows/DirectDraw.cpp
    src/windows/DirectFrame.cpp)
target_include_directories(ashen_direct_renderer PUBLIC src/windows)
target_link_libraries(ashen_direct_renderer PUBLIC d3d11 d3d12 d3dcompiler dxgi dxguid)

find_program(ASHEN_GLSLANG NAMES glslang glslangValidator HINTS "${PROJECT_SOURCE_DIR}/out/directx-tools")
find_program(ASHEN_SPIRV_CROSS NAMES spirv-cross HINTS "${PROJECT_SOURCE_DIR}/out/directx-tools/spirv-build/Release")
find_program(ASHEN_FXC NAMES fxc HINTS ${sdk_bins})
if(NOT ASHEN_GLSLANG)
    FetchContent_Declare(ashen_glslang_tool
        URL https://github.com/KhronosGroup/glslang/releases/download/16.7.0/glslang-16.7.0-windows-x86_64-release.zip
        URL_HASH SHA256=33ac52645145fe2f31f4d7bd451d9b5b8843a38d43efb8945aab49cc9fe28ae1
        SOURCE_SUBDIR unused)
    FetchContent_MakeAvailable(ashen_glslang_tool)
    file(GLOB_RECURSE glslang_tools "${ashen_glslang_tool_SOURCE_DIR}/glslang.exe")
    list(GET glslang_tools 0 ASHEN_GLSLANG)
endif()
if(NOT ASHEN_SPIRV_CROSS)
    set(SPIRV_CROSS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_CLI ON CACHE BOOL "" FORCE)
    FetchContent_Declare(ashen_spirv_cross
        URL https://codeload.github.com/KhronosGroup/SPIRV-Cross/tar.gz/13096d49ecd14db2819f924401c72760079aee7e
        URL_HASH SHA256=eaa4ad59c484f620d2ae7cf35c7e41ed63344aa49ee69bef4644d3a9ae3b8c2e)
    FetchContent_MakeAvailable(ashen_spirv_cross)
    set(ASHEN_SPIRV_CROSS "$<TARGET_FILE:spirv-cross>")
    set(shader_compiler_dependency spirv-cross)
endif()
if(ASHEN_GLSLANG AND ASHEN_SPIRV_CROSS AND ASHEN_FXC)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    file(GLOB stages CONFIGURE_DEPENDS shaders/*.vs shaders/*.fs shaders/*.vert shaders/*.frag)
    file(GLOB shader_includes CONFIGURE_DEPENDS shaders/*.glsl)
    set(direct_shaders "${CMAKE_CURRENT_BINARY_DIR}/direct-shaders")
    set(bytecode "${direct_shaders}/default.vs.cso" "${direct_shaders}/default.ps.cso")
    foreach(stage IN LISTS stages)
        get_filename_component(name "${stage}" NAME_WE)
        if(stage MATCHES "\\.(vs|vert)$")
            list(APPEND bytecode "${direct_shaders}/${name}.vs.cso")
        else()
            list(APPEND bytecode "${direct_shaders}/${name}.ps.cso")
        endif()
    endforeach()
    add_custom_command(OUTPUT ${bytecode}
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/directx_shaders.py"
            --source "${CMAKE_SOURCE_DIR}/shaders" --output "${direct_shaders}"
            --glslang "${ASHEN_GLSLANG}" --cross "${ASHEN_SPIRV_CROSS}" --fxc "${ASHEN_FXC}"
        DEPENDS ${stages} ${shader_includes} ${shader_compiler_dependency} tools/directx_shaders.py VERBATIM)
    foreach(pair "vs;vertexMain" "ps;pixelMain")
        list(GET pair 0 stage)
        list(GET pair 1 entry)
        set(file "${direct_shaders}/blit.${stage}.cso")
        add_custom_command(OUTPUT "${file}" COMMAND ${CMAKE_COMMAND} -E make_directory "${direct_shaders}"
            COMMAND "${ASHEN_FXC}" /nologo /T "${stage}_5_0" /E "${entry}" /O3 /Fo "${file}" "${PROJECT_SOURCE_DIR}/shaders/blit.hlsl"
            DEPENDS shaders/blit.hlsl VERBATIM)
        list(APPEND bytecode "${file}")
    endforeach()
    add_custom_target(ashen_direct_shaders DEPENDS ${bytecode})
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_direct_renderer.cpp")
    add_executable(check_direct_renderer EXCLUDE_FROM_ALL tests/check_direct_renderer.cpp)
    target_link_libraries(check_direct_renderer PRIVATE ashen_direct_renderer)
    add_dependencies(check_direct_renderer ashen_direct_shaders)
    enable_testing()
    add_test(NAME direct_renderer COMMAND check_direct_renderer "${direct_shaders}")
    endif()
else()
    message(FATAL_ERROR "The Windows renderer requires glslang, spirv-cross and Windows SDK fxc. Set ASHEN_GLSLANG, ASHEN_SPIRV_CROSS and ASHEN_FXC to the compiler paths.")
endif()
include(cmake/DirectRaylib.cmake)
