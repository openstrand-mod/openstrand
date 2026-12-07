// The launcher's diagnostics report without a window: the header only the launcher can write, and the command line of the
// bundled exporter (PowerShell). main.cpp finds the facts (the build of ds.exe, whether the game runs) and starts the process.
#pragma once
#include <string>
namespace launcher::diagnose {
struct Facts {
    std::string version,gameFolder;     // gameFolder "" = not set
    std::string build="missing";        // ds.exe: "missing", "supported build ...", "another build (unsupported)", "unreadable"
    bool avrt=false,modDll=false;
    std::string running="unknown";      // "yes", "no", "unknown"
    long long savedAt=0;                // UTC seconds
};
std::string header(const Facts&);
// One argument as CommandLineToArgvW reads it back: quoted, quotes escaped, backslashes before a quote doubled.
std::wstring quoteArgument(const std::wstring& arg);
struct Command {std::wstring powershell,script,version,dataDir,reportFile,resultFile,gameDir;};   // gameDir may be empty
std::wstring exporterCommand(const Command&);
}
