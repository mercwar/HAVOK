#ifndef STARMAP_3D_H
#define STARMAP_3D_H

#include <windows.h>

#define SM3D_MAX_NODES 128

enum {
    SM3D_KIND_CORE = 0,
    SM3D_KIND_LOBBY,
    SM3D_KIND_USER,
    SM3D_KIND_FILE
};


enum {
    SM3D_FILTER_ALL = 0,
    SM3D_FILTER_LOBBIES,
    SM3D_FILTER_USERS,
    SM3D_FILTER_FILES,
    SM3D_FILTER_ACTIVE
};
typedef struct StarNode3D {
    int      kind;
    int      index;
    float    x;
    float    y;
    float    z;
    float    radius;
    int      selected;
    int      matched;
    COLORREF color;
    char     label[64];
    char     sublabel[64];
    char     payload[256];

    /* Projected 2D screen coordinates (computed per frame) */
    int      sx;
    int      sy;
    int      sr;
    float    depth;
    int      visible;
} StarNode3D;

typedef struct StarMap3D StarMap3D;

struct StarMap3D {
    RECT viewport;

    /* EVE-style spherical orbit camera */
    float yaw;
    float pitch;
    float distance;
    float pan_x;
    float pan_y;

    /* Dimmer, Filter & Search state */
    float brightness;    /* 0.15f (dim) to 1.0f (full bright) */
    int   filter_mode;   /* SM3D_FILTER_* */
    char  search_query[64];

    /* Mouse drag tracking */
    int   drag_mode;     /* 0 = none, 1 = orbit (LMB), 2 = pan (RMB) */
    int   down_x;
    int   down_y;
    int   last_x;
    int   last_y;
    int   moved_px;

    int   hover_idx;

    StarNode3D nodes[SM3D_MAX_NODES];
    int        node_count;

    void (*Clear)(StarMap3D* self);
    int  (*AddNode)(StarMap3D* self, int kind, int index, float x, float y, float z,
                    float radius, COLORREF color, int selected,
                    const char* label, const char* sublabel, const char* payload);
    void (*Render)(StarMap3D* self, HDC hdc);
    void (*OnMouseDown)(StarMap3D* self, int button, int mx, int my);
    void (*OnMouseMove)(StarMap3D* self, int mx, int my);
    int  (*OnMouseUp)(StarMap3D* self, int button, int mx, int my, StarNode3D* clicked_out);
    void (*OnMouseWheel)(StarMap3D* self, int delta);
    void (*SetBrightness)(StarMap3D* self, float brightness);
    void (*SetFilter)(StarMap3D* self, int filter_mode);
    void (*SetSearch)(StarMap3D* self, const char* query);
    void (*ResetCamera)(StarMap3D* self);
    void (*Destroy)(StarMap3D* self);
};

StarMap3D* StarMap3D_Create(int left, int top, int right, int bottom);

#endif /* STARMAP_3D_H */