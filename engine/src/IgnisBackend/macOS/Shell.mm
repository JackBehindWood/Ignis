#include "Ignis/Core/Shell.h"
#import <AppKit/AppKit.h>

namespace Ignis
{

void Shell::reveal_in_file_manager(const Path& path)
{
    NSString* str = [NSString stringWithUTF8String:path.string().c_str()];
    NSURL*    url = [NSURL fileURLWithPath:str];
    [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[ url ]];
}

void Shell::open_in_text_editor(const Path& path, int line)
{
    const Path file    = path;
    NSString*  str     = [NSString stringWithUTF8String:path.string().c_str()];
    NSString*  number  = [NSString stringWithFormat:@"%d", line];
    NSTask*    started = [NSTask launchedTaskWithExecutableURL:[NSURL fileURLWithPath:@"/usr/bin/xed"]
                                                     arguments:@[ @"--line", number, str ]
                                                         error:nil
                                            terminationHandler:^(NSTask* task) {
                                             if (task.terminationStatus != 0)
                                             {
                                                 open_in_text_editor(file);
                                             }
                                            }];
    if (!started)
    {
        open_in_text_editor(file);
    }
}

void Shell::open_in_text_editor(const Path& path)
{
    NSString* str = [NSString stringWithUTF8String:path.string().c_str()];
    [NSTask launchedTaskWithExecutableURL:[NSURL fileURLWithPath:@"/usr/bin/open"]
                                arguments:@[ @"-t", str ]
                                    error:nil
                       terminationHandler:nil];
}

int Shell::exec(const String& cmd, String* output)
{
    const String full = output ? cmd + " 2>&1" : cmd;
    FILE*        pipe = popen(full.c_str(), "r");
    if (!pipe)
    {
        return -1;
    }
    if (output)
    {
        char buf[256];
        while (fgets(buf, sizeof(buf), pipe))
        {
            *output += buf;
        }
    }
    return pclose(pipe);
}

} // namespace Ignis
