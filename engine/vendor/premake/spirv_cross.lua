local root = _MAIN_SCRIPT_DIR .. "/engine/vendor/SPIRV-Cross"

project "SPIRV-Cross"
    kind "StaticLib"
    language "C++"
    cppdialect "C++17"

    targetdir ("%{wks.location}/bin/" .. outputdir .. "/%{prj.name}")
    objdir    ("%{wks.location}/bin-int/" .. outputdir .. "/%{prj.name}")

    files {
        root .. "/*.hpp",
        root .. "/*.h",
        root .. "/*.cpp",
    }

    -- main.cpp is the standalone spirv-cross CLI tool, not part of the library.
    removefiles { root .. "/main.cpp" }

    includedirs { root }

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
