#include "keyplace.h"
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::keyplace {
Board here(){
#ifdef _WIN32
    const HKL l=GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(),nullptr));
    return Board([l](unsigned scan){return unsigned(MapVirtualKeyExW(scan,MAPVK_VSC_TO_VK,l));},[l](unsigned vk){return unsigned(MapVirtualKeyExW(vk,MAPVK_VK_TO_CHAR,l))&0xffffu;});
#else
    return {};
#endif
}
}
