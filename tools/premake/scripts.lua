-- Game project scripts: one shared library per project with C++ files, and what a host needs to load one.

-- The executable owns the only copy of the engine and hands its symbols to the libraries it loads.
function ignis_script_host()
   forge.whole_archive("IgnisEngine")
   forge.whole_archive("yaml-cpp")

   filter "system:macosx"
      linkoptions { "-Wl,-export_dynamic" }

   filter "system:linux"
      linkoptions { "-rdynamic" }

   filter {}
end

-- Nothing from the engine or vendor is linked in; it is all resolved against the host at load.
local function script_module_linking()
   -- With default visibility a reloaded library silently runs the previous code.
   visibility "Hidden"
   inlinesvisibility "Hidden"

   filter "system:macosx"
      linkoptions { "-undefined dynamic_lookup" }

   filter "system:linux"
      -- GNU unique symbols would keep the library from ever unloading.
      buildoptions { "-fno-gnu-unique" }

   -- Windows has no late binding: it needs the host's import library, which is not set up yet.
   filter {}
end

-- Scripts may sit anywhere in a project; these folders are the editor's own.
local function project_sources(dir)
   local sources = {}
   for _, pattern in ipairs({ "/**.h", "/**.cpp" }) do
      for _, file in ipairs(os.matchfiles(dir .. pattern)) do
         local relative = path.getrelative(dir, file)
         if not (relative:startswith("build/") or relative:startswith("cache/") or relative:startswith(".ignis_trash/")) then
            table.insert(sources, file)
         end
      end
   end
   return sources
end

group "Scripts"
for _, dir in ipairs(os.matchdirs(_MAIN_SCRIPT_DIR .. "/editor/projects/*")) do
   local sources = project_sources(dir)
   if #sources > 0 then
      local name      = path.getname(dir)
      local generated = dir .. "/build/generated"

      project("Scripts_" .. name)
         kind "SharedLib"
         forge.project_defaults()
         -- A project keeps its own build output.
         targetdir (dir .. "/build/bin/" .. outputdir)
         objdir (dir .. "/build/obj/" .. outputdir)

         files(sources)
         files { generated .. "/**.cpp" }

         includedirs
         {
            dir,
            generated,
            _MAIN_SCRIPT_DIR .. "/engine/src",
            _MAIN_SCRIPT_DIR .. "/engine/vendor",
            _MAIN_SCRIPT_DIR .. "/engine/generated",
            "%{include_dirs.spdlog}",
            "%{include_dirs.GLFW}",
            "%{include_dirs.yaml_cpp}",
         }

         forceincludes { "igpch.h" }
         defines { "YAML_CPP_STATIC_DEFINE" }
         script_module_linking()

         filter "options:imgui"
            defines { "ENGINE_IMGUI" }

         filter {}
   end
end
group ""
