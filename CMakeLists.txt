# VKN
#
# Three programs and the vendored math library. Each program has its own main(), which is why
# each one is its own target. The memory monitor is not a target: it is two files, and each
# program that wants it compiles them.
#
# One build tree holds both configurations:
#
#   cmake --preset x64
#   cmake --build --preset x64-Debug
#
# CMakePresets.json holds the generator, the toolset and the build directory, so an IDE picks
# the same ones the scripts do. The toolset is pinned to v145, Visual Studio 2026, on purpose: a
# machine with more than one set of Build Tools installed will otherwise take whichever is
# newest. vcpkg builds protobuf with the newest compiler it finds, and a library built by a
# newer compiler than the engine's may not link, so the two must match.

cmake_minimum_required(VERSION 3.25)

# C is here for SDL3, which is a C library. Our own code is all C++.
project(VKN LANGUAGES CXX C)

if (NOT MSVC)
    message(FATAL_ERROR
            "MemoryMonitor uses SRWLOCK and _aligned_malloc, which are Microsoft only. "
            "See \"It does not build outside Windows and MSVC\" in README.md.")
endif ()

# Vulkan's SDK, GNS and SDL are set up for x64 here, so a 32 bit compiler stops now with a clear reason.
if (NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "VKN builds for x64 only. Configure with: cmake --preset x64")
endif ()

# Debug and Release only. CMake would otherwise add RelWithDebInfo and MinSizeRel, which
# nothing here has ever been built with.
if (CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_CONFIGURATION_TYPES "Debug;Release" CACHE STRING "" FORCE)
endif ()

# CMake hands MSVC /DWIN32 and /D_WINDOWS. The engine never had them, so they are taken out.
string(REGEX REPLACE "[-/]D[ ]*WIN32" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
string(REGEX REPLACE "[-/]D[ ]*_WINDOWS" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
string(STRIP "${CMAKE_CXX_FLAGS}" CMAKE_CXX_FLAGS)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CommonSettings)

# Programs and libraries land here, one folder per configuration. The scripts look for them in
# bin/x64 too. The $<CONFIG> is written out so CMake does not append a second config folder of
# its own.
set(VKN_OUTPUT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/bin/x64/$<CONFIG>")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${VKN_OUTPUT_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${VKN_OUTPUT_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${VKN_OUTPUT_DIR}")
set(CMAKE_PDB_OUTPUT_DIRECTORY "${VKN_OUTPUT_DIR}")

# The program that the IDE starts
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT VKN)


# =============== MemoryMonitor ===============
#
# Not a target. The monitor is two files, and each program that wants it compiles them, which
# is exactly what README.md tells anyone else to do with it: put include/ on the include path
# and compile the .cpp.
#
# It used to be a static library. That made Main.cpp's call to MemoryMonitor::GetStats() load
# bearing, because a linker only takes the parts of a static library that something asks for,
# and with no call the operator new replacement was quietly left out. Compiled straight into
# each program, it is always there and that trap is gone.

set(MEMORYMONITOR_SOURCES
        src/utils/MemoryMonitor.cpp
        include/utils/MemoryMonitor.h
)


# =============== MathLibrary ===============
#
# The headers are split out into their own interface target. MemoryMonitorDemo needs to
# reach Vector.h but must not link the library, and this says so in one line.

add_library(MathLibraryHeaders INTERFACE)
target_include_directories(MathLibraryHeaders INTERFACE
        external/MathLibrary/include
        external/glm
)

# Globbed because these headers are browsing material for the IDE. They compile nothing:
# the three .cpp files below are the build, and they are listed by hand.
file(GLOB MATHLIBRARY_HEADERS CONFIGURE_DEPENDS "external/MathLibrary/include/*.h")

add_library(MathLibrary STATIC
        # DebugUtlities.cpp needs glm, vendored next door under external/glm
        external/MathLibrary/include/DebugUtlities.cpp
        external/MathLibrary/include/Fourier.cpp
        external/MathLibrary/include/Randomizer.cpp
        ${MATHLIBRARY_HEADERS}
)
target_link_libraries(MathLibrary PUBLIC MathLibraryHeaders)
vkn_apply_common_settings(MathLibrary)


# =============== VKN ===============
#
# The engine. Everything under src/ and include/ belongs to it, the memory monitor included.

# Vulkan comes from the installed SDK and is never vendored. There is nothing to ship
# either: vulkan-1.dll already sits in System32, put there by the graphics driver, and the
# validation layers are found by the loader wherever the SDK installed them.
find_package(Vulkan QUIET)
if (NOT Vulkan_FOUND)
    message(FATAL_ERROR
            "The Vulkan SDK was not found. Install it from https://vulkan.lunarg.com, then open "
            "a new terminal so that VULKAN_SDK is set.")
endif ()
if (NOT Vulkan_GLSLC_EXECUTABLE)
    message(FATAL_ERROR
            "The Vulkan SDK was found at ${Vulkan_INCLUDE_DIR} but glslc.exe was not. Shaders "
            "cannot be compiled without it. A full SDK install ships it under Bin.")
endif ()
# vcpkg builds protobuf, which GNS needs. The x64 preset loads vcpkg's toolchain file from
# VCPKG_ROOT, and that file sets VCPKG_TOOLCHAIN. Without it, protobuf is never built.
if (NOT VCPKG_TOOLCHAIN)
    message(FATAL_ERROR
            "vcpkg was not loaded. Clone https://github.com/microsoft/vcpkg, run its "
            "bootstrap-vcpkg.bat, set VCPKG_ROOT to its folder, then open a new terminal and "
            "configure with the x64 preset on a fresh build tree.")
endif ()

# SDL3 is built from source at a pinned tag rather than vendored as binaries, so a fresh
# clone of this repository builds without a prepared machine. Shared, because that is how
# SDL ships and what it recommends.
include(FetchContent)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-3.2.18
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE
)
FetchContent_MakeAvailable(SDL3)
# No step here copies SDL3.dll next to the exe, and none is needed. SDL is brought in as a
# subdirectory after CMAKE_RUNTIME_OUTPUT_DIRECTORY is set above, so its own targets inherit
# it and SDL3.dll is built straight into bin/x64/<configuration>/. Scope those output
# directories per target one day and the dll stops arriving, and the engine will not start.

# Valve's GameNetworkingSockets (GNS), built from source as a static lib. Its one outside
# need, protobuf, comes from vcpkg through vcpkg.json. BCrypt is the crypto built into
# Windows, so OpenSSL is never built. USE_CRYPTO is a cache variable in GNS, so it must be
# set in the cache too, or the first configure falls back to OpenSSL.
set(USE_CRYPTO "BCrypt" CACHE STRING "" FORCE)
set(BUILD_SHARED_LIB OFF)
set(BUILD_STATIC_LIB ON)
set(BUILD_EXAMPLES OFF)
set(BUILD_TESTS OFF)
set(BUILD_TOOLS OFF)
set(Protobuf_USE_STATIC_LIBS ON)
FetchContent_Declare(GameNetworkingSockets
        GIT_REPOSITORY https://github.com/ValveSoftware/GameNetworkingSockets.git
        GIT_TAG v1.6.1
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE
        SYSTEM
)
FetchContent_MakeAvailable(GameNetworkingSockets)

# Everything under src/ and include/ is the engine. Add a file anywhere in either tree and
# the next build picks it up, with no edit here. CONFIGURE_DEPENDS is what makes CMake look
# at the folders again on every build rather than only when this file changes.
file(GLOB_RECURSE ENGINE_SOURCES CONFIGURE_DEPENDS "src/*.cpp")
file(GLOB_RECURSE ENGINE_HEADERS CONFIGURE_DEPENDS "include/*.h")

add_executable(VKN
        Main.cpp
        ${ENGINE_SOURCES}
        ${ENGINE_HEADERS}
)

# Its own headers, reached as "core/Window.h" and "utils/MemoryMonitor.h"
target_include_directories(VKN PRIVATE include)
# stb_image and tiny_obj_loader, reached as "stb_image.h" and "tiny_obj_loader.h" respectively. SYSTEM marks them as someone else's code, so its
# warnings stay out of our build output.
target_include_directories(VKN SYSTEM PRIVATE external/stb)
target_include_directories(VKN SYSTEM PRIVATE external/tinyobjloader)
target_link_libraries(VKN PRIVATE MathLibrary SDL3::SDL3 Vulkan::Vulkan GameNetworkingSockets::static)

# glm defaults to the OpenGL depth range of -1 to 1. Vulkan's is 0 to 1, and a projection
# matrix built for the wrong one is wrong quietly: things still draw, at the wrong depth.
# GLM_FORCE_RADIANS only removes a deprecated degrees path, but it is worth being explicit.
target_compile_definitions(VKN PRIVATE
        GLM_FORCE_DEPTH_ZERO_TO_ONE
        GLM_FORCE_RADIANS
)

vkn_apply_common_settings(VKN)

# Shaders. Drop a .vert or .frag into shaders/ and the next build compiles it to SPIR-V, the
# same way a new .cpp under src/ is picked up. Change one shader and only that one is
# compiled again, because each has its own rule keyed on its own file.
#
# The SPIR-V keeps the folder layout it had under shaders/, and keeps the stage in its name:
# triangle.vert becomes shaders/triangle.vert.spv. Dropping the stage would make
# triangle.vert and triangle.frag fight over one output file.
file(GLOB_RECURSE SHADER_SOURCES CONFIGURE_DEPENDS
        "shaders/*.vert"
        "shaders/*.frag"
        "shaders/*.comp"
        "shaders/*.geom"
        "shaders/*.tesc"
        "shaders/*.tese"
)

set(SPIRV_FILES "")
foreach (shader IN LISTS SHADER_SOURCES)
    file(RELATIVE_PATH shader_relative "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${shader}")
    set(spirv "${VKN_OUTPUT_DIR}/shaders/${shader_relative}.spv")
    get_filename_component(spirv_directory "${spirv}" DIRECTORY)
    add_custom_command(
            OUTPUT "${spirv}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${spirv_directory}"
            COMMAND "${Vulkan_GLSLC_EXECUTABLE}" --target-env=vulkan1.3 "${shader}" -o "${spirv}"
            DEPENDS "${shader}"
            COMMENT "glslc shaders/${shader_relative}"
            VERBATIM
    )
    list(APPEND SPIRV_FILES "${spirv}")
endforeach ()

# phong.frag is compiled a second time with RAY_QUERY defined, which turns on its ray query
# shadow code. A module that declares ray query cannot load on a GPU without it, so the plain
# phong.frag.spv above stays for those GPUs. Vulkan 1.3 SPIR-V is 1.6, which ray query needs.
set(phong_source "${CMAKE_CURRENT_SOURCE_DIR}/shaders/phong.frag")
set(phong_ray_query_spirv "${VKN_OUTPUT_DIR}/shaders/phong_ray_query.frag.spv")
add_custom_command(
        OUTPUT "${phong_ray_query_spirv}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${VKN_OUTPUT_DIR}/shaders"
        COMMAND "${Vulkan_GLSLC_EXECUTABLE}" --target-env=vulkan1.3 -DRAY_QUERY "${phong_source}" -o "${phong_ray_query_spirv}"
        DEPENDS "${phong_source}"
        COMMENT "glslc shaders/phong.frag with RAY_QUERY"
        VERBATIM
)
list(APPEND SPIRV_FILES "${phong_ray_query_spirv}")

# SOURCES puts the shaders in the IDE tree, where they can be opened and edited.
add_custom_target(Shaders DEPENDS ${SPIRV_FILES} SOURCES ${SHADER_SOURCES})
add_dependencies(VKN Shaders)

# Assets. Every file under assets/ is copied next to the executable with its folder layout:
# assets/textures/skull_texture.jpg lands in bin/x64/<config>/assets/textures/. Like
# the shaders, each file has its own rule, so only a changed file is copied again.
file(GLOB_RECURSE ASSET_SOURCES CONFIGURE_DEPENDS "assets/*")

set(ASSET_COPIES "")
foreach (asset IN LISTS ASSET_SOURCES)
    file(RELATIVE_PATH asset_relative "${CMAKE_CURRENT_SOURCE_DIR}" "${asset}")
    set(asset_copy "${VKN_OUTPUT_DIR}/${asset_relative}")
    get_filename_component(asset_directory "${asset_copy}" DIRECTORY)
    add_custom_command(
            OUTPUT "${asset_copy}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${asset_directory}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${asset}" "${asset_copy}"
            DEPENDS "${asset}"
            COMMENT "copy ${asset_relative}"
            VERBATIM
    )
    list(APPEND ASSET_COPIES "${asset_copy}")
endforeach ()

add_custom_target(Assets DEPENDS ${ASSET_COPIES} SOURCES ${ASSET_SOURCES})
add_dependencies(VKN Assets)

# =============== GpuTests ===============
#
# Tests for the Vulkan classes that need a real GPU. A hidden SDL window gives GPUContext
# its surface. It compiles only the engine files those classes reach, so it builds fast.
#
# Its test images live under tests/assets/ and are copied next to the executable after
# each build, as tests/assets/..., so they never mix with the game's assets. The brute's model and
# texture come from the game's assets, so the repository holds them once.

add_executable(GpuTests
        tests/GpuTests.cpp
        src/core/LoadVKNModel.cpp
        src/core/ModelLibrary.cpp
        src/core/Paths.cpp
        src/core/animation/Pose.cpp
        src/vulkan/AccelerationStructure.cpp
        src/vulkan/AssetStore.cpp
        src/vulkan/Barriers.cpp
        src/vulkan/Buffer.cpp
        src/vulkan/ComputePipeline.cpp
        src/vulkan/CubeMap.cpp
        src/vulkan/GPUContext.cpp
        src/vulkan/MaterialDescriptors.cpp
        src/vulkan/ObjLoader.cpp
        src/vulkan/SkinnedMeshPool.cpp
        src/vulkan/SkinningPass.cpp
        src/vulkan/StbImage.cpp
        src/vulkan/TemporaryCommandBuffers.cpp
        src/vulkan/Texture.cpp
        src/vulkan/TinyObjLoader.cpp
        ${MEMORYMONITOR_SOURCES}
)
target_include_directories(GpuTests PRIVATE include)
target_include_directories(GpuTests SYSTEM PRIVATE external/stb external/tinyobjloader)
target_link_libraries(GpuTests PRIVATE MathLibrary SDL3::SDL3 Vulkan::Vulkan)
vkn_apply_common_settings(GpuTests)
# The skinning checks run skin.comp
add_dependencies(GpuTests Shaders)
add_custom_command(TARGET GpuTests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/assets" "${VKN_OUTPUT_DIR}/tests/assets"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${VKN_OUTPUT_DIR}/tests/assets/models"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/models/wolf_lizard_06_brute.vknmodel"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/models/wolf_lizard_06_brute.jpg"
        "${VKN_OUTPUT_DIR}/tests/assets/models"
        VERBATIM
)


# =============== MemoryMonitorDemo ===============
#
# A walk through every path the monitor watches, and the subject of scripts/capture-output.sh,
# which is how a change is shown to have moved nothing. It compiles the monitor and reaches the
# math headers, and that is all it needs.

add_executable(MemoryMonitorDemo
        demo/MemoryMonitorDemo.cpp
        ${MEMORYMONITOR_SOURCES}
)
target_include_directories(MemoryMonitorDemo PRIVATE include)
target_link_libraries(MemoryMonitorDemo PRIVATE MathLibraryHeaders)
vkn_apply_common_settings(MemoryMonitorDemo)


# =============== MemoryMonitorTests ===============
#
# /sdl off, and only here.
#
# /sdl overwrites a pointer with a junk address as soon as it is deleted, so a stale pointer
# cannot be used again. The tests delete the same pointer twice on purpose, and under /sdl the
# second delete hands the monitor a wild address instead of a stale one. The monitor reads the
# header in front of the block to decide whether to refuse the free, and reading it at a wild
# address is an access violation. See "It does not survive a truly wild pointer" in the README.
#
# Everything else in this file keeps /sdl. That includes the engine's own copy of the monitor,
# so what ships is still built with it.

add_executable(MemoryMonitorTests
        tests/MemoryMonitorTests.cpp
        ${MEMORYMONITOR_SOURCES}
)
target_include_directories(MemoryMonitorTests PRIVATE include)
vkn_apply_common_settings(MemoryMonitorTests SDL_CHECK OFF)


# =============== EcsTests ===============
#
# The ECS checks, which used to live in Main.cpp and moved out once Main had to become a real
# program rather than a test runner.
#
# Everything under src/ecs is standard C++ with no SDL, no Vulkan and no math library, so this
# builds fast.

file(GLOB_RECURSE ECS_SOURCES CONFIGURE_DEPENDS "src/ecs/*.cpp")
file(GLOB_RECURSE ECS_HEADERS CONFIGURE_DEPENDS "include/ecs/*.h")

# The World allocates from an arena, so every program that compiles the ECS compiles these too.
list(APPEND ECS_SOURCES src/utils/Arena.cpp src/utils/ArenaResource.cpp)
list(APPEND ECS_HEADERS include/utils/Arena.h include/utils/ArenaResource.h)
list(APPEND ECS_HEADERS include/utils/Profiler.h)
list(APPEND ECS_SOURCES src/utils/Profiler.cpp)

# FixedStep, FrameTimeStats (core) and TimestampMath (vulkan) are not ECS, but they need nothing either, so their checks ride along here.
add_executable(EcsTests
        tests/EcsTests.cpp
        src/core/time/FixedStep.cpp
        include/core/time/FixedStep.h
        src/core/time/FrameTimeStats.cpp
        include/core/time/FrameTimeStats.h
        include/vulkan/TimestampMath.h
        src/core/systems/ExpireLifespansSystem.cpp
        include/core/systems/ExpireLifespansSystem.h
        src/game/systems/DestroyDeadEntitiesSystem.cpp
        include/game/systems/DestroyDeadEntitiesSystem.h
        src/core/ModelLibrary.cpp
        include/core/ModelLibrary.h
        src/core/animation/Pose.cpp
        include/core/animation/Pose.h
        src/core/systems/AdvanceAnimatorsSystem.cpp
        include/core/systems/AdvanceAnimatorsSystem.h
        src/core/systems/DrawModelsSystem.cpp
        include/core/systems/DrawModelsSystem.h
        src/core/systems/DrawRenderablesSystem.cpp
        include/core/systems/DrawRenderablesSystem.h
        src/core/systems/StorePreviousStepTransformSystem.cpp
        include/core/systems/StorePreviousStepTransformSystem.h
        ${ECS_SOURCES}
        ${ECS_HEADERS}
)
target_include_directories(EcsTests PRIVATE include)
target_link_libraries(EcsTests PRIVATE MathLibrary)
vkn_apply_common_settings(EcsTests)

# =============== ArenaTests ===============
#
# The arena's checks. Two files and no dependencies.

add_executable(ArenaTests
        tests/ArenaTests.cpp
        src/utils/Arena.cpp
        src/utils/ArenaResource.cpp
        include/utils/Arena.h
        include/utils/ArenaResource.h
)
target_include_directories(ArenaTests PRIVATE include)
vkn_apply_common_settings(ArenaTests)

# =============== PhysicsTests ===============
#
# Physics math and functions check.

add_executable(PhysicsTests
        tests/PhysicsTests.cpp
        src/physics/Quadratic.cpp
        src/physics/RayIntersect.cpp
        src/physics/RigidBody.cpp
        src/physics/Ray.cpp
        src/game/FigureEightPath.cpp
        include/game/FigureEightPath.h
        src/game/PlayerCommand.cpp
        include/game/PlayerCommand.h
        src/physics/Collision2D.cpp
        include/physics/Collision2D.h
        src/physics/Collision3D.cpp
        include/physics/Collision3D.h
        include/physics/Quadratic.h
        include/physics/RayIntersect.h
        include/physics/Ray.h
        include/physics/RigidBody.h)
target_include_directories(PhysicsTests PRIVATE include)
target_link_libraries(PhysicsTests PRIVATE MathLibrary)
vkn_apply_common_settings(PhysicsTests)

# =============== MessageTests ===============
#
# ByteWriter, ByteReader and the messages. They include no GNS header.

add_executable(MessageTests
        tests/MessageTests.cpp
        src/net/ByteWriter.cpp
        src/net/ByteReader.cpp
        src/net/NetMessages.cpp
        include/net/ByteWriter.h
        include/net/ByteReader.h
        include/net/NetMessages.h
)
target_include_directories(MessageTests PRIVATE include)
vkn_apply_common_settings(MessageTests)

# =============== ReplicationTests ===============
#
# The client side of replication: ServerEntityMap, the snapshot apply, the interpolation clock
# and its systems, the follow camera, and the --fake-network flag that check-interpolation.ps1
# passes to a client.
# The ECS and the net messages with no GNS.

add_executable(ReplicationTests
        tests/ReplicationTests.cpp
        src/game/ServerEntityMap.cpp
        include/game/ServerEntityMap.h
        src/game/systems/netcode/client/ClientApplySnapshotSystem.cpp
        include/game/systems/netcode/client/ClientApplySnapshotSystem.h
        src/game/ServerTransformHistory.cpp
        include/game/ServerTransformHistory.h
        src/net/SnapshotInterpolationClock.cpp
        include/net/SnapshotInterpolationClock.h
        src/game/systems/netcode/client/ClientAdvanceInterpolationClockSystem.cpp
        include/game/systems/netcode/client/ClientAdvanceInterpolationClockSystem.h
        src/game/systems/netcode/client/ClientInterpolateReplicasSystem.cpp
        include/game/systems/netcode/client/ClientInterpolateReplicasSystem.h
        src/game/systems/netcode/client/ClientShowSpawnedReplicasSystem.cpp
        include/game/systems/netcode/client/ClientShowSpawnedReplicasSystem.h
        src/game/systems/netcode/client/ClientDestroyGoneReplicasSystem.cpp
        include/game/systems/netcode/client/ClientDestroyGoneReplicasSystem.h
        src/game/systems/netcode/client/ClientTagLocalPlayerSystem.cpp
        include/game/systems/netcode/client/ClientTagLocalPlayerSystem.h
        src/game/systems/FollowCameraSystem.cpp
        include/game/systems/FollowCameraSystem.h
        src/app/NetworkArguments.cpp
        include/app/NetworkArguments.h
        ${ECS_SOURCES}
        ${ECS_HEADERS}
)
target_include_directories(ReplicationTests PRIVATE include)
target_link_libraries(ReplicationTests PRIVATE MathLibrary)
vkn_apply_common_settings(ReplicationTests)

# =============== FacingTests ===============
#
# How a character faces and walks: the three systems that read a command, in the island's order.
# The ECS and the math library with no SDL.

add_executable(FacingTests
        tests/FacingTests.cpp
        src/game/systems/ChooseFacingSystem.cpp
        include/game/systems/ChooseFacingSystem.h
        src/game/systems/RotateCharactersSystem.cpp
        include/game/systems/RotateCharactersSystem.h
        src/game/systems/MovePlayersSystem.cpp
        include/game/systems/MovePlayersSystem.h
        ${ECS_SOURCES}
        ${ECS_HEADERS}
)
target_include_directories(FacingTests PRIVATE include)
target_link_libraries(FacingTests PRIVATE MathLibrary)
vkn_apply_common_settings(FacingTests)

# =============== ModelFileTests ===============
#
# The .vknmodel loader on the brute's real file, and on broken copies of its bytes. Also the pose
# math, on the brute's clips. The math library with no SDL. The test reads the brute from the source
# tree, so it needs no copy next to the executable.

add_executable(ModelFileTests
        tests/ModelFileTests.cpp
        src/core/LoadVKNModel.cpp
        include/core/LoadVKNModel.h
        src/core/animation/Pose.cpp
        include/core/animation/Pose.h
)
target_include_directories(ModelFileTests PRIVATE include)
target_link_libraries(ModelFileTests PRIVATE MathLibrary)
target_compile_definitions(ModelFileTests PRIVATE
        VKN_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/assets/models/wolf_lizard_06_brute.vknmodel")
vkn_apply_common_settings(ModelFileTests)

# =============== NetTests ===============
#
# A server World and two client Worlds in one program, over loopback. It sits here
# because it needs ECS_SOURCES.

file(GLOB NET_SOURCES CONFIGURE_DEPENDS "src/net/*.cpp")
add_executable(NetTests
        tests/NetTests.cpp
        ${NET_SOURCES}
        src/game/systems/netcode/server/ServerHandleConnectionEventsSystem.cpp
        src/game/systems/netcode/server/ServerAuthorizeAndCreatePlayerEntitiesSystem.cpp
        src/game/systems/netcode/server/ServerReceiveNetMessagesSystem.cpp
        src/game/systems/netcode/client/ClientHandleConnectionEventsSystem.cpp
        src/game/systems/netcode/client/ClientReceiveNetMessagesSystem.cpp
        src/game/systems/netcode/server/ServerApplyInputSystem.cpp
        src/game/systems/netcode/server/ServerSendSnapshotSystem.cpp
        src/game/systems/netcode/client/ClientApplySnapshotSystem.cpp
        src/game/ServerEntityMap.cpp
        src/game/PlayerCommand.cpp
        src/game/systems/FireGunsSystem.cpp
        src/core/systems/ExpireLifespansSystem.cpp
        src/game/systems/netcode/client/ClientPrintConnectionStatsSystem.cpp
        src/game/systems/netcode/server/ServerPrintNetStatsSystem.cpp
        ${ECS_SOURCES}
        ${ECS_HEADERS}
)
target_include_directories(NetTests PRIVATE include)
target_link_libraries(NetTests PRIVATE MathLibrary GameNetworkingSockets::static)
vkn_apply_common_settings(NetTests)

# E8.6: one server and 8 clients over loopback, measuring snapshot size, KB/s and peak slots.
# Not a test: scripts/check-lag.ps1 runs it, since it takes about 15 s and its byte counts move.
file(GLOB PHYSICS_SOURCES CONFIGURE_DEPENDS "src/physics/*.cpp")
add_executable(NetBench
        bench/NetBench.cpp
        ${NET_SOURCES}
        ${PHYSICS_SOURCES}
        src/physics/systems/UpdatePositionSystem.cpp
        src/core/systems/ExpireLifespansSystem.cpp
        src/game/FigureEightPath.cpp
        src/game/PlayerCommand.cpp
        src/game/ServerEntityMap.cpp
        src/game/ServerTransformHistory.cpp
        src/game/systems/ApplyProjectileHitsSystem.cpp
        src/game/systems/ClampToArenaSystem.cpp
        src/game/systems/DestroyDeadEntitiesSystem.cpp
        src/game/systems/FireGunsSystem.cpp
        src/game/systems/MoveAlongFigureEightSystem.cpp
        src/game/systems/MovePlayersSystem.cpp
        src/game/systems/netcode/client/ClientAdvanceInterpolationClockSystem.cpp
        src/game/systems/netcode/client/ClientApplySnapshotSystem.cpp
        src/game/systems/netcode/client/ClientDestroyGoneReplicasSystem.cpp
        src/game/systems/netcode/client/ClientHandleConnectionEventsSystem.cpp
        src/game/systems/netcode/client/ClientInterpolateReplicasSystem.cpp
        src/game/systems/netcode/client/ClientReceiveNetMessagesSystem.cpp
        src/game/systems/netcode/client/ClientShowSpawnedReplicasSystem.cpp
        src/game/systems/netcode/server/ServerApplyInputSystem.cpp
        src/game/systems/netcode/server/ServerAuthorizeAndCreatePlayerEntitiesSystem.cpp
        src/game/systems/netcode/server/ServerHandleConnectionEventsSystem.cpp
        src/game/systems/netcode/server/ServerPrintNetStatsSystem.cpp
        src/game/systems/netcode/server/ServerReceiveNetMessagesSystem.cpp
        src/game/systems/netcode/server/ServerSendSnapshotSystem.cpp
        src/utils/MemoryMonitor.cpp
        ${ECS_SOURCES}
        ${ECS_HEADERS}
)
target_include_directories(NetBench PRIVATE include)
target_link_libraries(NetBench PRIVATE MathLibrary GameNetworkingSockets::static)
vkn_apply_common_settings(NetBench)


# =============== PhysicsSystemTests ===============
#
# The physics systems on a World, and the real PhysicsScene with a fake asset loader. It
# links SDL, because InputState.h and FlyCameraController.cpp include it. It opens no window.

file(GLOB_RECURSE PHYSICS_SYSTEM_TEST_SOURCES CONFIGURE_DEPENDS "src/physics/*.cpp")
add_executable(PhysicsSystemTests
        tests/PhysicsSystemTests.cpp
        ${PHYSICS_SYSTEM_TEST_SOURCES}
        src/core/FlyCameraController.cpp
        src/core/debug/DebugLines.cpp
        src/core/systems/DrawRenderablesSystem.cpp
        src/core/systems/StorePreviousStepTransformSystem.cpp
        src/scenes/PhysicsScene.cpp
        ${ECS_SOURCES}
        ${ECS_HEADERS}
)
target_include_directories(PhysicsSystemTests PRIVATE include)
target_link_libraries(PhysicsSystemTests PRIVATE MathLibrary SDL3::SDL3)
vkn_apply_common_settings(PhysicsSystemTests)


# =============== ArenaDemo ===============
#
# The same work on the heap and from an arena, counted by the memory monitor. It
# compiles the ECS, the arena and the monitor, and nothing else.

add_executable(ArenaDemo
        demo/ArenaDemo.cpp
        ${MEMORYMONITOR_SOURCES}
        ${ECS_SOURCES}
        ${ECS_HEADERS}
)
target_include_directories(ArenaDemo PRIVATE include)
vkn_apply_common_settings(ArenaDemo)


# =============== EcsBench ===============
#
# A load for the profiler, and the only program here big enough for a sampling profiler to
# find anything. Not a test: it takes seconds to run and it measures rather than checks, so
# ctest never launches it.
#
# It compiles the ECS and the profiler and nothing else, so there is no SDL and no Vulkan in it.

add_executable(EcsBench
        bench/EcsBench.cpp
        include/utils/Profiler.h
        ${ECS_SOURCES}
        ${ECS_HEADERS}
)
target_include_directories(EcsBench PRIVATE include)
vkn_apply_common_settings(EcsBench)


# One program per test. Each counts its own checks and returns non zero if any of them fail.
# A crash comes back as a large negative number, and CTest calls that a failure too, which
# is the trap scripts/run-tests.bat used to have to sidestep by hand.
#
#   ctest --test-dir build/cmake-x64 -C Debug -V
enable_testing()
add_test(NAME MemoryMonitorTests COMMAND MemoryMonitorTests)
add_test(NAME EcsTests COMMAND EcsTests)
add_test(NAME ArenaTests COMMAND ArenaTests)
add_test(NAME PhysicsTests COMMAND PhysicsTests)
add_test(NAME MessageTests COMMAND MessageTests)
add_test(NAME ReplicationTests COMMAND ReplicationTests)
add_test(NAME FacingTests COMMAND FacingTests)
add_test(NAME ModelFileTests COMMAND ModelFileTests)
add_test(NAME NetTests COMMAND NetTests)
add_test(NAME PhysicsSystemTests COMMAND PhysicsSystemTests)
add_test(NAME GpuTests COMMAND GpuTests)
