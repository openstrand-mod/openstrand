#include "diagnose.h"
namespace launcher::diagnose {
std::string header(const Facts& f){
    return "launcher: OpenStrand "+f.version+"\ngame folder: "+(f.gameFolder.empty()?std::string("(not set)"):f.gameFolder)+"\nds.exe: "+f.build
        +"\navrt.dll in the game folder: "+(f.avrt?"present":"missing")
        +"\nmod.dll: "+(f.modDll?"present":"missing")
        +"\ngame running: "+
#ifdef MUTANT_DIAG_HEADER_RUNNING
        std::string("unknown")
#else
        f.running
#endif
        +"\nsaved (UTC seconds): "+std::to_string(f.savedAt)+"\n";
}
std::wstring quoteArgument(const std::wstring& arg){
    std::wstring out=L"\"";size_t slashes=0;
    for(auto c:arg){
        if(c==L'\\'){++slashes;continue;}
#ifdef MUTANT_DIAG_QUOTE_SLASHES
        out.append(c==L'"'?slashes+1:slashes,L'\\');out+=c;slashes=0;
#else
        out.append(c==L'"'?2*slashes+1:slashes,L'\\');out+=c;slashes=0;
#endif
    }
#ifdef MUTANT_DIAG_QUOTE_SLASHES
    out.append(slashes,L'\\');return out+L"\"";
#endif
    out.append(2*slashes,L'\\');return out+L"\"";
}
std::wstring exporterCommand(const Command& c){
    auto q=quoteArgument;
    auto command=q(c.powershell)+L" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "+q(c.script)
        +L" -Version "+q(c.version)+L" -DataDir "+q(c.dataDir)+L" -ReportFile "+q(c.reportFile)+L" -ResultFile "+q(c.resultFile)+L" -NoOpen";
#ifdef MUTANT_DIAG_NO_GAMEDIR
    return command;
#endif
    if(!c.gameDir.empty())command+=L" -GameDir "+q(c.gameDir);
    return command;
}
}
