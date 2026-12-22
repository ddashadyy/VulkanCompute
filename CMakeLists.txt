cmake_minimum_required(VERSION 3.24)
project(VulkanCompute LANGUAGES CXX)

find_package(Vulkan 1.3 REQUIRED COMPONENTS glslc)

add_library(vkc STATIC
    src/context.cpp src/buffer.cpp src/kernel.cpp
    src/bindings.cpp src/commands.cpp src/vma.cpp
    include/vkc/vkc.hpp include/vkc/types.hpp include/vkc/context.hpp
    include/vkc/buffer.hpp include/vkc/kernel.hpp include/vkc/bindings.hpp
    include/vkc/commands.hpp)
target_compile_features(vkc PUBLIC cxx_std_20)
target_include_directories(vkc PUBLIC include)
target_include_directories(vkc SYSTEM PRIVATE vendor/vma)
target_compile_definitions(vkc PRIVATE VMA_VULKAN_VERSION=1003000)
target_link_libraries(vkc PUBLIC Vulkan::Vulkan)

if(MSVC)
    target_compile_options(vkc PRIVATE /W4 /permissive- /utf-8)
endif()

# FPS Monitor's capture layer assumes a graphics queue on this workstation.
set(validation_env "VK_LOADER_LAYERS_DISABLE=VK_LAYER_RENDERDOC_Capture")

function(compute_application target shader_dir)
    set(root "${CMAKE_CURRENT_SOURCE_DIR}/applications/${target}")
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS
        "${root}/src/*.cpp" "${root}/src/*.hpp" "${root}/src/*.h"
        "${root}/include/*.hpp" "${root}/include/*.h")
    file(GLOB kernels CONFIGURE_DEPENDS "${root}/shaders/*.comp")
    file(GLOB includes CONFIGURE_DEPENDS "${root}/shaders/*.glsl")
    file(GLOB notes CONFIGURE_DEPENDS "${root}/shaders/*.md" "${root}/include/README.md")
    add_executable(${target} ${sources} ${kernels} ${includes} ${notes})
    source_group(TREE "${root}" FILES ${sources} ${kernels} ${includes} ${notes})
    target_link_libraries(${target} PRIVATE vkc)
    if(IS_DIRECTORY "${root}/include")
        target_include_directories(${target} PRIVATE "${root}/include")
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    endif()
    set_target_properties(${target} PROPERTIES VS_DEBUGGER_COMMAND_ARGUMENTS "--validate"
        VS_DEBUGGER_ENVIRONMENT "${validation_env}")

    set(shaders "${CMAKE_CURRENT_BINARY_DIR}/${shader_dir}/$<CONFIG>")
    target_compile_definitions(${target} PRIVATE VKC_SHADER_DIR="${shaders}")
    foreach(source IN LISTS kernels)
        get_filename_component(name "${source}" NAME_WLE)
        set(binary "${shaders}/${name}.spv")
        add_custom_command(OUTPUT "${binary}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${shaders}"
            COMMAND Vulkan::glslc --target-env=vulkan1.3 -O "${source}" -o "${binary}"
            DEPENDS "${source}" ${includes} Vulkan::glslc VERBATIM)
        target_sources(${target} PRIVATE "${binary}")
    endforeach()
endfunction()

compute_application(compute_demo shaders)
compute_application(genetic_algorithm genetic_algorithm/shaders)
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT compute_demo)

enable_testing()
add_test(NAME compute_math COMMAND compute_demo --validate)
set_tests_properties(compute_math PROPERTIES ENVIRONMENT "${validation_env}")
add_test(NAME ga_migration COMMAND genetic_algorithm --validate --generations 65 --interval 5 --group 128)
set_tests_properties(ga_migration PROPERTIES ENVIRONMENT "${validation_env}")
