#pragma once

#include <functional>

namespace Ignis
{

template <typename Signature>
using Function = std::function<Signature>;

} // namespace Ignis
