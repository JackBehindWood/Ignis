#pragma once

#include "Ignis/Foundation/YamlStream.h"
#include "Ignis/Settings/EngineSettings.h"

namespace Ignis
{

// The "rendering" map of a settings file. A field the file lacks keeps the value it has.
void read_render_settings(const YamlReader& reader, RenderSettings& out);
void write_render_settings(YamlWriter& writer, const RenderSettings& settings);

} // namespace Ignis
