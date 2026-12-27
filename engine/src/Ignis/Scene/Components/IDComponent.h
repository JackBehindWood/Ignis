#pragma once

#include "Ignis/Core/UUID.h"

namespace Ignis
{

IG_CLASS(Component)
struct IDComponent
{
    IG_PROPERTY(Edit, Save, ReadOnly)
    UUID id = UUID::create();
};

} // namespace Ignis
