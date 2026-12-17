#include "redirect.h"
#ifdef _WIN32
#include <windows.h>
#endif
namespace redirect {
static bool nested_allowed(const Policy& c) {
#ifdef MUTANT_NESTED_LAB
    (void)c;return true;
#elif defined(MUTANT_NESTED_RELEASE)
    (void)c;return false;
#else
    return c.allowNestedInstance;
#endif
}
// One spelling for every name Windows takes as the same. NTFS and CompareStringOrdinal(..., TRUE) compare names by the
// system's simple uppercase of each UTF-16 unit, without Unicode normalisation (a precomposed é and e + U+0301 are two
// names). The spelling kept is the lowercase of that uppercase when it maps back to it, else the uppercase, so the
// canonical path still opens the same file; ASCII is lowered as before. 0: the system could not say (refused).
// Windows: the system's own table (LCMapStringEx, invariant locale); unicode_test.cpp checks it against
// CompareStringOrdinal for every unit. Elsewhere (the host tests) a stand-in for Latin-1, Latin Extended-A, Greek and
// Cyrillic letters.
wchar_t fold(wchar_t c) {
    if(c<0x80) return (c>=L'A'&&c<=L'Z')?wchar_t(c+32):c;
#ifdef MUTANT_UNICODE_FOLD
    return c;   // the case of other letters kept: JOSÉ and josé are two names
#endif
    if(c>=0xD800&&c<=0xDFFF) return c;   // surrogates have no case (NTFS folds no unit outside the BMP)
#ifdef _WIN32
    wchar_t up=c,low=c,back=c;
    if(LCMapStringEx(LOCALE_NAME_INVARIANT,LCMAP_UPPERCASE,&c,1,&up,1,nullptr,nullptr,0)!=1) return 0;
    if(LCMapStringEx(LOCALE_NAME_INVARIANT,LCMAP_LOWERCASE,&up,1,&low,1,nullptr,nullptr,0)!=1) return 0;
    if(LCMapStringEx(LOCALE_NAME_INVARIANT,LCMAP_UPPERCASE,&low,1,&back,1,nullptr,nullptr,0)!=1) return 0;
    return back==up?low:up;
#else
    unsigned u=unsigned(c);
    if((u>=0xC0&&u<=0xDE&&u!=0xD7)||(u>=0x391&&u<=0x3AB&&u!=0x3A2)||(u>=0x410&&u<=0x42F)) return wchar_t(u+0x20);
    if(u>=0x400&&u<=0x40F) return wchar_t(u+0x50);
    if(u==0x178) return wchar_t(0xFF);
    bool oddUpper=(u>=0x139&&u<=0x148)||(u>=0x179&&u<=0x17E);
    bool evenUpper=(u>=0x100&&u<=0x12F)||(u>=0x132&&u<=0x137)||(u>=0x14A&&u<=0x177);
    if((oddUpper&&u%2==1)||(evenUpper&&u%2==0)) return wchar_t(u+1);
    return c;
#endif
}
std::wstring canonical(const std::wstring& input) {
    auto p = input;
    for (size_t i=0; i<p.size(); ++i) {
        auto& c=p[i];
        // Control characters (C0, DEL, C1) never name a folder a player has; refused as before.
        if (c < 32 || c == 127 || (c >= 0x80 && c < 0xA0)) return L"";
#ifndef MUTANT_UNICODE_SURROGATE
        // UTF-16 surrogates only in pairs: an unpaired one has no UTF-8 spelling and no reviewed meaning.
        if (c >= 0xD800 && c <= 0xDBFF) { if (i+1==p.size() || p[i+1] < 0xDC00 || p[i+1] > 0xDFFF) return L""; ++i; continue; }
        if (c >= 0xDC00 && c <= 0xDFFF) return L"";
#endif
        unsigned long code=c;   // a wider wchar_t (UTF-32, the host tests): no value beyond Unicode
        if (code > 0x10FFFF) return L"";
        if (c == L'/') c = L'\\';
#ifndef MUTANT_CASE
        c = fold(c);
        if (!c) return L"";
#endif
    }
    if (p.size()<3 || p[0]<L'a' || p[0]>L'z' || p[1]!=L':' || p[2]!=L'\\') return L"";
    if (p.size()>3 && p.back()==L'\\') p.pop_back();
    // Windows reads COM1-COM9 and LPT1-LPT9 with a superscript one, two or three as device names too.
    auto digit=[](wchar_t d) { return (d>=L'0' && d<=L'9')
#ifndef MUTANT_UNICODE_DEVICE
        || d==0xB9 || d==0xB2 || d==0xB3
#endif
        ; };
    for (size_t at=3; at<p.size();) {
        auto end=p.find(L'\\',at); if(end==std::wstring::npos) end=p.size();
        auto c=p.substr(at,end-at);
#ifndef MUTANT_TRAVERSAL
        if(c.empty() || c==L"." || c==L".." || c.back()==L'.' || c.back()==L' ') return L"";
#endif
        if(c.find_first_of(L":*?\"<>|~")!=std::wstring::npos) return L"";
        auto stem=c.substr(0,c.find(L'.'));
        if(stem==L"con" || stem==L"prn" || stem==L"aux" || stem==L"nul" ||
           (stem.size()==4 && (stem.substr(0,3)==L"com" || stem.substr(0,3)==L"lpt") && digit(stem[3]))) return L"";
        at=end+1;
    }
    return p;
}
bool within(const std::wstring& p,const std::wstring& r) {
    return !r.empty() && (p==r || (p.size()>r.size() && p.compare(0,r.size(),r)==0 && p[r.size()]==L'\\'));
}
std::wstring unalias(const std::vector<Mapping>& aliases,const std::wstring& p) {
#ifndef MUTANT_ALIAS_OFF
    for(auto& a:aliases) {
        auto real=canonical(a.real), target=canonical(a.target);
#ifdef MUTANT_ALIAS_PREFIX
        if(!real.empty() && !target.empty() && p.compare(0,real.size(),real)==0) return target+p.substr(real.size());
#else
        if(!real.empty() && !target.empty() && within(p,real)) return target+p.substr(real.size());
#endif
    }
#else
    (void)aliases;
#endif
    return p;
}
std::wstring hex_flags(unsigned long v) {
#ifdef MUTANT_HEX
    return std::to_wstring(v); // the live-run bug: decimal digits after a 0x prefix
#else
    if(!v) return L"0";
    std::wstring out;
    for(;v;v>>=4) out.insert(out.begin(),L"0123456789abcdef"[v&15]);
    return out;
#endif
}
static const wchar_t* const hid_interface_guid=L"#{4d1e55b2-f16f-11cf-88cb-001111000030}";
// XInput's device interface (XUSB), which xinput1_4.dll opens for an Xbox pad: a Bluetooth pad is a hid# device with
// this interface, a wired or dongle pad a usb# one. Live 2026-11-13 (second PC): both opens of a Bluetooth Xbox pad
// (hid#{00001812-...}&dev&vid_045e&pid_0b22...&ig_00#...#{ec87f1e3-...}) were denied. The usb# form is from the
// documented path shape, not from a live record.
static const wchar_t* const xusb_interface_guid=L"#{ec87f1e3-c13b-4100-b5f7-8b84d54260cb}";
Split split_namespace(const std::wstring& raw) {
    std::wstring s=raw;
    for(auto& c:s) if(c==L'/') c=L'\\';
    if(s.size()<4 || s[0]!=L'\\' || s[1]!=L'\\' || (s[2]!=L'?' && s[2]!=L'.') || s[3]!=L'\\') return {PathKind::plain,raw};
    auto body=s.substr(4);
    if(body.size()>=3 && ((body[0]>=L'a'&&body[0]<=L'z')||(body[0]>=L'A'&&body[0]<=L'Z')) && body[1]==L':' && body[2]==L'\\') {
#ifdef MUTANT_PREFIX
        return {PathKind::plain,raw}; // prefix left in place: the classifier no longer sees a drive path
#else
        return {PathKind::drive,body};
#endif
    }
    std::wstring lower;
    for(auto c:body) {
        if(c<32 || c>126) return {PathKind::refused,L""};
        lower+=(c>=L'A'&&c<=L'Z')?wchar_t(c+32):c;
    }
    // hid#<vid/pid/instance>#{interface guid}[\\<reference string>...]: the live run opened `...{guid}\\kbd`.
    // The suffix is device-relative; it may not climb (`.`/`..`), be empty or carry separators of other kinds.
    std::wstring device=lower, suffix;
    auto slash=lower.find(L'\\');
    if(slash!=std::wstring::npos) {
#ifdef MUTANT_SUFFIX
        // the old rule: nothing may follow the interface guid
#else
        device=lower.substr(0,slash);suffix=lower.substr(slash+1);
        for(size_t at=0;;) {
            auto end=suffix.find(L'\\',at);auto c=suffix.substr(at,end==std::wstring::npos?end:end-at);
            if(c.empty() || c==L"." || c==L".." || c.back()==L'.' || c.back()==L' ') return {PathKind::refused,L""};
            if(end==std::wstring::npos) break;
            at=end+1;
        }
#endif
    }
    size_t hashes=0; for(auto c:device) if(c==L'#') ++hashes;
    auto shaped=[&device](const std::wstring& head,const std::wstring& tail) {
        return device.size()>head.size()+tail.size() && device.compare(0,head.size(),head)==0 &&
            device.compare(device.size()-tail.size(),tail.size(),tail)==0;
    };
    // The usb# head is admitted with the XUSB interface only: a usb# path with any other interface stays refused,
    // and so does the XUSB interface behind any other device class.
#ifdef MUTANT_XUSB_OFF
    bool known=shaped(L"hid#",hid_interface_guid); // the old rule: XInput's open of an Xbox pad is refused
#elif defined(MUTANT_XUSB_ANY_INTERFACE)
    bool known=shaped(L"hid#",hid_interface_guid) || shaped(L"hid#",xusb_interface_guid) || shaped(L"usb#",L"}"); // usb# with any interface (storage, hubs, ...)
#elif defined(MUTANT_XUSB_ANY_HEAD)
    bool known=shaped(L"hid#",hid_interface_guid) || shaped(L"",xusb_interface_guid); // the XUSB guid behind any device class
#else
    bool known=shaped(L"hid#",hid_interface_guid) || shaped(L"hid#",xusb_interface_guid) || shaped(L"usb#",xusb_interface_guid);
#endif
    // XInput opens the bare XUSB interface path. The reference-string suffix exists for the HID keyboard and mouse
    // collections (`...\\kbd`); behind the XUSB interface nothing was ever seen to use one, so none is admitted.
#ifndef MUTANT_XUSB_SUFFIX
    if(slash!=std::wstring::npos && (shaped(L"hid#",xusb_interface_guid) || shaped(L"usb#",xusb_interface_guid))) known=false;
#endif
    bool hid=known && hashes>=3 &&
        device.find_first_of(L"\\:*?\"<>|/")==std::wstring::npos &&
        suffix.find_first_of(L":*?\"<>|/")==std::wstring::npos && (slash==std::wstring::npos || !suffix.empty());
    if(hid) return {PathKind::device,raw};
    return {PathKind::refused,L""};
}
std::vector<Mapping> driver_roots(const std::wstring& real_local,const std::wstring& program_data,const std::wstring& instance) {
    std::vector<Mapping> out;
    auto local=canonical(real_local), pd=canonical(program_data), inst=canonical(instance);
    const std::wstring suffix=L"\\appdata\\local";
    if(!inst.empty() && local.size()>suffix.size() && local.compare(local.size()-suffix.size(),suffix.size(),suffix)==0)
        out.push_back({local+L"low",inst+L"\\locallow"}); // %USERPROFILE%\AppData\LocalLow, a sibling of Local
    if(!inst.empty() && !pd.empty()) {
        // Only the two files the driver wrote in the live run, not the ProgramData tree.
        const std::wstring drs=pd+L"\\nvidia corporation\\drs";
#ifdef MUTANT_NVROOT
        out.push_back({pd,inst+L"\\programdata"});
#else
        for(auto name:{L"nvapptimestamps",L"nvdrssel.bin"}) out.push_back({drs+L"\\"+name,inst+L"\\programdata\\nvidia-drs\\"+name});
#endif
    }
    return out;
}
bool reparse_open_allowed(bool write,Action a) {
#ifdef MUTANT_REPARSE
    (void)write;(void)a;return true;
#else
    return !write || a==Action::redirect;
#endif
}
Result map(const Policy& c,const std::wstring& raw,bool write,bool unsafe) {
    auto sp=split_namespace(raw);
    if(sp.kind==PathKind::device) {
#ifdef MUTANT_DEVICE
        return {Action::deny,raw}; // the old behaviour: a device handle is treated as an unmapped file
#else
        return {unsafe?Action::deny:Action::device,raw};
#endif
    }
    if(sp.kind==PathKind::refused) return {Action::deny,L""};
    auto p=unalias(c.aliases,canonical(sp.path)), instance=canonical(c.instance), steam=canonical(c.steam);
    auto deny=[&]() { return Result{
#ifdef MUTANT_DENY
        Action::allow,
#else
        Action::deny,
#endif
        p}; };
    if(p.empty() || instance.empty() || steam.empty() || unsafe) return deny();
#ifndef MUTANT_GAMEFILE_OFF
    for(auto& f:c.files) {
        auto real=canonical(f.real), target=canonical(f.target);
#ifdef MUTANT_GAMEFILE_FOLDER
        if(within(p,real.substr(0,real.find_last_of(L'\\')))) return {Action::redirect,target};
#endif
        if(!real.empty() && p==real) {
            if(!within(target,instance)) return deny();
            return {Action::redirect,target};
        }
    }
#endif
    if(write && within(p,steam)) return deny();
    if(within(p,instance)) return {Action::allow,p};
    for(auto& r:c.roots) {
        auto real=canonical(r.real), target=canonical(r.target);
        if(!within(target,instance) || (within(instance,real)&&!nested_allowed(c))) return deny();
        if(within(p,real)) {
#ifdef MUTANT_ROOT
            return {Action::redirect,p};
#else
            return {Action::redirect,target+p.substr(real.size())};
#endif
        }
    }
    if(write) return deny();
    return {Action::allow,p}; // reads of game/system/driver/cache data cannot mutate them
}
}

namespace redirect {
namespace {
// Lexical normal form of a drive path that failed the strict classifier: separators, case (fold), `.`/`..`,
// trailing dots/spaces and `:stream` suffixes removed per component, as Windows would. "" if not drive-absolute.
std::wstring lenient(const std::wstring& raw) {
    std::wstring s=raw;
    for(auto& c:s) if(c==L'/') c=L'\\';
    if(s.size()<3 || !((s[0]>=L'a'&&s[0]<=L'z')||(s[0]>=L'A'&&s[0]<=L'Z')) || s[1]!=L':' || s[2]!=L'\\') return L"";
    std::vector<std::wstring> parts;
    for(size_t at=3;at<=s.size();) {
        auto end=s.find(L'\\',at); if(end==std::wstring::npos) end=s.size();
        auto c=s.substr(at,end-at);
        auto colon=c.find(L':'); if(colon!=std::wstring::npos) c.resize(colon);
        while(!c.empty() && (c.back()==L'.' || c.back()==L' ')) { if(c==L"." || c==L"..") break; c.pop_back(); }
#ifndef MUTANT_UNICODE_LENIENT
        for(auto& ch:c) if(auto f=fold(ch)) ch=f;
#else
        for(auto& ch:c) if(ch>=L'A'&&ch<=L'Z') ch=wchar_t(ch+32);   // ASCII only: JOSÉ\. passes beside josé
#endif
        if(c==L".." ) { if(!parts.empty()) parts.pop_back(); }
        else if(!c.empty() && c!=L".") parts.push_back(c);
        at=end+1;
    }
    std::wstring out(1,wchar_t((s[0]>=L'A'&&s[0]<=L'Z')?s[0]+32:s[0]));out+=L":\\";
    for(size_t i=0;i<parts.size();++i) out+=(i?L"\\":L"")+parts[i];
    return out;
}
bool wildcard_leaf(const std::wstring& leaf) {
    if(leaf.empty() || leaf==L"." || leaf==L".." || leaf.compare(0,2,L"..")==0) return false;
    bool wild=false;
    for(auto c:leaf) {
        if(c<32 || c==127 || (c>=0x80 && c<0xA0) || c==L':' || c==L'|' || c==L'\\' || c==L'/' || c==L'~') return false;
        if(c==L'*' || c==L'?' || c==L'<' || c==L'>' || c==L'"') wild=true;
    }
    return wild;
}
}
Result map_query(const Policy& c,const std::wstring& raw,bool wildcard) {
    auto sp=split_namespace(raw);
    if(sp.kind==PathKind::device || sp.kind==PathKind::refused) return {Action::allow,raw}; // not a save path: untouched, as before
    auto instance=canonical(c.instance);
    std::wstring p;
#ifndef MUTANT_FIND
    if(wildcard) {
        auto at=sp.path.find_last_of(L"\\/");
        if(at!=std::wstring::npos && at>=2 && wildcard_leaf(sp.path.substr(at+1))) {
            auto dir=canonical(sp.path.substr(0,at==2?3:at));
            if(!dir.empty()) p=(dir.back()==L'\\'?dir:dir+L"\\")+sp.path.substr(at+1);
        }
    }
#endif
    if(p.empty()) p=canonical(sp.path);
    p=unalias(c.aliases,p);
    if(!p.empty()) {
        if(instance.empty()) return {Action::deny,p};
        if(within(p,instance)) return {Action::allow,raw};
#ifndef MUTANT_GAMEFILE_QUERY
        for(auto& f:c.files) {auto real=canonical(f.real),target=canonical(f.target);if(!real.empty()&&p==real&&within(target,instance))return {Action::redirect,target};}
#endif
        for(auto& r:c.roots) {
            auto real=canonical(r.real), target=canonical(r.target);
            if(!within(target,instance) || (within(instance,real)&&!nested_allowed(c))) return {Action::deny,p};
            if(within(p,real)) {
#ifdef MUTANT_QUERY_READS
                return {Action::allow,raw}; // the old behaviour: queries see the real folder
#else
#ifdef MUTANT_QUERY_ROOT0
                return {Action::redirect,canonical(c.roots[0].target)+p.substr(real.size())}; // every root answered from the first root's copy
#else
                return {Action::redirect,target+p.substr(real.size())};
#endif
#endif
            }
        }
        return {Action::allow,raw};
    }
    // Not a clean path. Windows would normalise it; do the same lexically and never let it reach a real root.
    auto lp=lenient(sp.path);
    if(lp.empty()) return {Action::allow,raw};
    if(!instance.empty() && within(lp,instance)) return {Action::allow,raw};
    for(auto& r:c.roots) if(within(lp,canonical(r.real))) return {Action::deny,lp};
    if(lp.find(L'~')!=std::wstring::npos) return {Action::deny,L"alias"};
    return {Action::allow,raw};
}
std::string repair_settings(const std::string& text) {
    std::string out;out.reserve(text.size());size_t at=0;
    while(at<text.size()) {
        auto end=text.find('\n',at);end=end==std::string::npos?text.size():end+1;std::string line=text.substr(at,end-at);at=end;
        // One line is "key" "value": the key's quotes first, then the value's.
        auto k0=line.find('"'),k1=k0==std::string::npos?k0:line.find('"',k0+1),v0=k1==std::string::npos?k1:line.find('"',k1+1);
        if(v0!=std::string::npos && v0+1<line.size() && line[v0+1]=='-') {
            auto key=line.substr(k0+1,k1-k0-1);auto v1=line.find('"',v0+1);
#ifdef MUTANT_SETTINGS_ANY_KEY
            bool upscaler=true;
#else
            bool upscaler=key.rfind("amd_fsr",0)==0||key.rfind("nvidia_",0)==0||key.rfind("intel_xess",0)==0;
#endif
#ifndef MUTANT_SETTINGS_KEPT
            if(upscaler && v1!=std::string::npos) line=line.substr(0,v0+1)+"0"+line.substr(v1);
#else
            (void)upscaler;(void)v1;
#endif
        }
        out+=line;
    }
    return out;
}
}
