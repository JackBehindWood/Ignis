#pragma once

#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{

struct IEditorCommand
{
    virtual ~IEditorCommand() = default;
    virtual void execute()    = 0;
};

struct IReversibleCommand
{
    virtual ~IReversibleCommand() = default;
    virtual void execute()        = 0;
    virtual void undo()           = 0;
    virtual void redo()
    {
        execute();
    }
};

class CommandDispatcher
{
public:
    static constexpr uint32_t k_history_max = 100;

    void enqueue(UniquePtr<IEditorCommand> cmd);
    // Commands enqueued while flushing run at the next flush.
    void flush();
    // Moves on with every command run, undone or redone.
    uint64_t revision() const
    {
        return m_revision;
    }

    void commit(UniquePtr<IReversibleCommand> cmd);
    void undo();
    void redo();
    bool can_undo() const
    {
        return m_recording && !m_undo.empty();
    }
    bool can_redo() const
    {
        return m_recording && !m_redo.empty();
    }
    void clear_history();

    // Off during play: commands still run, but on the play scene, which is thrown away.
    void set_recording(bool recording)
    {
        m_recording = recording;
    }

private:
    bool     m_recording = true;
    uint64_t m_revision  = 0;

    Vector<UniquePtr<IEditorCommand>>    m_queue;
    Deque<UniquePtr<IReversibleCommand>> m_undo;
    Deque<UniquePtr<IReversibleCommand>> m_redo;
};

} // namespace Ignis
