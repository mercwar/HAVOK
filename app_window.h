#ifndef APP_WINDOW_H
#define APP_WINDOW_H

#include <windows.h>
#include "starmap_node.h"

typedef struct AppWindow AppWindow;

struct AppWindow {
    HWND         hwnd;
    StarMapNode* node;

    int  (*Run)(AppWindow* self, int nCmdShow);
    void (*Destroy)(AppWindow* self);
};

AppWindow* AppWindow_Create(HINSTANCE hInst);

#endif /* APP_WINDOW_H */