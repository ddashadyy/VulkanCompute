local sdk = os.getenv("VULKAN_SDK")
if not sdk then error("Set VULKAN_SDK to the Vulkan SDK directory.") end
local glslc = path.join(sdk, "Bin/glslc.exe")
if not os.isfile(glslc) then error("Missing " .. glslc) end
local output = "%{cfg.buildcfg}-%{cfg.system}-%{cfg.architecture}"

-- Visual Studio's folder view creates new items in the selected directory.
if _ACTION and _ACTION:match("^vs") then
    require "vstudio"
    premake.override(premake.vstudio.vc2010.elements, "user", function(base, cfg)
        local elements = base(cfg)
        if cfg.kind == "ConsoleApp" then
            table.insert(elements, function()
                premake.w("<ShowAllFiles>true</ShowAllFiles>")
            end)
        end
        return elements
    end)
end

workspace "VulkanCompute"
    architecture "x64"
    configurations { "Debug", "Release", "Dist" }
    startproject "compute_demo"
    systemversion "latest"
    language "C++"
    cppdialect "C++20"
    staticruntime "on"
    buildoptions { "/utf-8", "/permissive-" }
    includedirs { "include", path.join(sdk, "Include") }
    targetdir ("bin/" .. output .. "/%{prj.name}")
    objdir ("bin-int/" .. output .. "/%{prj.name}")

    filter "configurations:Debug"
        runtime "Debug"
        symbols "On"
    filter "configurations:Release or Dist"
        runtime "Release"
        optimize "Speed"
        defines { "NDEBUG" }
    filter "configurations:Release"
        symbols "On"
    filter {}

project "VulkanCompute"
    location "."
    kind "StaticLib"
    files { "include/vkc/*.hpp", "src/*.cpp" }
    includedirs { "vendor/vma" }
    defines { "VMA_VULKAN_VERSION=1003000" }

local function computeApplication(name)
    local root = "applications/" .. name
    local shaders = path.getabsolute("bin") .. "/" .. output .. "/" .. name .. "/shaders"

    project(name)
    location(root)
    kind "ConsoleApp"
    if os.isdir(root .. "/include") then
        includedirs { root .. "/include" }
        files { root .. "/include/**.hpp", root .. "/include/**.h", root .. "/include/README.md" }
    end
    files {
        root .. "/src/**.cpp", root .. "/src/**.hpp", root .. "/src/**.h",
        root .. "/shaders/*.comp", root .. "/shaders/*.glsl", root .. "/shaders/*.md"
    }
    links { "VulkanCompute", path.join(sdk, "Lib/vulkan-1.lib") }
    defines { 'VKC_SHADER_DIR="' .. shaders .. '"' }
    debugargs { "--validate" }
    debugenvs { "VK_LOADER_LAYERS_DISABLE=VK_LAYER_RENDERDOC_Capture" }

    filter "files:**.comp"
        buildmessage "Compiling %{file.name}"
        buildinputs { root .. "/shaders/*.glsl" }
        buildcommands {
            'if not exist "' .. shaders .. '" mkdir "' .. shaders .. '"',
            '"' .. glslc .. '" --target-env=vulkan1.3 -O "%{file.abspath}" -o "' ..
                shaders .. '/%{file.basename}.spv" || exit /b 1'
        }
        buildoutputs { shaders .. "/%{file.basename}.spv" }
    filter {}
end

computeApplication("compute_demo")
computeApplication("genetic_algorithm")
