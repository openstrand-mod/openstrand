# Dear ImGui

[Dear ImGui](https://github.com/ocornut/imgui) v1.92.9b (MIT, LICENSE.txt). For contributors.

- The core and its DirectX 12 renderer, for the overlay in the game (`mod/overlay.h`). Built as one unit by
  `mod/overlay_imgui.cpp`. One change: the root signature's flags in `imgui_impl_dx12.cpp` are cast to their type, which
  MinGW's headers ask for.
- The core with its Win32 and DirectX 11 parts, unchanged, for the launcher's window (`launcher/face_win.h`). Built as one
  unit by `launcher/face_imgui.cpp`.
