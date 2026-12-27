#pragma once

#include "Ignis/Foundation/Vector.h"

namespace Ignis
{

// First-fit sub-allocation of a growable array. Offsets stay put until released.
class RangeAllocator
{
public:
    uint32_t allocate(uint32_t size)
    {
        for (auto it = m_free.begin(); it != m_free.end(); ++it)
        {
            if (it->size >= size)
            {
                const uint32_t offset = it->offset;
                it->offset += size;
                it->size -= size;
                if (it->size == 0)
                {
                    m_free.erase(it);
                }
                return offset;
            }
        }

        // A free range at the end only needs to grow by the difference.
        if (!m_free.empty() && m_free.back().offset + m_free.back().size == m_end)
        {
            const uint32_t offset = m_free.back().offset;
            m_free.pop_back();
            m_end = offset + size;
            return offset;
        }

        const uint32_t offset = m_end;
        m_end += size;
        return offset;
    }

    void release(uint32_t offset, uint32_t size)
    {
        if (size == 0)
        {
            return;
        }
        auto next = std::lower_bound(m_free.begin(), m_free.end(), offset,
                                     [](const Range& range, uint32_t value) { return range.offset < value; });
        next      = m_free.insert(next, {offset, size});
        if (next + 1 != m_free.end() && next->offset + next->size == (next + 1)->offset)
        {
            next->size += (next + 1)->size;
            m_free.erase(next + 1);
        }
        if (next != m_free.begin() && (next - 1)->offset + (next - 1)->size == next->offset)
        {
            (next - 1)->size += next->size;
            m_free.erase(next);
        }
    }

    // One past the highest element ever handed out.
    uint32_t end() const
    {
        return m_end;
    }

private:
    struct Range
    {
        uint32_t offset;
        uint32_t size;
    };

    Vector<Range> m_free; // sorted by offset, never adjacent
    uint32_t      m_end = 0;
};

} // namespace Ignis
