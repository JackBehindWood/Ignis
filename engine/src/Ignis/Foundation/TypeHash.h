#pragma once

#include "entt/entt.hpp"

#include <cstdint>

namespace Ignis
{

// The same for a type wherever it is asked, across libraries built by one compiler.
template <typename T>
uint32_t type_hash()
{
    return entt::type_hash<T>::value();
}

} // namespace Ignis
