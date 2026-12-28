#include <doctest/doctest.h>

#include <Ignis.h>

#include "Assets/Browser/AssetClipboard.h"
#include "Assets/Browser/AssetFileCommands.h"
#include "../support/gpu.h"
#include <fstream>

using namespace Ignis;

namespace
{
struct DiskFiles : IAssetFiles
{
    bool move(const Path& from, const Path& to, std::error_code& ec) override
    {
        Filesystem::rename(from, to, ec);
        return !ec;
    }
    void changed() override
    {
    }
    Path trash_dir() const override
    {
        return root / ".trash";
    }

    Path root;
};

void write(const Path& file, const String& text)
{
    std::ofstream(file) << text;
}

String read(const Path& file)
{
    std::ifstream in(file);
    return {std::istreambuf_iterator<char>(in), {}};
}

Path fresh(const char* name)
{
    const Path root = IgnisTests::make_temp_dir(name);
    Filesystem::create_directory(root / "dest");
    write(root / "a.txt", "a");
    return root;
}
} // namespace

TEST_CASE("asset files: copy and cut paste, and undo")
{
    const Path root = fresh("asset_paste");
    DiskFiles  files;
    files.root = root;
    CommandDispatcher dispatcher;
    AssetClipboard    clipboard;

    clipboard.copy({root / "a.txt"});
    clipboard.paste_into(root / "dest", dispatcher, files);
    CHECK(read(root / "dest" / "a.txt") == "a");
    CHECK(Filesystem::exists(root / "a.txt"));
    CHECK(clipboard.has_content());
    dispatcher.undo();
    CHECK_FALSE(Filesystem::exists(root / "dest" / "a.txt"));

    clipboard.cut({root / "a.txt"});
    clipboard.paste_into(root / "dest", dispatcher, files);
    CHECK_FALSE(Filesystem::exists(root / "a.txt"));
    CHECK_FALSE(clipboard.has_content());
    dispatcher.undo();
    CHECK(read(root / "a.txt") == "a");
}

TEST_CASE("asset files: a paste onto an existing file waits for confirmation")
{
    const Path root = fresh("asset_conflict");
    DiskFiles  files;
    files.root = root;
    CommandDispatcher dispatcher;
    AssetClipboard    clipboard;
    write(root / "dest" / "a.txt", "old");

    clipboard.copy({root / "a.txt"});
    clipboard.paste_into(root / "dest", dispatcher, files);
    CHECK(clipboard.take_confirm_request());
    CHECK(read(root / "dest" / "a.txt") == "old");

    clipboard.overwrite_pending(dispatcher, files);
    CHECK(read(root / "dest" / "a.txt") == "a");
}

TEST_CASE("asset files: folders, rename and delete undo")
{
    const Path root = fresh("asset_commands");
    DiskFiles  files;
    files.root = root;
    CommandDispatcher dispatcher;

    dispatcher.commit(create_unique<CreateFolderCmd>(files, root / "new"));
    CHECK(Filesystem::is_directory(root / "new"));
    dispatcher.undo();
    CHECK_FALSE(Filesystem::exists(root / "new"));

    dispatcher.commit(create_unique<RenameAssetCmd>(files, root / "a.txt", root / "b.txt"));
    CHECK(read(root / "b.txt") == "a");
    dispatcher.undo();
    CHECK(read(root / "a.txt") == "a");

    dispatcher.commit(create_unique<DeleteAssetsCmd>(files, Vector<Path>{root / "a.txt"}, root / ".trash"));
    CHECK_FALSE(Filesystem::exists(root / "a.txt"));
    dispatcher.undo();
    CHECK(read(root / "a.txt") == "a");
}

TEST_CASE("asset files: pasting something onto itself keeps it, for copy and cut")
{
    const Path        root = fresh("asset_self");
    DiskFiles         files;
    CommandDispatcher dispatcher;
    AssetClipboard    clipboard;
    files.root = root;
    write(root / "dest" / "inner.txt", "inner");

    for (const bool cut : {false, true})
    {
        cut ? clipboard.cut({root / "a.txt", root / "dest"}) : clipboard.copy({root / "a.txt", root / "dest"});
        clipboard.paste_into(root, dispatcher, files);
        CHECK_FALSE(clipboard.take_confirm_request());
        CHECK(read(root / "a.txt") == "a");
        CHECK(read(root / "dest" / "inner.txt") == "inner");
        dispatcher.undo();
        CHECK(read(root / "a.txt") == "a");
        CHECK(read(root / "dest" / "inner.txt") == "inner");
    }

    clipboard.copy({root / "dest"});
    clipboard.paste_into(root / "dest", dispatcher, files);
    CHECK_FALSE(Filesystem::exists(root / "dest" / "dest"));
}

TEST_CASE("asset files: a drop onto an existing name waits, and undo brings the replaced file back")
{
    for (const bool cut : {false, true})
    {
        const Path        root = fresh("asset_replace");
        DiskFiles         files;
        CommandDispatcher dispatcher;
        AssetClipboard    clipboard;
        files.root = root;
        write(root / "dest" / "a.txt", "old");
        clipboard.copy({root / "other"});

        clipboard.transfer({root / "a.txt"}, root / "dest", cut, dispatcher, files);
        CHECK(clipboard.take_confirm_request());
        CHECK(read(root / "dest" / "a.txt") == "old");

        clipboard.overwrite_pending(dispatcher, files);
        CHECK(read(root / "dest" / "a.txt") == "a");
        CHECK(Filesystem::exists(root / "a.txt") != cut);
        CHECK(clipboard.paths() == Vector<Path>{root / "other"});

        dispatcher.undo();
        CHECK(read(root / "dest" / "a.txt") == "old");
        CHECK(read(root / "a.txt") == "a");

        dispatcher.redo();
        CHECK(read(root / "dest" / "a.txt") == "a");
        dispatcher.undo();
        CHECK(read(root / "dest" / "a.txt") == "old");
    }
}

TEST_CASE("asset files: creating a folder that exists does not let undo remove it")
{
    const Path        root = fresh("asset_folder");
    DiskFiles         files;
    CommandDispatcher dispatcher;

    dispatcher.commit(create_unique<CreateFolderCmd>(files, root / "dest"));
    dispatcher.undo();
    CHECK(Filesystem::is_directory(root / "dest"));
}

TEST_CASE("asset files: keep both pastes beside the existing file")
{
    for (const bool cut : {false, true})
    {
        const Path root = fresh("asset_keep_both");
        DiskFiles  files;
        files.root = root;
        CommandDispatcher dispatcher;
        AssetClipboard    clipboard;
        write(root / "dest" / "a.txt", "old");

        cut ? clipboard.cut({root / "a.txt"}) : clipboard.copy({root / "a.txt"});
        clipboard.paste_into(root / "dest", dispatcher, files);
        REQUIRE(clipboard.take_confirm_request());
        clipboard.keep_both_pending(dispatcher, files);

        CHECK(read(root / "dest" / "a.txt") == "old");
        const Path copy = root / "dest" / "a 1.txt";
        CHECK(read(copy) == "a");
        CHECK(Filesystem::exists(root / "a.txt") != cut);

        dispatcher.undo();
        CHECK_FALSE(Filesystem::exists(copy));
        CHECK(read(root / "dest" / "a.txt") == "old");
        CHECK(read(root / "a.txt") == "a");
    }
}
