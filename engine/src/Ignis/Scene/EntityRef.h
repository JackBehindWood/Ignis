#pragma once

#include "Ignis/Core/UUID.h"

namespace Ignis
{

// A saved reference to another entity of the same scene; resolve with Scene::find_entity.
struct EntityRef
{
    UUID id;
};

} // namespace Ignis
