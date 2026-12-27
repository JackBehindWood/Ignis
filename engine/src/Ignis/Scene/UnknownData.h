#pragma once

#include "Ignis/Foundation/Foundation.h"

namespace Ignis
{

struct UnknownEntry
{
    String key;
    String yaml;
};

// What a scene file holds that no registered type claims, kept so that saving does not drop it.
struct UnknownData
{
    Vector<UnknownEntry>                       components;
    UnorderedMap<String, Vector<UnknownEntry>> fields;
};

} // namespace Ignis
