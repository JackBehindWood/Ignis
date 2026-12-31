#include "Commands/CommandDispatcher.h"

namespace Ignis
{

void CommandDispatcher::enqueue(UniquePtr<IEditorCommand> cmd)
{
    m_queue.push_back(std::move(cmd));
}

void CommandDispatcher::flush()
{
    Vector<UniquePtr<IEditorCommand>> queue = std::move(m_queue);
    m_queue.clear();
    for (auto& cmd : queue)
    {
        cmd->execute();
        ++m_revision;
    }
}

void CommandDispatcher::commit(UniquePtr<IReversibleCommand> cmd)
{
    cmd->execute();
    ++m_revision;
    if (!m_recording)
    {
        return;
    }
    if (m_undo.size() >= k_history_max)
    {
        m_undo.pop_front();
    }
    m_undo.push_back(std::move(cmd));
    m_redo.clear();
}

void CommandDispatcher::undo()
{
    if (!can_undo())
    {
        return;
    }
    m_undo.back()->undo();
    ++m_revision;
    m_redo.push_back(std::move(m_undo.back()));
    m_undo.pop_back();
}

void CommandDispatcher::redo()
{
    if (!can_redo())
    {
        return;
    }
    m_redo.back()->redo();
    ++m_revision;
    m_undo.push_back(std::move(m_redo.back()));
    m_redo.pop_back();
}

void CommandDispatcher::clear_history()
{
    m_undo.clear();
    m_redo.clear();
}

} // namespace Ignis
