#pragma once
// The Windows side of the launcher's look (theme.h has the values): the dark title bar, the fonts at the window's DPI,
// the colours of static text, edits and lists (WM_CTLCOLOR*), buttons and options (NM_CUSTOMDRAW: the control keeps its
// own text, state and accessibility, only its painting is ours), list and drop-down rows (owner draw with strings kept),
// the tab strip and the drop-down faces (subclassed paint), the header band with the logo, the scroll bar of a page
// that is taller than the window, and the frames around fields. GDI+ (an operating system component, loaded by the
// linker's import library) draws the anti-aliased shapes and the PNG logo that is a resource of the exe; nothing is
// installed. In Windows' high-contrast mode the palette is the system's colours and the same code paints with them.
// Only compiled with the launcher (MinGW); theme_test.cpp covers theme.cpp, not this file.
#include <winsock2.h>
#include <windows.h>
#include <commctrl.h>
#include <objidl.h>
#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>
#include "theme.h"

#ifndef GET_X_LPARAM
#define GET_X_LPARAM(lp) (int(short(LOWORD(lp))))
#define GET_Y_LPARAM(lp) (int(short(HIWORD(lp))))
#endif
namespace launcher::look {

using theme::Rgb;

// ---- A minimal GDI+ flat API (the C++ wrapper headers clash with the standard library's min and max).
namespace gp {
struct StartupInput {UINT32 version=1;void* callback=nullptr;BOOL noThread=FALSE;BOOL noCodecs=FALSE;};
struct PointF {float x,y;};
extern "C" {
int WINAPI GdiplusStartup(ULONG_PTR*,const StartupInput*,void*);
void WINAPI GdiplusShutdown(ULONG_PTR);
int WINAPI GdipCreateFromHDC(HDC,void**);
int WINAPI GdipDeleteGraphics(void*);
int WINAPI GdipSetSmoothingMode(void*,int);
int WINAPI GdipSetInterpolationMode(void*,int);
int WINAPI GdipSetPixelOffsetMode(void*,int);
int WINAPI GdipCreateSolidFill(UINT32,void**);
int WINAPI GdipDeleteBrush(void*);
int WINAPI GdipCreatePen1(UINT32,float,int,void**);
int WINAPI GdipDeletePen(void*);
int WINAPI GdipSetPenLineCap197819(void*,int,int,int);
int WINAPI GdipSetPenLineJoin(void*,int);
int WINAPI GdipCreatePath(int,void**);
int WINAPI GdipDeletePath(void*);
int WINAPI GdipAddPathArc(void*,float,float,float,float,float,float);
int WINAPI GdipClosePathFigure(void*);
int WINAPI GdipFillPath(void*,void*,void*);
int WINAPI GdipDrawPath(void*,void*,void*);
int WINAPI GdipFillEllipse(void*,void*,float,float,float,float);
int WINAPI GdipDrawEllipse(void*,void*,float,float,float,float);
int WINAPI GdipDrawLines(void*,void*,const PointF*,int);
int WINAPI GdipCreateBitmapFromStream(IStream*,void**);
int WINAPI GdipDisposeImage(void*);
int WINAPI GdipGetImageWidth(void*,UINT*);
int WINAPI GdipGetImageHeight(void*,UINT*);
int WINAPI GdipDrawImageRectI(void*,void*,int,int,int,int);
}
}

// ---- What a control is for (set by the page that creates it; the defaults are right for most).
enum class Role {Secondary,Primary,Danger,Tile,Card,Quiet};                  // push buttons; Tile: a radio button drawn as a segment; Card: a large one with a line of explanation (cards); Quiet: text only, for Back
enum class Kind {Body,Dim,Heading,Caption,Status,Help,Title};           // static text

struct State {
    theme::Palette pal=theme::dark();
    int dpi=theme::StandardDpi;
    HFONT body=nullptr,caption=nullptr,strong=nullptr,heading=nullptr,title=nullptr,icon=nullptr;
    HBRUSH bgBrush=nullptr,cardBrush=nullptr;
    ULONG_PTR gdip=0;void* logo=nullptr,*logoDark=nullptr;UINT logoW=0,logoH=0;   // logo: white line art for a dark window; logoDark: for a light one
    std::unordered_map<HWND,Role> roles;
    std::unordered_map<HWND,Kind> kinds;
    std::unordered_map<HWND,theme::Tone> tones;
    struct CardText {std::wstring sub,tag;wchar_t icon=0;};std::unordered_map<HWND,CardText> cards;   // what a Card says under its name, the small note in its corner, its icon (Segoe MDL2 Assets)
    std::unordered_map<HWND,std::wstring> hints;   // the quiet text of a drop-down with nothing chosen
    HWND hotTab=nullptr;int hotTabItem=-1;
};
inline State& state(){static State s;return s;}
inline const theme::Palette& pal(){return state().pal;}
inline int px(int logical){return theme::scale(logical,state().dpi);}
inline int lg(int device){return theme::unscale(device,state().dpi);}
inline COLORREF cr(Rgb c){return RGB(c.r,c.g,c.b);}
inline UINT32 argb(Rgb c,int alpha=255){return (UINT32(alpha)<<24)|(UINT32(c.r)<<16)|(UINT32(c.g)<<8)|c.b;}
inline std::wstring className(HWND h){wchar_t c[64]={};GetClassNameW(h,c,63);return c;}
inline std::wstring windowText(HWND h){int n=GetWindowTextLengthW(h);std::wstring s(size_t(n)+1,0);GetWindowTextW(h,s.data(),n+1);s.resize(size_t(n));return s;}

// ---- Palette, brushes and fonts.
// OPENSTRAND_UI_HIGH_CONTRAST=1 (a test copy, which has COOP_MODULE_INSTANCE set) draws the high-contrast palette from the current
// system colours, to look at that path without changing the PC's settings.
inline bool systemHighContrast(){
    wchar_t v[4]={},m[4]={};
    if(GetEnvironmentVariableW(L"OPENSTRAND_UI_HIGH_CONTRAST",v,4)&&v[0]==L'1'&&GetEnvironmentVariableW(L"COOP_MODULE_INSTANCE",m,4))return true;
    HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);return SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON);
}
inline Rgb sys(int index){auto c=GetSysColor(index);return Rgb{GetRValue(c),GetGValue(c),GetBValue(c)};}
inline void loadPalette() {
    auto& s=state();
    if(systemHighContrast())
        s.pal=theme::highContrast({sys(COLOR_WINDOW),sys(COLOR_WINDOWTEXT),sys(COLOR_GRAYTEXT),sys(COLOR_HIGHLIGHT),sys(COLOR_HIGHLIGHTTEXT),sys(COLOR_BTNFACE),sys(COLOR_BTNTEXT)});
    else s.pal=theme::dark();
    if(s.bgBrush){DeleteObject(s.bgBrush);}
    if(s.cardBrush){DeleteObject(s.cardBrush);}
    s.bgBrush=CreateSolidBrush(cr(s.pal.bg));s.cardBrush=CreateSolidBrush(cr(s.pal.card));
}
inline HFONT makeFont(int px_,int weight){return CreateFontW(-px_,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");}
inline void loadFonts() {
    auto& s=state();
    for(HFONT* f:{&s.body,&s.caption,&s.strong,&s.heading,&s.title,&s.icon})if(*f){DeleteObject(*f);*f=nullptr;}
    s.body=makeFont(px(theme::type.body.px),theme::type.body.weight);s.caption=makeFont(px(theme::type.caption.px),theme::type.caption.weight);
    s.strong=makeFont(px(theme::type.strong.px),theme::type.strong.weight);s.heading=makeFont(px(theme::type.heading.px),theme::type.heading.weight);
    s.title=makeFont(px(theme::type.title.px),theme::type.title.weight);
    s.icon=CreateFontW(-px(30),0,0,0,400,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe MDL2 Assets");
}
inline HFONT fontOf(Kind k){auto& s=state();switch(k){case Kind::Heading:return s.heading;case Kind::Title:return s.title;case Kind::Caption:case Kind::Help:return s.caption;default:return s.body;}}

// ---- Anti-aliased shapes over a DC.
struct Gfx {
    void* g=nullptr;
    explicit Gfx(HDC dc){gp::GdipCreateFromHDC(dc,&g);if(g){gp::GdipSetSmoothingMode(g,4);gp::GdipSetPixelOffsetMode(g,2);gp::GdipSetInterpolationMode(g,7);}}
    ~Gfx(){if(g)gp::GdipDeleteGraphics(g);}
    Gfx(const Gfx&)=delete;Gfx& operator=(const Gfx&)=delete;
    void* roundPath(float x,float y,float w,float h,float r) {
        void* path=nullptr;gp::GdipCreatePath(0,&path);
        float d=std::min({2*r,w,h});
        gp::GdipAddPathArc(path,x,y,d,d,180,90);gp::GdipAddPathArc(path,x+w-d,y,d,d,270,90);
        gp::GdipAddPathArc(path,x+w-d,y+h-d,d,d,0,90);gp::GdipAddPathArc(path,x,y+h-d,d,d,90,90);gp::GdipClosePathFigure(path);
        return path;
    }
    // A rounded rectangle filled and/or outlined with a stroke of `width` pixels drawn inside `r`.
    void round(RECT r,int radius,const Rgb* fill,const Rgb* line,int width=1) {
        if(!g)return;
        float x=float(r.left),y=float(r.top),w=float(r.right-r.left),h=float(r.bottom-r.top);
        if(fill){void* b=nullptr;gp::GdipCreateSolidFill(argb(*fill),&b);void* p=roundPath(x,y,w,h,float(radius));gp::GdipFillPath(g,b,p);gp::GdipDeletePath(p);gp::GdipDeleteBrush(b);}
        if(line&&width>0){
            float o=width/2.0f;void* pen=nullptr;gp::GdipCreatePen1(argb(*line),float(width),2,&pen);
            void* p=roundPath(x+o,y+o,w-width,h-width,std::max(0.0f,float(radius)-o));gp::GdipDrawPath(g,pen,p);gp::GdipDeletePath(p);gp::GdipDeletePen(pen);
        }
    }
    void circle(RECT r,const Rgb* fill,const Rgb* line,int width=1) {
        if(!g)return;
        float x=float(r.left),y=float(r.top),w=float(r.right-r.left),h=float(r.bottom-r.top);
        if(fill){void* b=nullptr;gp::GdipCreateSolidFill(argb(*fill),&b);gp::GdipFillEllipse(g,b,x,y,w,h);gp::GdipDeleteBrush(b);}
        if(line&&width>0){float o=width/2.0f;void* pen=nullptr;gp::GdipCreatePen1(argb(*line),float(width),2,&pen);gp::GdipDrawEllipse(g,pen,x+o,y+o,w-width,h-width);gp::GdipDeletePen(pen);}
    }
    void lines(const std::vector<gp::PointF>& pts,Rgb colour,float width) {
        if(!g||pts.size()<2)return;
        void* pen=nullptr;gp::GdipCreatePen1(argb(colour),width,2,&pen);gp::GdipSetPenLineCap197819(pen,2,2,0);gp::GdipSetPenLineJoin(pen,2);
        gp::GdipDrawLines(g,pen,pts.data(),int(pts.size()));gp::GdipDeletePen(pen);
    }
};
inline void fill(HDC dc,const RECT& r,Rgb c){SetDCBrushColor(dc,cr(c));FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));}
inline RECT deflate(RECT r,int d){InflateRect(&r,-d,-d);return r;}
inline int width(const RECT& r){return r.right-r.left;}
inline int height(const RECT& r){return r.bottom-r.top;}

// Text in `r`: single line vertically centred, or wrapped and centred as a block.
inline void drawText(HDC dc,RECT r,const std::wstring& s,HFONT font,Rgb colour,UINT flags) {
    auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,cr(colour));
    if(flags&DT_SINGLELINE){DrawTextW(dc,s.c_str(),int(s.size()),&r,flags|DT_VCENTER|DT_HIDEPREFIX);}
    else {
        RECT m=r;DrawTextW(dc,s.c_str(),int(s.size()),&m,(flags&~DT_VCENTER)|DT_CALCRECT|DT_HIDEPREFIX);
        int h=height(m);if(h<height(r))r.top+=(height(r)-h)/2;
        DrawTextW(dc,s.c_str(),int(s.size()),&r,(flags&~DT_VCENTER)|DT_HIDEPREFIX);
    }
    SelectObject(dc,old);
}
// The height text needs when wrapped to `widthPx` device pixels in the font of `kind` (a label that wraps at 150 %).
inline int textHeight(const std::wstring& s,int widthPx,HFONT font) {
    HDC dc=GetDC(nullptr);auto old=SelectObject(dc,font);RECT r{0,0,std::max(widthPx,1),0};
    DrawTextW(dc,s.c_str(),int(s.size()),&r,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX|DT_EDITCONTROL);
    SelectObject(dc,old);ReleaseDC(nullptr,dc);return height(r);
}
inline int textWidth(const std::wstring& s,HFONT font) {
    HDC dc=GetDC(nullptr);auto old=SelectObject(dc,font);RECT r{0,0,0,0};
    DrawTextW(dc,s.c_str(),int(s.size()),&r,DT_CALCRECT|DT_SINGLELINE|DT_NOPREFIX);
    SelectObject(dc,old);ReleaseDC(nullptr,dc);return width(r);
}

// ---- Start up and per-window setup.
inline void start() {
    auto& s=state();
    gp::StartupInput in;gp::GdiplusStartup(&s.gdip,&in,nullptr);
    loadPalette();loadFonts();
}
// A PNG resource of this exe decoded once (GDI+); null when it cannot be.
inline void* loadPng(HINSTANCE instance,int resource,UINT* w,UINT* h) {
    HRSRC r=FindResourceW(instance,MAKEINTRESOURCEW(resource),RT_RCDATA);if(!r)return nullptr;
    HGLOBAL g=LoadResource(instance,r);DWORD n=SizeofResource(instance,r);const void* data=g?LockResource(g):nullptr;if(!data||!n)return nullptr;
    HGLOBAL copy=GlobalAlloc(GMEM_MOVEABLE,n);if(!copy)return nullptr;
    memcpy(GlobalLock(copy),data,n);GlobalUnlock(copy);
    IStream* stream=nullptr;if(CreateStreamOnHGlobal(copy,TRUE,&stream)!=S_OK){GlobalFree(copy);return nullptr;}
    void* image=nullptr;
    if(gp::GdipCreateBitmapFromStream(stream,&image)==0){if(w)gp::GdipGetImageWidth(image,w);if(h)gp::GdipGetImageHeight(image,h);}else image=nullptr;
    stream->Release();   // the bitmap keeps what it needs
    return image;
}
inline void loadLogos(HINSTANCE instance,int whiteResource,int darkResource) {
    auto& s=state();if(s.logo)return;
    s.logo=loadPng(instance,whiteResource,&s.logoW,&s.logoH);s.logoDark=loadPng(instance,darkResource,nullptr,nullptr);
}
// The title bar in the dark scheme where Windows has the attributes (10 build 18985 and later, 11): looked up by name, so
// older Windows simply keeps its own bar.
inline void titleBar(HWND h) {
    static auto set=reinterpret_cast<HRESULT(WINAPI*)(HWND,DWORD,const void*,DWORD)>(reinterpret_cast<void*>(
        GetProcAddress(LoadLibraryExW(L"dwmapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32),"DwmSetWindowAttribute")));
    if(!set)return;
    auto& p=pal();BOOL dark=!p.highContrast;
    if(set(h,20,&dark,sizeof(dark))!=S_OK){set(h,19,&dark,sizeof(dark));}
    if(p.highContrast)return;
    COLORREF caption=cr(p.bg),text=cr(p.ink),border=cr(p.rule);
    set(h,35,&caption,sizeof(caption));set(h,36,&text,sizeof(text));set(h,34,&border,sizeof(border));
}
// The dark scroll bars of lists and edits (the Explorer theme's dark variant, Windows 10 1809 and later; harmless before).
inline void skin(HWND h) {
    if(pal().highContrast)return;
    static auto set=reinterpret_cast<HRESULT(WINAPI*)(HWND,LPCWSTR,LPCWSTR)>(reinterpret_cast<void*>(
        GetProcAddress(LoadLibraryExW(L"uxtheme.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32),"SetWindowTheme")));
    if(set)set(h,L"DarkMode_Explorer",nullptr);
}
inline void role(HWND h,Role r){state().roles[h]=r;}
inline void card(HWND h,wchar_t icon,const std::wstring& sub,const std::wstring& tag=L""){auto& c=state().cards[h];if(c.icon==icon&&c.sub==sub&&c.tag==tag)return;c={sub,tag,icon};InvalidateRect(h,nullptr,FALSE);}
inline void hint(HWND h,const std::wstring& s){state().hints[h]=s;InvalidateRect(h,nullptr,FALSE);}
inline void kind(HWND h,Kind k){auto& s=state();s.kinds[h]=k;SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(fontOf(k)),TRUE);}
inline void tone(HWND h,theme::Tone t){auto& s=state();auto it=s.tones.find(h);if(it!=s.tones.end()&&it->second==t)return;s.tones[h]=t;InvalidateRect(h,nullptr,TRUE);}
inline Role roleOf(HWND h) {
    auto& s=state();auto it=s.roles.find(h);if(it!=s.roles.end())return it->second;
    auto style=GetWindowLongPtrW(h,GWL_STYLE);
    return (style&BS_TYPEMASK)==BS_DEFPUSHBUTTON?Role::Primary:Role::Secondary;
}
inline Kind kindOf(HWND h){auto& s=state();auto it=s.kinds.find(h);return it==s.kinds.end()?Kind::Body:it->second;}

// Paints a window's background and what `draw` puts on it in one step (a memory bitmap): never an empty background in
// between. `print` is the DC of a WM_PRINTCLIENT, null for WM_PAINT.
template<class Draw> void paintWindow(HWND h,HDC print,Draw draw) {
    PAINTSTRUCT ps{};HDC target=print?print:BeginPaint(h,&ps);RECT rc;GetClientRect(h,&rc);if(!print)rc=ps.rcPaint;
    if(target&&width(rc)>0&&height(rc)>0) {
        // From the window's own corner, not the area's: GDI+ clips to the bitmap without the DC's origin, which lost the frames
        // of fields low in the window.
        HDC mem=CreateCompatibleDC(target);HBITMAP bmp=CreateCompatibleBitmap(target,rc.right,rc.bottom);auto old=SelectObject(mem,bmp);
        IntersectClipRect(mem,rc.left,rc.top,rc.right,rc.bottom);fill(mem,rc,pal().bg);draw(mem);
        BitBlt(target,rc.left,rc.top,width(rc),height(rc),mem,rc.left,rc.top,SRCCOPY);
        SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);
    }
    if(!print)EndPaint(h,&ps);
}

// ---- WM_CTLCOLOR*: static text, edits, lists.
inline bool isField(const std::wstring& k){return k==L"Edit"||k==L"ListBox"||k==L"ComboBox"||k==L"ComboLBox";}
inline HBRUSH ctlColor(UINT msg,HDC dc,HWND c) {
    auto& s=state();auto& p=s.pal;auto klass=className(c);bool enabled=IsWindowEnabled(c)!=0;
    if(msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX||(msg==WM_CTLCOLORSTATIC&&klass==L"Edit")) {
        SetTextColor(dc,cr(enabled?p.ink:p.disabledInk));SetBkColor(dc,cr(p.card));return s.cardBrush;
    }
    Rgb text=p.ink;
    switch(kindOf(c)) {
    case Kind::Dim:case Kind::Caption:case Kind::Help:text=p.dim;break;
    case Kind::Heading:text=p.ink;break;
    case Kind::Status:{auto it=s.tones.find(c);auto t=it==s.tones.end()?theme::Tone::Normal:it->second;
        text=t==theme::Tone::Bad?p.bad:t==theme::Tone::Warn?p.warn:t==theme::Tone::Good?p.ok:p.ink;break;}
    default:break;
    }
    if(!enabled)text=p.disabledInk;
    SetTextColor(dc,cr(text));SetBkColor(dc,cr(p.bg));return s.bgBrush;
}

// ---- Buttons and options.
inline bool focusVisible(HWND h){HWND top=GetAncestor(h,GA_ROOT);return !(SendMessageW(top,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS);}
// Draws one button in its own memory bitmap (no flicker) when Windows asks (NM_CUSTOMDRAW stage CDDS_PREPAINT).
inline LRESULT drawButton(NMCUSTOMDRAW* nm) {
    if(nm->dwDrawStage!=CDDS_PREPAINT)return CDRF_DODEFAULT;
    auto& p=pal();HWND h=nm->hdr.hwndFrom;HDC target=nm->hdc;RECT rc=nm->rc;
    int w=width(rc),hgt=height(rc);if(w<=0||hgt<=0)return CDRF_SKIPDEFAULT;
    HDC dc=CreateCompatibleDC(target);HBITMAP bmp=CreateCompatibleBitmap(target,w,hgt);auto oldBmp=SelectObject(dc,bmp);
    RECT all{0,0,w,hgt};fill(dc,all,p.bg);
    auto style=GetWindowLongPtrW(h,GWL_STYLE);auto type=style&BS_TYPEMASK;
    bool enabled=IsWindowEnabled(h)!=0,pressed=(nm->uItemState&CDIS_SELECTED)!=0,hot=(nm->uItemState&CDIS_HOT)!=0;
    bool focus=GetFocus()==h&&focusVisible(h);
    std::wstring text=windowText(h);
    bool isRadio=type==BS_RADIOBUTTON||type==BS_AUTORADIOBUTTON,isCheck=type==BS_CHECKBOX||type==BS_AUTOCHECKBOX||type==BS_3STATE||type==BS_AUTO3STATE;
    bool checked=(isRadio||isCheck)&&SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED;
    Role role_=roleOf(h);
    int inset=px(2),radius=px(theme::sizes.radius);
    Gfx g(dc);
    auto ring=[&](Rgb c){RECT r=all;g.round(r,radius+px(1),nullptr,&c,px(theme::sizes.focusRing));};
    if(role_==Role::Card) {
        const State::CardText none;auto it=state().cards.find(h);const auto& c=it==state().cards.end()?none:it->second;
        RECT face=deflate(all,inset);const bool lit=enabled&&(hot||pressed||focus);
        Rgb fillc=!enabled?p.bg:checked?p.selection:pressed?p.pressed:hot?p.hover:p.card,line=checked||lit||!c.tag.empty()?p.accent:p.rule;
        g.round(face,px(theme::sizes.radius+4),&fillc,&line,checked?px(2):px(1));
        const Rgb name=!enabled?p.disabledInk:checked?p.selectionInk:p.ink,quiet=!enabled?p.disabledInk:checked?p.selectionInk:p.dim;
        const int pad=px(20);RECT r=face;InflateRect(&r,-pad,-px(14));
        const bool tall=c.icon&&hgt>=px(130);
        if(c.icon){RECT i=r;if(tall)i.bottom=i.top+px(36);else i.right=i.left+px(36);drawText(dc,i,std::wstring(1,c.icon),state().icon,enabled?p.accent:p.disabledInk,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX);}
        if(!c.tag.empty()){RECT t=r;t.bottom=t.top+px(18);drawText(dc,t,c.tag,state().caption,p.accent,DT_RIGHT|DT_SINGLELINE|DT_NOPREFIX);}
        if(tall)r.top+=px(36)+px(14);else if(c.icon)r.left+=px(36)+px(18);
        const int nameH=px(26),subH=c.sub.empty()?0:std::min(textHeight(c.sub,width(r),state().body),height(r)-nameH);
        if(!tall)r.top+=std::max(0,(height(r)-nameH-subH)/2);
        RECT n=r;n.bottom=n.top+nameH;drawText(dc,n,text,state().heading,name,DT_LEFT|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        RECT s=r;s.top=n.bottom;s.bottom=s.top+subH;if(subH>0)drawText(dc,s,c.sub,state().body,quiet,DT_LEFT|DT_WORDBREAK|DT_NOPREFIX);
        if(focus)ring(p.accent);
    } else if(role_==Role::Quiet) {
        RECT t=all;drawText(dc,t,text,state().body,!enabled?p.disabledInk:hot||pressed?p.ink:p.accent,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX);
        if(focus)ring(p.accent);
    } else if(isRadio&&role_==Role::Tile) {
        RECT face=deflate(all,inset);
        Rgb fillc=checked?p.selection:pressed?p.pressed:hot?p.hover:p.card;Rgb line=checked?p.accent:p.rule;
        if(!enabled){fillc=p.bg;line=p.rule;}
        g.round(face,radius,&fillc,&line,checked?px(2):px(1));
        {RECT tr=face;InflateRect(&tr,-px(8),0);drawText(dc,tr,text,checked?state().strong:state().body,enabled?(checked?p.selectionInk:p.ink):p.disabledInk,DT_CENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);}
        if(focus)ring(p.accent);
    } else if(isRadio||isCheck) {
        int box=px(18);RECT row=all;
        RECT glyph{row.left+inset,row.top+(isRadio?px(5):px(5)),row.left+inset+box,row.top+px(5)+box};
        if(hgt>px(theme::sizes.checkRow)*3/2)glyph.top=row.top+px(5),glyph.bottom=glyph.top+box;   // multi-line text: the box stays at the first line
        Rgb edge=!enabled?p.disabledInk:checked?p.accent:(hot||pressed)?p.ink:p.dim;
        Rgb inside=checked&&enabled?p.accent:pressed?p.pressed:hot?p.hover:p.card;
        if(isCheck) {
            g.round(glyph,px(4),&inside,&edge,px(1));
            if(checked) {
                float x=float(glyph.left),y=float(glyph.top),s=float(box);
                g.lines({{x+s*0.26f,y+s*0.52f},{x+s*0.43f,y+s*0.70f},{x+s*0.76f,y+s*0.31f}},enabled?p.onAccent:p.disabledInk,float(std::max(2,px(2))));
            }
        } else {
            g.circle(glyph,&p.card,&edge,checked?px(2):px(1));
            if(checked){RECT dot=deflate(glyph,px(5));Rgb c=enabled?p.accent:p.disabledInk;g.circle(dot,&c,nullptr);}
        }
        RECT t{glyph.right+px(10),row.top,row.right-inset,row.bottom};
        drawText(dc,t,text,state().body,enabled?p.ink:p.disabledInk,DT_LEFT|DT_WORDBREAK|DT_NOPREFIX|DT_VCENTER);
        if(focus){RECT f=all;InflateRect(&f,-px(1),-px(1));ring(p.accent);}
    } else {   // push button
        RECT face=deflate(all,inset);
        Rgb fillc,line,ink;int lw=px(1);
        switch(role_) {
        case Role::Primary:
            fillc=!enabled?p.card:pressed?p.accentPressed:hot?p.accentHover:p.accent;line=fillc;ink=enabled?p.onAccent:p.disabledInk;
            if(!enabled)line=p.rule;
            break;
        case Role::Danger:
            fillc=!enabled?p.bg:pressed?p.pressed:hot?p.hover:p.card;line=enabled&&(hot||pressed)?p.bad:p.rule;ink=enabled?p.bad:p.disabledInk;break;
        default:
            fillc=!enabled?p.bg:pressed?p.pressed:hot?p.hover:p.card;line=!enabled?p.rule:hot||pressed?p.dim:p.rule;ink=enabled?p.ink:p.disabledInk;break;
        }
        g.round(face,radius,&fillc,&line,lw);
        {RECT tr=face;InflateRect(&tr,-px(10),0);HFONT f=role_==Role::Primary?state().strong:state().body;
         if(textWidth(text,f)>width(tr)&&textWidth(text,state().caption)<=width(tr))f=state().caption;   // a long label in a narrow button: the small size, one line
         drawText(dc,tr,text,f,ink,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX|DT_VCENTER|DT_END_ELLIPSIS);}
        if(focus)ring(role_==Role::Primary?p.ink:p.accent);
    }
    BitBlt(target,rc.left,rc.top,w,hgt,dc,0,0,SRCCOPY);
    SelectObject(dc,oldBmp);DeleteObject(bmp);DeleteDC(dc);
    return CDRF_SKIPDEFAULT;
}

// A button is painted here, not by the button class. A themed button answers WM_PAINT after a click from its buffered
// state animation (pressed to normal) and never asks for NM_CUSTOMDRAW again, so the pressed look came back over the
// selected one, in a lighter weight, until the pointer left. Here every paint asks drawButton for the current state.
inline LRESULT CALLBACK buttonProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
    switch(m) {
    case WM_PAINT:case WM_PRINTCLIENT:{
        PAINTSTRUCT ps{};HDC dc=m==WM_PRINTCLIENT?reinterpret_cast<HDC>(w):w?reinterpret_cast<HDC>(w):BeginPaint(h,&ps);
        if(dc) {
            NMCUSTOMDRAW nm{};nm.hdr={h,UINT_PTR(GetDlgCtrlID(h)),NM_CUSTOMDRAW};nm.dwDrawStage=CDDS_PREPAINT;nm.hdc=dc;GetClientRect(h,&nm.rc);
            auto state=SendMessageW(h,BM_GETSTATE,0,0);POINT pt;GetCursorPos(&pt);
            if(state&BST_PUSHED)nm.uItemState|=CDIS_SELECTED;
            if(IsWindowEnabled(h)&&WindowFromPoint(pt)==h)nm.uItemState|=CDIS_HOT;
            if(state&BST_FOCUS)nm.uItemState|=CDIS_FOCUS;
            if(!IsWindowEnabled(h))nm.uItemState|=CDIS_DISABLED;
            drawButton(&nm);
        }
        if(m==WM_PAINT&&!w)EndPaint(h,&ps);
        return 0;}
    case WM_MOUSEMOVE:if(!GetPropW(h,L"os.btnhot")){SetPropW(h,L"os.btnhot",reinterpret_cast<HANDLE>(1));TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);InvalidateRect(h,nullptr,FALSE);}break;
    case WM_MOUSELEAVE:RemovePropW(h,L"os.btnhot");InvalidateRect(h,nullptr,FALSE);break;
    case WM_NCDESTROY:RemovePropW(h,L"os.btnhot");RemoveWindowSubclass(h,buttonProc,4);break;
    }
    return DefSubclassProc(h,m,w,l);
}
inline void subclassButton(HWND h){SetWindowSubclass(h,buttonProc,4,0);}

// ---- Owner-draw rows of lists and drop-downs (strings kept: LB_GETTEXT and CB_GETLBTEXT still answer).
inline void measureItem(MEASUREITEMSTRUCT* m){m->itemHeight=UINT(px(theme::sizes.listRow));}
inline void paintCombo(HWND h,HDC dc);
inline void drawItem(DRAWITEMSTRUCT* d) {
    if(d->CtlType!=ODT_LISTBOX&&d->CtlType!=ODT_COMBOBOX)return;
    auto& p=pal();HDC dc=d->hDC;RECT r=d->rcItem;
    if(int(d->itemID)<0){fill(dc,r,p.card);return;}   // an empty list's focus rectangle: nothing
    bool selected=(d->itemState&ODS_SELECTED)!=0&&d->CtlType==ODT_LISTBOX?true:(d->itemState&ODS_SELECTED)!=0;
    bool inEdit=(d->itemState&ODS_COMBOBOXEDIT)!=0;
    // Windows draws a closed face by itself when its list closes or the focus leaves it, outside WM_PAINT and a few pixels
    // to the right of ours: the same face instead.
    if(inEdit&&d->CtlType==ODT_COMBOBOX&&!p.highContrast){paintCombo(d->hwndItem,dc);return;}
    Rgb bg=selected&&!inEdit?p.selection:p.card,ink=selected&&!inEdit?p.selectionInk:p.ink;
    if(!IsWindowEnabled(d->hwndItem))ink=p.disabledInk;
    // A drop-down row that cannot be chosen (item data 2) is grey; a heading row (item data 1) is a group title, never selected.
    const bool comboRow=d->CtlType==ODT_COMBOBOX&&!inEdit;
    const LRESULT rowData=comboRow?SendMessageW(d->hwndItem,CB_GETITEMDATA,d->itemID,0):0;
    if(rowData==2)ink=p.disabledInk;
    fill(dc,r,bg);
    wchar_t buf[1024]={};UINT getLen=d->CtlType==ODT_LISTBOX?LB_GETTEXTLEN:CB_GETLBTEXTLEN,get=d->CtlType==ODT_LISTBOX?LB_GETTEXT:CB_GETLBTEXT;
    LRESULT n=SendMessageW(d->hwndItem,getLen,d->itemID,0);
    std::wstring text;
    if(n>0&&n<1023){SendMessageW(d->hwndItem,get,d->itemID,reinterpret_cast<LPARAM>(buf));text=buf;}
    else if(n>=1023){std::wstring big(size_t(n)+1,0);SendMessageW(d->hwndItem,get,d->itemID,reinterpret_cast<LPARAM>(big.data()));big.resize(size_t(n));text=big;}
    RECT t=r;t.left+=px(10);t.right-=px(8);
    if(comboRow&&rowData==1){fill(dc,r,p.card);drawText(dc,t,text,state().strong,p.accent,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);return;}
    // A heading row (item data 1, set by the page that fills the list) is a group title, never selected.
    if(d->CtlType==ODT_LISTBOX&&SendMessageW(d->hwndItem,LB_GETITEMDATA,d->itemID,0)==1){
        fill(dc,r,p.card);drawText(dc,t,text,state().strong,p.accent,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);return;}
    // Columns: "name<TAB>value<TAB>key" (the owner's rules): the first two in ink, the last quiet.
    if(d->CtlType==ODT_LISTBOX&&text.find(L'\t')!=std::wstring::npos){
        std::vector<std::wstring> cells;size_t from=0;
        for(;;){auto at=text.find(L'\t',from);if(at==std::wstring::npos){cells.push_back(text.substr(from));break;}cells.push_back(text.substr(from,at-from));from=at+1;}
        int total=width(t);int w0=total*38/100,w1=total*40/100;
        RECT c0{t.left,t.top,t.left+w0-px(6),t.bottom},c1{t.left+w0,t.top,t.left+w0+w1-px(6),t.bottom},c2{t.left+w0+w1,t.top,t.right,t.bottom};
        drawText(dc,c0,cells[0],state().body,ink,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
        if(cells.size()>1)drawText(dc,c1,cells[1],state().body,ink,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
        if(cells.size()>2)drawText(dc,c2,cells[2],state().caption,selected?ink:p.dim,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
        if(selected){RECT bar{r.left,r.top+px(5),r.left+px(3),r.bottom-px(5)};fill(dc,bar,p.accent);}
        return;}
    drawText(dc,t,text,state().body,ink,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
    if(selected&&d->CtlType==ODT_LISTBOX){RECT bar{r.left,r.top+px(5),r.left+px(3),r.bottom-px(5)};fill(dc,bar,p.accent);}
}

// ---- Drop-down faces and the tab strip: subclassed paint (the control still answers every message and keeps its text).
inline void paintCombo(HWND h,HDC dc) {
    auto& p=pal();RECT rc;GetClientRect(h,&rc);
    HDC mem=CreateCompatibleDC(dc);HBITMAP bmp=CreateCompatibleBitmap(dc,width(rc),height(rc));auto old=SelectObject(mem,bmp);
    fill(mem,rc,p.card);
    bool enabled=IsWindowEnabled(h)!=0,hot=GetPropW(h,L"os.hot")!=nullptr,open=SendMessageW(h,CB_GETDROPPEDSTATE,0,0)!=0;
    int sel=int(SendMessageW(h,CB_GETCURSEL,0,0));std::wstring text;
    if(sel>=0){LRESULT n=SendMessageW(h,CB_GETLBTEXTLEN,sel,0);if(n>0){text.assign(size_t(n)+1,0);SendMessageW(h,CB_GETLBTEXT,sel,reinterpret_cast<LPARAM>(text.data()));text.resize(size_t(n));}}
    Rgb ink=enabled?p.ink:p.disabledInk;
    if(hot&&enabled&&!open){RECT inner=rc;fill(mem,inner,p.hover);}
    RECT t=rc;t.left+=px(10);t.right-=px(34);
    if(text.empty()){auto it=state().hints.find(h);if(it!=state().hints.end()){drawText(mem,t,it->second,state().body,enabled?p.dim:p.disabledInk,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);}}
    drawText(mem,t,text,state().body,ink,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
    // The chevron.
    {Gfx g(mem);float cx=float(rc.right-px(18)),cy=float(rc.top+height(rc)/2.0f),a=float(px(4));
     g.lines({{cx-a,cy-a/2},{cx,cy+a/2},{cx+a,cy-a/2}},enabled?(open?p.accent:p.dim):p.disabledInk,float(std::max(1,px(2)))*0.9f);}
    BitBlt(dc,0,0,width(rc),height(rc),mem,0,0,SRCCOPY);
    SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);
}
inline LRESULT CALLBACK comboProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
    switch(m) {
    case WM_ERASEBKGND:return 1;
    case WM_MOUSEWHEEL:if(!SendMessageW(h,CB_GETDROPPEDSTATE,0,0))return SendMessageW(GetParent(h),m,w,l);break;   // the wheel scrolls the page: it never changes a closed choice
    case WM_PAINT:case WM_PRINTCLIENT:{
        if(pal().highContrast)break;
        PAINTSTRUCT ps;HDC dc=m==WM_PRINTCLIENT?reinterpret_cast<HDC>(w):BeginPaint(h,&ps);paintCombo(h,dc);if(m==WM_PAINT)EndPaint(h,&ps);return 0;}
    case WM_MOUSEMOVE:if(!GetPropW(h,L"os.hot")){SetPropW(h,L"os.hot",reinterpret_cast<HANDLE>(1));TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);InvalidateRect(h,nullptr,FALSE);}break;
    case WM_MOUSELEAVE:RemovePropW(h,L"os.hot");InvalidateRect(h,nullptr,FALSE);break;
    case WM_SETFOCUS:case WM_KILLFOCUS:case WM_ENABLE:InvalidateRect(h,nullptr,FALSE);InvalidateRect(GetParent(h),nullptr,FALSE);break;
    case WM_NCDESTROY:RemovePropW(h,L"os.hot");RemoveWindowSubclass(h,comboProc,1);break;
    }
    return DefSubclassProc(h,m,w,l);
}
inline void paintTab(HWND h,HDC dc) {
    auto& p=pal();auto& s=state();RECT rc;GetClientRect(h,&rc);
    HDC mem=CreateCompatibleDC(dc);HBITMAP bmp=CreateCompatibleBitmap(dc,width(rc),height(rc));auto old=SelectObject(mem,bmp);
    fill(mem,rc,p.bg);
    {RECT rule{rc.left,rc.bottom-std::max(1,px(1)),rc.right,rc.bottom};fill(mem,rule,p.rule);}   // the strip sits on the band's hairline
    int count=int(SendMessageW(h,TCM_GETITEMCOUNT,0,0)),cur=int(SendMessageW(h,TCM_GETCURSEL,0,0));
    bool focus=GetFocus()==h&&focusVisible(h);
    for(int i=0;i<count;++i) {
        RECT r;SendMessageW(h,TCM_GETITEMRECT,i,reinterpret_cast<LPARAM>(&r));
        wchar_t buf[64]={};TCITEMW item{};item.mask=TCIF_TEXT;item.pszText=buf;item.cchTextMax=63;SendMessageW(h,TCM_GETITEMW,i,reinterpret_cast<LPARAM>(&item));
        bool selected=i==cur,hot=s.hotTab==h&&s.hotTabItem==i;
        Rgb ink=selected?p.accent:hot?p.ink:p.dim;
        drawText(mem,r,buf,selected?s.strong:s.body,ink,DT_CENTER|DT_SINGLELINE|DT_NOPREFIX);
        if(selected){RECT bar{r.left+px(6),rc.bottom-px(3),r.right-px(6),rc.bottom};Gfx g(mem);g.round(bar,px(1),&p.accent,nullptr);}
        if(selected&&focus){RECT f=r;f.top+=px(6);f.bottom-=px(7);Gfx g(mem);g.round(f,px(5),nullptr,&p.accent,px(2));}
    }
    BitBlt(dc,0,0,width(rc),height(rc),mem,0,0,SRCCOPY);
    SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);
}
inline LRESULT CALLBACK tabProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
    auto& s=state();
    switch(m) {
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:case WM_PRINTCLIENT:{
        PAINTSTRUCT ps;HDC dc=m==WM_PRINTCLIENT?reinterpret_cast<HDC>(w):BeginPaint(h,&ps);paintTab(h,dc);if(m==WM_PAINT)EndPaint(h,&ps);return 0;}
    case WM_MOUSEMOVE:{
        TCHITTESTINFO ht{{GET_X_LPARAM(l),GET_Y_LPARAM(l)},0};int i=int(SendMessageW(h,TCM_HITTEST,0,reinterpret_cast<LPARAM>(&ht)));
        if(s.hotTab!=h||s.hotTabItem!=i){s.hotTab=h;s.hotTabItem=i;InvalidateRect(h,nullptr,FALSE);TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);}
        break;}
    case WM_MOUSELEAVE:s.hotTab=nullptr;s.hotTabItem=-1;InvalidateRect(h,nullptr,FALSE);break;
    case WM_SETFOCUS:case WM_KILLFOCUS:InvalidateRect(h,nullptr,FALSE);break;
    case WM_KEYDOWN:   // the strip is horizontal: Left and Right (Windows) and, as in a menu, Up and Down
        if(w==VK_UP)return DefSubclassProc(h,m,VK_LEFT,l);
        if(w==VK_DOWN)return DefSubclassProc(h,m,VK_RIGHT,l);
        break;
    case WM_NCDESTROY:RemoveWindowSubclass(h,tabProc,2);break;
    }
    return DefSubclassProc(h,m,w,l);
}
// A drop-down at (x,y,w,h) in device pixels where h is the height of the closed face: the item height is adjusted until the
// window is exactly that tall (borders differ between Windows versions), and the window keeps room for eight rows when it
// opens.
inline bool isAt(HWND c,int x,int y,int w,int h) {
    RECT r;GetWindowRect(c,&r);MapWindowPoints(nullptr,GetParent(c),reinterpret_cast<POINT*>(&r),2);
    return r.left==x&&r.top==y&&width(r)==w&&height(r)==h;
}
inline void placeCombo(HWND combo,int x,int y,int w,int h) {
    if(isAt(combo,x,y,w,h)&&SendMessageW(combo,CB_GETITEMHEIGHT,0,0)==px(theme::sizes.listRow))return;   // nothing changed: nothing to repaint
    SendMessageW(combo,CB_SETITEMHEIGHT,0,px(theme::sizes.listRow));
    int item=std::max(8,h-2);
    for(int i=0;i<3;++i) {
        SendMessageW(combo,CB_SETITEMHEIGHT,WPARAM(-1),item);
        SetWindowPos(combo,nullptr,x,y,w,h+8*px(theme::sizes.listRow),SWP_NOZORDER|SWP_NOACTIVATE);
        RECT r;GetWindowRect(combo,&r);int actual=height(r);
        if(actual==h||actual<=0)break;
        item+=h-actual;
    }
}
inline void subclassCombo(HWND h){SetWindowSubclass(h,comboProc,1,0);skin(h);}
inline void subclassTab(HWND h){SetWindowSubclass(h,tabProc,2,0);}

// ---- Edits: the text is centred in a single-line field (the control's client area is shrunk at top and bottom, and the
// strip that frees is painted with the field colour).
inline LRESULT CALLBACK editProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
    switch(m) {
    case WM_NCCALCSIZE:{
        LRESULT r=DefSubclassProc(h,m,w,l);
        if(w){
            auto* p=reinterpret_cast<NCCALCSIZE_PARAMS*>(l);
            bool multi=(GetWindowLongPtrW(h,GWL_STYLE)&ES_MULTILINE)!=0;
            int off=px(4);
            if(!multi){HDC dc=GetDC(h);auto old=SelectObject(dc,state().body);TEXTMETRICW tm{};GetTextMetricsW(dc,&tm);SelectObject(dc,old);ReleaseDC(h,dc);off=std::max(0,(height(p->rgrc[0])-int(tm.tmHeight))/2);}
            if(height(p->rgrc[0])>2*off+px(8)){p->rgrc[0].top+=off;p->rgrc[0].bottom-=off;}
        }
        return r;}
    case WM_NCPAINT:{
        HDC dc=GetWindowDC(h);RECT wr;GetWindowRect(h,&wr);RECT cl;GetClientRect(h,&cl);POINT o{0,0};ClientToScreen(h,&o);
        OffsetRect(&cl,o.x-wr.left,o.y-wr.top);ExcludeClipRect(dc,cl.left,cl.top,cl.right,cl.bottom);
        RECT all{0,0,width(wr),height(wr)};fill(dc,all,pal().card);ReleaseDC(h,dc);return 0;}
    case WM_NCDESTROY:RemoveWindowSubclass(h,editProc,3);break;
    }
    return DefSubclassProc(h,m,w,l);
}
inline void subclassEdit(HWND h){SetWindowSubclass(h,editProc,3,0);skin(h);}

// ---- Frames around fields, drawn by the window that holds them (the window clips its children, so only the 2 px ring and
// the corners outside each control are painted).
inline int fieldInset(){return px(2);}
inline void paintFrames(HWND parent,HDC dc) {
    auto& p=pal();HWND focus=GetFocus();
    Gfx g(dc);
    for(HWND c=GetWindow(parent,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)) {
        if(!IsWindowVisible(c))continue;
        auto k=className(c);if(!isField(k))continue;
        RECT r;GetWindowRect(c,&r);MapWindowPoints(nullptr,parent,reinterpret_cast<POINT*>(&r),2);
        InflateRect(&r,fieldInset(),fieldInset());
        if(!RectVisible(dc,&r))continue;   // outside what is being painted
        bool focused=focus==c||(k==L"ComboBox"&&SendMessageW(c,CB_GETDROPPEDSTATE,0,0));
        bool enabled=IsWindowEnabled(c)!=0;
        Rgb line=focused?p.accent:p.rule;
        g.round(r,px(theme::sizes.radius-2),enabled?&p.card:&p.bg,&line,focused?px(2):px(1));
    }
}
// Where the frame of a field lies (to repaint it when the focus moves).
inline RECT frameRect(HWND c) {
    RECT r;GetWindowRect(c,&r);HWND parent=GetParent(c);MapWindowPoints(nullptr,parent,reinterpret_cast<POINT*>(&r),2);
    InflateRect(&r,fieldInset()+px(1),fieldInset()+px(1));return r;
}

// ---- The header band: the logo on the left, a version line on the right, a hairline at the foot. Its text is the version.
inline LRESULT CALLBACK bandProc(HWND h,UINT m,WPARAM w,LPARAM l) {
    switch(m) {
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:case WM_PRINTCLIENT:{
        auto& p=pal();auto& s=state();PAINTSTRUCT ps;HDC target=m==WM_PRINTCLIENT?reinterpret_cast<HDC>(w):BeginPaint(h,&ps);
        RECT rc;GetClientRect(h,&rc);HDC dc=CreateCompatibleDC(target);HBITMAP bmp=CreateCompatibleBitmap(target,width(rc),height(rc));auto old=SelectObject(dc,bmp);
        fill(dc,rc,p.bg);
        void* mark=theme::luminance(p.bg)>0.5&&s.logoDark?s.logoDark:s.logo;
        if(mark&&s.logoW&&s.logoH) {
            int lh=height(rc)-px(18),lw=int(double(lh)*s.logoW/s.logoH);
            Gfx g(dc);gp::GdipDrawImageRectI(g.g,mark,px(theme::sizes.margin),px(8),lw,lh);
        }
        auto version=windowText(h);
        if(!version.empty()){RECT t{rc.left,px(14),rc.right-px(theme::sizes.margin),px(14)+px(24)};drawText(dc,t,version,s.caption,p.dim,DT_RIGHT|DT_SINGLELINE|DT_NOPREFIX);}
        RECT rule{rc.left,rc.bottom-px(1),rc.right,rc.bottom};fill(dc,rule,p.rule);
        BitBlt(target,0,0,width(rc),height(rc),dc,0,0,SRCCOPY);
        SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);if(m==WM_PAINT)EndPaint(h,&ps);return 0;}
    }
    return DefWindowProcW(h,m,w,l);
}
// The strip under the page: a hairline above and the help text (a static control of the window sets the text).
inline LRESULT CALLBACK scrollProc(HWND h,UINT m,WPARAM w,LPARAM l);
enum {ScrollSet=WM_APP+40,ScrollMoved=WM_APP+41};   // ScrollSet: wParam=content, lParam=MAKELONG(page,pos); ScrollMoved goes to the parent: wParam=position
struct ScrollInfo {int content=0,page=0,pos=0;bool dragging=false;int grab=0;bool hot=false;};
inline RECT thumbRect(HWND h,const ScrollInfo& si) {
    RECT rc;GetClientRect(h,&rc);int track=height(rc);
    int thumb=std::max(px(36),si.content>0?int(double(track)*si.page/si.content):track);thumb=std::min(thumb,track);
    int range=std::max(1,si.content-si.page);int top=int(double(track-thumb)*si.pos/range);
    return RECT{rc.left,top,rc.right,top+thumb};
}
inline LRESULT CALLBACK scrollProc(HWND h,UINT m,WPARAM w,LPARAM l) {
    auto* si=reinterpret_cast<ScrollInfo*>(GetWindowLongPtrW(h,GWLP_USERDATA));
    switch(m) {
    case WM_NCCREATE:SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(new ScrollInfo));break;
    case WM_NCDESTROY:delete si;SetWindowLongPtrW(h,GWLP_USERDATA,0);break;
    case ScrollSet:si->content=int(w);si->page=LOWORD(l);si->pos=HIWORD(l);InvalidateRect(h,nullptr,FALSE);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:case WM_PRINTCLIENT:{
        paintWindow(h,m==WM_PRINTCLIENT?reinterpret_cast<HDC>(w):nullptr,[&](HDC dc){
            RECT t=thumbRect(h,*si);RECT tr{t.left+px(2),t.top,t.right-px(2),t.bottom};
            Gfx g(dc);Rgb c=si->dragging||si->hot?pal().dim:pal().rule;g.round(tr,(width(tr))/2,&c,nullptr);});
        return 0;}
    case WM_MOUSEMOVE:{
        if(!si->hot){si->hot=true;TRACKMOUSEEVENT tm{sizeof(tm),TME_LEAVE,h,0};TrackMouseEvent(&tm);InvalidateRect(h,nullptr,FALSE);}
        if(si->dragging){RECT rc;GetClientRect(h,&rc);RECT t=thumbRect(h,*si);int track=height(rc)-height(t);int y=GET_Y_LPARAM(l)-si->grab;
            int range=std::max(1,si->content-si->page);int pos=track>0?int(double(std::clamp(y,0,track))*range/track):0;
            if(pos!=si->pos){si->pos=pos;SendMessageW(GetParent(h),ScrollMoved,WPARAM(pos),0);InvalidateRect(h,nullptr,FALSE);}}
        return 0;}
    case WM_MOUSELEAVE:si->hot=false;InvalidateRect(h,nullptr,FALSE);return 0;
    case WM_LBUTTONDOWN:{
        RECT t=thumbRect(h,*si);int y=GET_Y_LPARAM(l);
        if(y>=t.top&&y<t.bottom){si->dragging=true;si->grab=y-t.top;SetCapture(h);}
        else{int pos=std::clamp(si->pos+(y<t.top?-1:1)*std::max(si->page-px(40),px(40)),0,std::max(0,si->content-si->page));si->pos=pos;SendMessageW(GetParent(h),ScrollMoved,WPARAM(pos),0);}
        InvalidateRect(h,nullptr,FALSE);return 0;}
    case WM_LBUTTONUP:if(si->dragging){si->dragging=false;ReleaseCapture();InvalidateRect(h,nullptr,FALSE);}return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
// The foot strip's backdrop: the window colour with a hairline along its top (it covers whatever a scrolled page puts there).
inline LRESULT CALLBACK ruleProc(HWND h,UINT m,WPARAM w,LPARAM l) {
    if(m==WM_ERASEBKGND)return 1;
    if(m==WM_PAINT||m==WM_PRINTCLIENT) {
        PAINTSTRUCT ps;HDC dc=m==WM_PRINTCLIENT?reinterpret_cast<HDC>(w):BeginPaint(h,&ps);
        RECT rc;GetClientRect(h,&rc);fill(dc,rc,pal().bg);
        RECT rule{rc.left+px(theme::sizes.margin),rc.top,rc.right-px(theme::sizes.margin),rc.top+std::max(1,px(1))};fill(dc,rule,pal().rule);
        if(m==WM_PAINT){EndPaint(h,&ps);}
        return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
inline void registerClasses(HINSTANCE instance) {
    WNDCLASSW rule{};rule.hInstance=instance;rule.lpszClassName=L"OpenStrandRule";rule.lpfnWndProc=ruleProc;RegisterClassW(&rule);
    WNDCLASSW band{};band.hInstance=instance;band.lpszClassName=L"OpenStrandBand";band.lpfnWndProc=bandProc;band.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&band);
    WNDCLASSW bar{};bar.hInstance=instance;bar.lpszClassName=L"OpenStrandScroll";bar.lpfnWndProc=scrollProc;bar.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&bar);
}

// ---- A window that holds themed controls (the launcher and its pop-ups): background, frames, controls' colours.
// Returns true when the message was handled (result in `out`).
inline bool handle(HWND,UINT msg,WPARAM wp,LPARAM lp,LRESULT& out) {
    switch(msg) {
    case WM_ERASEBKGND:out=1;return true;   // paintWindow paints the background together with what lies on it
    case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:case WM_CTLCOLORBTN:
        out=reinterpret_cast<LRESULT>(ctlColor(msg==WM_CTLCOLORBTN?WM_CTLCOLORSTATIC:msg,reinterpret_cast<HDC>(wp),reinterpret_cast<HWND>(lp)));return true;
    case WM_MEASUREITEM:measureItem(reinterpret_cast<MEASUREITEMSTRUCT*>(lp));out=TRUE;return true;
    case WM_DRAWITEM:drawItem(reinterpret_cast<DRAWITEMSTRUCT*>(lp));out=TRUE;return true;
    case WM_NOTIFY:{
        auto* nm=reinterpret_cast<NMHDR*>(lp);
        if(nm->code==NM_CUSTOMDRAW&&className(nm->hwndFrom)==L"Button"){out=drawButton(reinterpret_cast<NMCUSTOMDRAW*>(lp));return true;}
        return false;}
    }
    return false;
}

}
