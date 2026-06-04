cmake_minimum_required(VERSION 3.21)

# Enable both C++ and CUDA. CMake will locate the CUDA Toolkit (nvcc) for us.
project(ParticleLife LANGUAGES CXX CUDA)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CUDA_STANDARD 17)
set(CMAKE_CUDA_STANDARD_REQUIRED ON)

# Target the RTX 4080 SUPER's architecture (Ada Lovelace = compute capability 89).
# "native" would auto-detect, but pinning it keeps builds reproducible.
set(CMAKE_CUDA_ARCHITECTURES 89)

find_package(SFML 3 COMPONENTS Graphics Window System CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

add_executable(particle_life
    src/main.cpp
    src/Simulation.cpp
    src/ConfigIO.cpp
    src/GpuSimulation.cu)
target_link_libraries(particle_life PRIVATE
    SFML::Graphics SFML::Window SFML::System
    nlohmann_json::nlohmann_json)

# Bake the absolute path of the project's config.json into the program as a
# preprocessor define. This way the simulation finds its config no matter which
# folder you launch the .exe from (e.g. build/Debug), and pressing "L" reloads
# the same file you edit at the project root. A command-line argument still
# overrides it.
target_compile_definitions(particle_life PRIVATE
    DEFAULT_CONFIG_PATH="${CMAKE_SOURCE_DIR}/config.json")

# Thrust/CCCL (used by the GPU grid) requires MSVC's standards-conforming
# preprocessor. Pass it through nvcc to the host compiler, for .cu files only.
target_compile_options(particle_life PRIVATE
    $<$<COMPILE_LANGUAGE:CUDA>:-Xcompiler=/Zc:preprocessor>)