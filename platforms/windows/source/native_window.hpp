#pragma once
// The one game window (window_win32.cpp). or2_windows_main (main.cpp) runs
// on the thread that owns it.
#include <functional>
#include <string>
#ifdef OR2_WINDOWS_VULKAN
#include "render/vulkan/vk_context.hpp"
#endif
namespace outrun::windows_runtime {
struct NativeWindow {
    void* hwnd{};                // HWND
    unsigned width{},height{};   // client area in pixels (the swap chain follows it)
};
NativeWindow& native_window();
// Dispatches the pending window events; false once the window was closed.
bool pump_window_events();
// Alt+Enter / F11: borderless full screen on the window's monitor, or back.
void set_fullscreen(bool on);
bool window_fullscreen();
// True while the game window has the keyboard focus (keyboard and gamepad
// input are ignored in the background).
bool window_active();
// The executable's folder: the Steam game folder it is copied into.
std::string launch_folder();
// The refresh rate of the window's monitor (the PC never changes the mode).
unsigned select_refresh_rate(unsigned hz);
// The desktop's own refresh of the window's monitor (FRAME RATE's SCREEN), whatever the
// full-screen switch below put it at.
unsigned desktop_refresh_rate();
// Full-screen refresh switch (options.ini refresh_switch=0 turns it off): while full screen and in
// front, a rate the desktop's refresh is not a multiple of puts the monitor at a refresh that is
// (120 fps on a 180 Hz desktop: 120 Hz); the desktop mode returns in a window, in the background
// and on exit. `changed` runs after a switch made by the window (full screen, focus).
void set_refresh_switch(bool on);
void set_refresh_rate_for(unsigned fps);
void on_refresh_changed(std::function<void()> changed);
void restore_desktop_refresh();
// Width / height of the primary monitor (16/9 when unknown).
float monitor_aspect();
// A command-line argument (UTF-16) as UTF-8.
std::string utf8_argument(const wchar_t* w);
#ifdef OR2_WINDOWS_VULKAN
// The window as the shared Vulkan back end takes it (Win32 surface).
render::vulkan::Context::Window vulkan_window();
#endif
}
int or2_windows_main(int argc,char** argv);
