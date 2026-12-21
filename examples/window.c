#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include "cifcore.h"

void init_scene(void);
int draw_scene(CIF_Device *device);

static void report(const char *message)
{
    fprintf(stderr, "%s\n", message);
}

static LRESULT CALLBACK events(HWND window, UINT msg, WPARAM key, LPARAM data)
{
    if (msg == WM_CLOSE || (msg == WM_KEYDOWN && key == VK_ESCAPE)) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(window, msg, key, data);
}

int main(void)
{
    WNDCLASSA wc = {0};
    HWND window;
    CIF_Device *device;
    MSG msg;
    int result = 0;
    wc.lpfnWndProc = events;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "CIFCoreExample";
    if (!RegisterClassA(&wc)) return 1;
    window = CreateWindowA(wc.lpszClassName, "CIFCore", WS_POPUP | WS_VISIBLE,
                           0, 0, 400, 300, NULL, NULL, wc.hInstance, NULL);
    if (!window) return 1;
    init_scene();
    device = CIF_Open(window, 400, 300, report);
    if (!device) result = 1;
    while (device) {
        if (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) break;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        } else if (GetForegroundWindow() != window) {
            WaitMessage();
        } else if (!draw_scene(device)) {
            result = 1;
            break;
        }
    }
    if (device) CIF_Close(device);
    DestroyWindow(window);
    return result;
}
