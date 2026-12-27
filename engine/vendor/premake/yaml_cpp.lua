local root = _MAIN_SCRIPT_DIR .. "/engine/vendor/yaml-cpp"

project "yaml-cpp"
    kind "StaticLib"
    language "C++"
    cppdialect "C++11"

    targetdir ("%{wks.location}/bin/" .. outputdir .. "/%{prj.name}")
    objdir    ("%{wks.location}/bin-int/" .. outputdir .. "/%{prj.name}")

    files {
        root .. "/src/**.h",
        root .. "/src/**.cpp",
        root .. "/include/**.h",
    }

    includedirs { root .. "/include" }

    defines { "YAML_CPP_STATIC_DEFINE" }

    warnings "Off"

    filter "configurations:Debug"
        runtime "Debug"
        symbols "on"

    filter "configurations:Release"
        runtime "Release"
        optimize "on"

    filter "configurations:Dist"
        runtime "Release"
        optimize "on"
