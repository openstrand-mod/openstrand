# Dear ImGui

[Dear ImGui](https://github.com/ocornut/imgui) v1.92.9b (MIT, LICENSE.txt), the core and its DirectX 12 renderer, for the
Strandbox overlay (`mod/overlay.h`). For contributors. Built as one unit by `mod/overlay_imgui.cpp`. One change: the root
signature's flags in `imgui_impl_dx12.cpp` are cast to their type, which MinGW's headers ask for.
