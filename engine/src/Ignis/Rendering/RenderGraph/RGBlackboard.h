#pragma once

#include <Ignis/Foundation/TypeHash.h>
#include <Ignis/Foundation/UniquePtr.h>
#include <Ignis/Foundation/Vector.h>

namespace Ignis
{

// What passes hand on to each other, by type. Entries are kept over clear(), so a frame allocates nothing.
class RGBlackboard
{
public:
    // The entry of this type, made empty if there is none yet.
    template <typename T>
    T& add()
    {
        if (Slot* slot = slot_of(type_hash<T>()))
        {
            T& value = static_cast<Holder<T>&>(*slot->holder).value;
            if (!slot->present)
            {
                value         = T{};
                slot->present = true;
            }
            return value;
        }
        auto holder = create_unique<Holder<T>>();
        T&   value  = holder->value;
        m_slots.push_back({type_hash<T>(), true, std::move(holder)});
        return value;
    }

    template <typename T>
    T* find()
    {
        Slot* slot = slot_of(type_hash<T>());
        return slot && slot->present ? &static_cast<Holder<T>&>(*slot->holder).value : nullptr;
    }

    void clear()
    {
        for (Slot& slot : m_slots)
        {
            slot.present = false;
        }
    }

private:
    struct Base
    {
        virtual ~Base() = default;
    };
    template <typename T>
    struct Holder final : Base
    {
        T value{};
    };
    struct Slot
    {
        uint32_t        type;
        bool            present;
        UniquePtr<Base> holder;
    };

    Slot* slot_of(uint32_t type)
    {
        for (Slot& slot : m_slots)
        {
            if (slot.type == type)
            {
                return &slot;
            }
        }
        return nullptr;
    }

    Vector<Slot> m_slots;
};

} // namespace Ignis
