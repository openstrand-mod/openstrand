#pragma once
// The Windows side of the controller navigation (padnav.h): XInput loaded by name at run time (a PC without it, such
// as a bare Wine prefix, runs the launcher as before), and small queries about the controls on screen. It decides
// nothing; padnav.cpp does, and main.cpp carries the decisions out. Only compiled with the launcher (MinGW): the
// game-free test covers padnav.cpp, not this file.
#include <winsock2.h>
#include <windows.h>
#include "padnav.h"
#include <vector>

namespace launcher::padnav {

// The first connected XInput pad's state. XInput is loaded from the system folder when first asked for; with no
// XInput, or no pad, `read` answers a pad that is not connected. A slot is searched for once a second while none is
// connected (asking about an empty slot is slow on older XInput versions).
class XInputReader {
public:
    Pad read(DWORD nowMs) {
        Pad p;
        if(!load())return p;
        if(slot_>=0){
            State s{};
            if(fn_(DWORD(slot_),&s)==0)return convert(s);
            slot_=-1;
        }
        if(nowMs-lastScan_<1000&&lastScan_!=0)return p;
        lastScan_=nowMs?nowMs:1;
        for(DWORD i=0;i<4;++i){State s{};if(fn_(i,&s)==0){slot_=int(i);return convert(s);}}
        return p;
    }
private:
    struct State {DWORD packet;WORD buttons;BYTE lt,rt;SHORT lx,ly,rx,ry;};
    using Fn=DWORD(WINAPI*)(DWORD,State*);
    bool load() {
        if(tried_)return fn_!=nullptr;
        tried_=true;
        for(auto name:{L"xinput1_4.dll",L"xinput1_3.dll",L"xinput9_1_0.dll"}){
            HMODULE m=LoadLibraryExW(name,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);   // never a copy beside the launcher
            if(!m)continue;
            fn_=reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(m,"XInputGetState")));
            if(fn_)break;
            FreeLibrary(m);
        }
        return fn_!=nullptr;
    }
    static Pad convert(const State& s){Pad p;p.connected=true;p.buttons=s.buttons;p.lx=s.lx;p.ly=s.ly;return p;}
    bool tried_=false;
    Fn fn_=nullptr;
    int slot_=-1;
    DWORD lastScan_=0;
};

inline std::wstring className(HWND h){wchar_t c[64]={};GetClassNameW(h,c,63);return c;}

// The kind of control, and how far a list or text is scrolled.
inline Widget classify(HWND h,Edge& edge) {
    auto klass=className(h);
    LONG_PTR style=GetWindowLongPtrW(h,GWL_STYLE);
    edge={};
    if(klass==L"Button"){
        switch(style&BS_TYPEMASK){
        case BS_CHECKBOX:case BS_AUTOCHECKBOX:case BS_3STATE:case BS_AUTO3STATE:case BS_RADIOBUTTON:case BS_AUTORADIOBUTTON:return Widget::Toggle;
        default:return Widget::Button;}
    }
    if(klass==L"Edit"){
        if(!(style&ES_READONLY))return Widget::Edit;
        SCROLLINFO si{sizeof(si),SIF_ALL,0,0,0,0,0};
        if(GetScrollInfo(h,SB_VERT,&si)&&si.nPage>0&&si.nMax-si.nMin+1>int(si.nPage)){
            edge.first=si.nPos<=si.nMin;edge.last=si.nPos+int(si.nPage)-1>=si.nMax;
        } else edge.first=edge.last=true;
        return Widget::Text;
    }
    if(klass==L"ListBox"){
        LRESULT count=SendMessageW(h,LB_GETCOUNT,0,0),sel=SendMessageW(h,LB_GETCURSEL,0,0);
        edge.first=count<=0||sel<=0;edge.last=count<=0||sel>=count-1;
        return Widget::List;
    }
    if(klass==L"ComboBox")return SendMessageW(h,CB_GETDROPPEDSTATE,0,0)?Widget::ComboOpen:Widget::Combo;
    return Widget::Button;
}

// The controls of one window the focus can move to: its visible, enabled children that take Tab, except the tab strip
// (LB and RB change the page) and read-only text with nothing to scroll... which still takes the focus, so that it
// can be read. Screen rectangles, in the order of `controls`.
inline void focusables(HWND scope,std::vector<HWND>& controls,std::vector<Rect>& rects) {
    controls.clear();rects.clear();
    for(HWND c=GetWindow(scope,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)){
        if(!IsWindowVisible(c)||!IsWindowEnabled(c))continue;
        if(!(GetWindowLongPtrW(c,GWL_STYLE)&WS_TABSTOP))continue;
        if(className(c)==L"SysTabControl32")continue;
        RECT r;GetWindowRect(c,&r);
        controls.push_back(c);rects.push_back({r.left,r.top,r.right,r.bottom});
    }
}

// The focus is shown by Windows' own focus rectangle (Windows hides it until the keyboard is used, so a pad turns it
// on) and by a frame around the control, which the window paints (drawRing) while a pad was the last thing used.
inline void showFocusRectangles(HWND window){SendMessageW(window,WM_CHANGEUISTATE,MAKEWPARAM(UIS_CLEAR,UISF_HIDEFOCUS),0);}
// The frame's colour (the theme's accent when set), its width and its distance from the control, in device pixels.
inline COLORREF ringColour=CLR_INVALID;
inline int ringWidth=2,ringGap=4;
inline RECT ringRect(HWND control){
    RECT r;GetWindowRect(control,&r);HWND parent=GetParent(control);
    MapWindowPoints(nullptr,parent,reinterpret_cast<POINT*>(&r),2);
    InflateRect(&r,ringGap+ringWidth-2,ringGap+ringWidth-2);return r;
}
inline void drawRing(HWND parent,HWND control) {
    if(!control||GetParent(control)!=parent||!IsWindowVisible(control))return;
    RECT r=ringRect(control);
    HDC dc=GetDC(parent);if(!dc)return;
    HBRUSH own=ringColour==CLR_INVALID?nullptr:CreateSolidBrush(ringColour);
    HBRUSH brush=own?own:GetSysColorBrush(COLOR_HIGHLIGHT);
    for(int i=0;i<ringWidth;++i){FrameRect(dc,&r,brush);InflateRect(&r,-1,-1);}
    if(own)DeleteObject(own);
    ReleaseDC(parent,dc);
}
inline void redrawRing(HWND control) {
    if(!control)return;
    RECT r=ringRect(control);
    RedrawWindow(GetParent(control),&r,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}

}
