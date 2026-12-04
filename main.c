#include "app_window.h"

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmdLine, int nCmdShow) {
    AppWindow* app;
    int ret;

    (void)hPrev;
    (void)lpCmdLine;

    if (!hInst) {
        return 1;
    }

    app = AppWindow_Create(hInst);
    if (!app || !app->Run || !app->Destroy) {
        if (app && app->Destroy) {
            app->Destroy(app);
        }
        return 1;
    }

    ret = app->Run(app, nCmdShow);
    app->Destroy(app);
    return ret;
}