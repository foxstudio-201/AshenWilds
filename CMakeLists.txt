cmake_minimum_required(VERSION 3.21)
project(AshenWilds VERSION 0.5.7 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 4.0)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
include(FetchContent)
FetchContent_Declare(raylib
    URL https://codeload.github.com/raysan5/raylib/tar.gz/refs/tags/5.5
    URL_HASH SHA256=aea98ecf5bc5c5e0b789a76de0083a21a70457050ea4cc2aec7566935f5e258e
)
FetchContent_MakeAvailable(raylib)
include(cmake/RaylibModels.cmake)
target_compile_definitions(raylib PRIVATE SUPPORT_FILEFORMAT_JPG=1 SUPPORT_FILEFORMAT_TGA=1 SUPPORT_FILEFORMAT_PSD=1 SUPPORT_FILEFORMAT_HDR=1)

set(mc_core src/third_party/mc-terrain)
add_library(overworld_263 STATIC
    src/world/Overworld263.cpp src/world/StreamPlanner.cpp src/world/Carvers263.cpp src/world/SkyIslands.cpp src/world/Landscape.cpp
    ${mc_core}/src/terrain.cpp ${mc_core}/src/terrain_model.cpp
    ${mc_core}/src/ir.cpp ${mc_core}/src/seed_tables.cpp
    ${mc_core}/src/rng.cpp ${mc_core}/src/volume_eval.cpp ${mc_core}/src/biome.cpp)
target_include_directories(overworld_263 PRIVATE src ${mc_core} ${mc_core}/include)
if(MSVC)
    target_compile_options(overworld_263 PRIVATE /fp:precise /utf-8)
else()
    target_compile_options(overworld_263 PRIVATE -ffp-contract=off)
endif()

add_executable(AshenWilds
    src/main.cpp
    src/core/PerformanceStats.cpp src/core/DiscordPresence.cpp
    src/world/Caves.cpp
    src/world/VoxelWorld.cpp src/world/TreeFelling.cpp src/world/Desert.cpp src/world/Goblins.cpp src/world/Weather.cpp src/world/RealmChat.cpp
    src/world/PlayerMotion.cpp src/world/ModelCollision.cpp
    src/ui/Inventory.cpp
    src/ui/Workbench.cpp
    src/ui/DragonCompanions.cpp
    src/ui/CreativeCatalogue.cpp
    src/render/FootEffects.cpp
    src/render/DroppedItems.cpp
    src/render/DragonSpear.cpp
    src/render/MineralGlow.cpp
    src/render/WorldMap.cpp
    src/render/GoblinRenderer.cpp src/render/GoblinRagdoll.cpp src/render/RealmView.cpp src/render/HeldPoseProfile.cpp
    src/render/WeatherEffects.cpp
    src/render/CutoutTexture.cpp
    src/render/StarSystem.cpp
    src/ui/Hotbar.cpp
    src/ui/OrbitalMap.cpp
    src/ui/WorldScreens.cpp
    src/ui/ChatOverlay.cpp
    src/ui/WorldGallery.cpp
    src/ui/RealmGameplay.cpp
    src/core/CharacterLibrary.cpp
    src/render/LookThumbnails.cpp
    src/ui/SkinLibrary.cpp
    src/core/ImageFile.cpp
    src/ui/GuildUI.cpp
    src/ui/Preferences.cpp
    src/core/GameAudio.cpp src/core/SpatialAudio.cpp src/core/SurroundDevice.cpp
    src/core/Controls.cpp
    src/core/UiText.cpp
    src/ui/AppearanceEditors.cpp
    src/render/CapePrint.cpp
    src/core/Appearance.cpp
    src/render/Wardrobe.cpp
    src/render/Cloak.cpp
    src/ui/DressingRoom.cpp
    src/core/ModRegistry.cpp
    src/core/PlayerSkinImport.cpp
    src/ui/ModScreen.cpp
    src/render/BlockLibrary.cpp
    src/render/GraphicsSettings.cpp
    src/render/MotionVectors.cpp
    src/render/HardwareFX.cpp
    src/render/Ragdoll.cpp
    src/render/PlayerRig.cpp
    src/render/TravelerAnimator.cpp
    src/render/TitleScene.cpp
    src/ui/CharacterProfile.cpp
    src/ui/TitleScreen.cpp
)
target_compile_definitions(AshenWilds PRIVATE ASHEN_VERSION="${PROJECT_VERSION}")
target_include_directories(AshenWilds PRIVATE src ${raylib_SOURCE_DIR}/src/external)
target_link_libraries(AshenWilds PRIVATE raylib overworld_263)
target_sources(AshenWilds PRIVATE src/world/Dragons.cpp src/render/DragonRenderer.cpp src/render/DragonTail.cpp src/render/DragonClearance.cpp src/render/PlasmaEffects.cpp src/render/ForgeEffects.cpp)
target_sources(AshenWilds PRIVATE src/world/Fish.cpp src/render/FishRenderer.cpp)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_world.cpp")
add_executable(check_turn_physics EXCLUDE_FROM_ALL tests/check_turn_physics.cpp tests/check_worn_contacts.cpp src/render/Wardrobe.cpp
    src/render/Cloak.cpp src/render/CapePrint.cpp src/core/Appearance.cpp src/core/ImageFile.cpp)
target_include_directories(check_turn_physics PRIVATE src ${raylib_SOURCE_DIR}/src/external)
target_link_libraries(check_turn_physics PRIVATE raylib)
if(WIN32)
    target_link_libraries(check_turn_physics PRIVATE comdlg32 windowscodecs ole32)
endif()

add_executable(check_traveler_animation EXCLUDE_FROM_ALL tests/check_traveler_animation.cpp src/render/TravelerAnimator.cpp)
target_include_directories(check_traveler_animation PRIVATE src)
target_link_libraries(check_traveler_animation PRIVATE raylib)

add_executable(check_world EXCLUDE_FROM_ALL tests/check_world.cpp tests/check_goblins.cpp src/render/FootEffects.cpp src/render/WeatherEffects.cpp src/world/Caves.cpp src/world/VoxelWorld.cpp src/world/TreeFelling.cpp src/world/Desert.cpp src/world/Goblins.cpp src/world/Weather.cpp src/world/RealmChat.cpp src/world/PlayerMotion.cpp)
target_sources(check_world PRIVATE tests/check_sky_islands.cpp tests/check_dragons.cpp src/world/Dragons.cpp src/render/DragonTail.cpp src/render/DragonClearance.cpp tests/check_goblin_ragdoll.cpp src/render/GoblinRagdoll.cpp)
target_include_directories(check_world PRIVATE src)
target_sources(check_world PRIVATE src/world/Fish.cpp)
target_sources(check_world PRIVATE src/render/HeldPoseProfile.cpp src/world/ModelCollision.cpp)
target_link_libraries(check_world PRIVATE raylib overworld_263)

add_executable(check_voxel_lighting EXCLUDE_FROM_ALL tests/check_voxel_lighting.cpp)
target_include_directories(check_voxel_lighting PRIVATE src)

add_executable(check_ik EXCLUDE_FROM_ALL tests/check_ik.cpp src/render/PlayerRig.cpp)
target_include_directories(check_ik PRIVATE src)
target_link_libraries(check_ik PRIVATE raylib)
endif()

if(WIN32)
    target_sources(AshenWilds PRIVATE src/windows/GameWindowIcon.cpp)
    target_link_libraries(AshenWilds PRIVATE comdlg32 windowscodecs ole32 shell32)
    find_path(ASHEN_DISCORD_SDK_ROOT include/discordpp.h
        HINTS ENV ASHEN_DISCORD_SDK_ROOT "${PROJECT_SOURCE_DIR}/third_party/discord_social_sdk"
        DOC "Discord Social SDK directory containing include, lib and bin")
    if(ASHEN_DISCORD_SDK_ROOT)
        set(discord_dll "${ASHEN_DISCORD_SDK_ROOT}/bin/release/discord_partner_sdk.dll")
        set(discord_lib "${ASHEN_DISCORD_SDK_ROOT}/lib/release/discord_partner_sdk.lib")
        set(discord_notice "${ASHEN_DISCORD_SDK_ROOT}/License-Notices.txt")
        foreach(required "${discord_dll}" "${discord_lib}" "${discord_notice}" "${ASHEN_DISCORD_SDK_ROOT}/include/cdiscord.h")
            if(NOT EXISTS "${required}")
                message(FATAL_ERROR "Incomplete Discord Social SDK: ${required}")
            endif()
        endforeach()
        set_source_files_properties(src/core/DiscordPresence.cpp PROPERTIES
            COMPILE_DEFINITIONS ASHEN_DISCORD_SOCIAL=1 INCLUDE_DIRECTORIES "${ASHEN_DISCORD_SDK_ROOT}/include")
        target_link_libraries(AshenWilds PRIVATE "${discord_lib}")
        add_custom_command(TARGET AshenWilds POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${discord_dll}" "$<TARGET_FILE_DIR:AshenWilds>/discord_partner_sdk.dll"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${discord_notice}" "$<TARGET_FILE_DIR:AshenWilds>/Discord-License-Notices.txt" VERBATIM)
    endif()
    set(ASHEN_NGX_ROOT "${CMAKE_SOURCE_DIR}/unreal/Plugins/DLSS/Source/ThirdParty/NGX" CACHE PATH "NGX SDK directory containing Include and Lib/x64")
    set(ASHEN_DLSS_DLL "${CMAKE_SOURCE_DIR}/unreal/Plugins/DLSS/Binaries/ThirdParty/Win64/nvngx_dlss.dll" CACHE FILEPATH "Production DLSS Super Resolution runtime")
    if(MSVC AND EXISTS "${ASHEN_NGX_ROOT}/Include/nvsdk_ngx.h" AND EXISTS "${ASHEN_DLSS_DLL}")
        target_include_directories(AshenWilds SYSTEM PRIVATE "${ASHEN_NGX_ROOT}/Include")
        target_link_libraries(AshenWilds PRIVATE "${ASHEN_NGX_ROOT}/Lib/x64/nvsdk_ngx_s.lib")
        target_compile_definitions(AshenWilds PRIVATE ASHEN_NGX=1)
        add_custom_command(TARGET AshenWilds POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ASHEN_DLSS_DLL}" "$<TARGET_FILE_DIR:AshenWilds>/nvngx_dlss.dll"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ASHEN_NGX_ROOT}/LICENSE.txt" "$<TARGET_FILE_DIR:AshenWilds>/NVIDIA-NGX-LICENSE.txt")
    endif()
    file(GLOB sdk_bins "C:/Program Files (x86)/Windows Kits/10/bin/*/x64")
    list(SORT sdk_bins COMPARE NATURAL ORDER DESCENDING)
    include(cmake/DirectRenderer.cmake)
    find_program(ASHEN_DXC dxc HINTS ${sdk_bins})
    if(ASHEN_DXC)
        add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/contact_dxr.h"
            COMMAND "${ASHEN_DXC}" -T cs_6_5 -E main -O3 -Vn contactDXIL -Fh "${CMAKE_CURRENT_BINARY_DIR}/contact_dxr.h" "${CMAKE_SOURCE_DIR}/shaders/contact.hlsl"
            DEPENDS shaders/contact.hlsl VERBATIM)
        target_sources(AshenWilds PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/contact_dxr.h")
        target_include_directories(AshenWilds PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
        target_compile_definitions(AshenWilds PRIVATE ASHEN_DXR=1)
    endif()
    target_link_libraries(AshenWilds PRIVATE ashen_direct_renderer)
    enable_language(RC)
    set(icon_file "${CMAKE_CURRENT_SOURCE_DIR}/assets/branding/AshenWilds.ico")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${icon_file}")
    file(SHA256 "${icon_file}" icon_hash)
    configure_file(src/windows/App.rc.in AshenWilds.rc @ONLY)
    target_sources(AshenWilds PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/AshenWilds.rc")
else()
    target_sources(AshenWilds PRIVATE src/render/GLCommands.cpp)
endif()
if(MSVC)
    target_compile_options(AshenWilds PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8> $<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/permissive-> $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
    target_link_options(AshenWilds PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
else()
    target_compile_options(AshenWilds PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_spatial_audio.cpp")
add_executable(check_spatial_audio EXCLUDE_FROM_ALL
    tests/check_spatial_audio.cpp src/core/SpatialAudio.cpp src/core/SurroundDevice.cpp)
target_include_directories(check_spatial_audio PRIVATE src)
target_link_libraries(check_spatial_audio PRIVATE raylib)
endif()

# Keep optional test programs out of the game distribution.
get_property(build_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(target IN LISTS build_targets)
    if(target MATCHES "^check_")
        set_target_properties(${target} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests"
            RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/tests/Release")
    endif()
endforeach()

add_custom_target(stage_assets ALL)
add_dependencies(AshenWilds stage_assets)
add_custom_command(TARGET stage_assets POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:AshenWilds>/art/player"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/art/player/Male-Rigged.blend" "${CMAKE_SOURCE_DIR}/art/player/Female-Rigged.blend"
        "$<TARGET_FILE_DIR:AshenWilds>/art/player" VERBATIM)
add_custom_command(TARGET stage_assets POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:AshenWilds>/art/world"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/art/world/grass_species.json" "${CMAKE_SOURCE_DIR}/art/world/export_grasses.py" "${CMAKE_SOURCE_DIR}/art/world/build_meadow_grass.py" "$<TARGET_FILE_DIR:AshenWilds>/art/world"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/art/world/Decrus-024.blend" "${CMAKE_SOURCE_DIR}/art/world/build_decrus.py" "$<TARGET_FILE_DIR:AshenWilds>/art/world"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/art/world/import_hytale_media.py" "${CMAKE_SOURCE_DIR}/art/world/sync_world_textures.py" "${CMAKE_SOURCE_DIR}/art/world/paint_realm.py" "$<TARGET_FILE_DIR:AshenWilds>/art/world" VERBATIM)
file(GLOB grass_blends CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/art/world/blend/grass/*.blend")
add_custom_command(TARGET stage_assets POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:AshenWilds>/art/world/blend/grass"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${grass_blends} "$<TARGET_FILE_DIR:AshenWilds>/art/world/blend/grass"
    VERBATIM)
add_custom_command(TARGET stage_assets POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/art/world/blend/cactus" "$<TARGET_FILE_DIR:AshenWilds>/art/world/blend/cactus"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/art/world/build_cactus.py" "${CMAKE_SOURCE_DIR}/art/world/timber_profile.py" "$<TARGET_FILE_DIR:AshenWilds>/art/world" VERBATIM)
add_custom_command(TARGET stage_assets POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/art/world/blend/desert" "$<TARGET_FILE_DIR:AshenWilds>/art/world/blend/desert"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/art/world/desert" "$<TARGET_FILE_DIR:AshenWilds>/art/world/desert"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/art/world/build_desert.py" "$<TARGET_FILE_DIR:AshenWilds>/art/world" VERBATIM)
add_custom_command(TARGET stage_assets POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/art/world/blend/stairs" "$<TARGET_FILE_DIR:AshenWilds>/art/world/blend/stairs"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/art/world/build_stairs.py" "$<TARGET_FILE_DIR:AshenWilds>/art/world" VERBATIM)
add_custom_command(TARGET stage_assets POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/art/world/blend/mining" "$<TARGET_FILE_DIR:AshenWilds>/art/world/blend/mining"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/art/world/build_minerals.py" "${CMAKE_SOURCE_DIR}/art/world/block_materials.py" "$<TARGET_FILE_DIR:AshenWilds>/art/world" VERBATIM)
add_custom_command(TARGET stage_assets POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/art/world/blend/trees" "$<TARGET_FILE_DIR:AshenWilds>/art/world/blend/trees"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/art/world/build_tree_layouts.py" "$<TARGET_FILE_DIR:AshenWilds>/art/world" VERBATIM)
add_custom_command(TARGET stage_assets POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:AshenWilds>/tools"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/tools/import_player_skin.py"
        "$<TARGET_FILE_DIR:AshenWilds>/tools" VERBATIM)
set(runtime_folders assets mods)
if(NOT WIN32)
    list(APPEND runtime_folders shaders)
endif()
foreach(folder IN LISTS runtime_folders)
    add_custom_command(TARGET stage_assets POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/${folder}" "$<TARGET_FILE_DIR:AshenWilds>/${folder}"
        VERBATIM)
endforeach()
if(WIN32)
    add_dependencies(stage_assets ashen_direct_shaders)
    add_custom_command(TARGET stage_assets POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${direct_shaders}" "$<TARGET_FILE_DIR:AshenWilds>/shaders/direct")
endif()
add_custom_command(TARGET stage_assets POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${raylib_SOURCE_DIR}/LICENSE" "$<TARGET_FILE_DIR:AshenWilds>/raylib-LICENSE.txt")
