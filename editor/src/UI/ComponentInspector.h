#pragma once

#include <Ignis/Scene/Entity.h>

namespace Ignis
{

struct InspectorDescriptor
{
    const char* name;
    const char* category;
    bool (*has)(Entity&);
    void (*add)(Entity&);
    void (*remove)(Entity&);
    void (*draw)(Entity&);
};

class ComponentInspector
{
public:
    static void                               register_component(InspectorDescriptor desc);
    static void                               register_defaults();
    static const Vector<InspectorDescriptor>& all();
};

} // namespace Ignis
