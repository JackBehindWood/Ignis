#include <doctest/doctest.h>

#include "Commands/CommandDispatcher.h"

using namespace Ignis;

namespace
{
struct AddCmd : IReversibleCommand
{
    int& value;
    explicit AddCmd(int& v)
        : value(v)
    {
    }
    void execute() override
    {
        ++value;
    }
    void undo() override
    {
        --value;
    }
};
} // namespace

TEST_CASE("undo and redo replay committed commands")
{
    CommandDispatcher dispatcher;
    int               value = 0;
    dispatcher.commit(create_unique<AddCmd>(value));
    dispatcher.undo();
    CHECK(value == 0);
    CHECK(dispatcher.can_redo());
    dispatcher.redo();
    CHECK(value == 1);
}

TEST_CASE("history is capped")
{
    CommandDispatcher dispatcher;
    int               value = 0;
    for (uint32_t i = 0; i < CommandDispatcher::k_history_max + 5; ++i)
    {
        dispatcher.commit(create_unique<AddCmd>(value));
    }
    while (dispatcher.can_undo())
    {
        dispatcher.undo();
    }
    CHECK(value == 5);
}

TEST_CASE("commands still run while not recording, without history")
{
    CommandDispatcher dispatcher;
    int               value = 0;
    dispatcher.set_recording(false);
    dispatcher.commit(create_unique<AddCmd>(value));
    CHECK(value == 1);
    CHECK_FALSE(dispatcher.can_undo());
}
