#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "starmap_3d.h"

#define SM3D_FOV_SCALE 520.0f
#define SM3D_MIN_DIST  140.0f
#define SM3D_MAX_DIST  1200.0f

static COLORREF dim_color(COLORREF col, float scale) {
    int r = (int)((float)GetRValue(col) * scale);
    int g = (int)((float)GetGValue(col) * scale);
    int b = (int)((float)GetBValue(col) * scale);
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return RGB(r, g, b);
}

static int node_matches_filter_and_search(const StarMap3D* self, const StarNode3D* n) {
    if (!self || !n) {
        return 0;
    }

    if (n->kind != SM3D_KIND_CORE) {
        if (self->filter_mode == SM3D_FILTER_LOBBIES && n->kind != SM3D_KIND_LOBBY) {
            return 0;
        }
        if (self->filter_mode == SM3D_FILTER_USERS && n->kind != SM3D_KIND_USER) {
            return 0;
        }
        if (self->filter_mode == SM3D_FILTER_FILES && n->kind != SM3D_KIND_FILE) {
            return 0;
        }
    }

    if (self->search_query[0] != '\0') {
        char q_low[64];
        char lbl_low[64];
        char sub_low[64];
        size_t i;

        snprintf(q_low, sizeof(q_low), "%s", self->search_query);
        snprintf(lbl_low, sizeof(lbl_low), "%s", n->label);
        snprintf(sub_low, sizeof(sub_low), "%s", n->sublabel);

        for (i = 0; q_low[i]; ++i) {
            if (q_low[i] >= 'A' && q_low[i] <= 'Z') q_low[i] = (char)(q_low[i] + ('a' - 'A'));
        }
        for (i = 0; lbl_low[i]; ++i) {
            if (lbl_low[i] >= 'A' && lbl_low[i] <= 'Z') lbl_low[i] = (char)(lbl_low[i] + ('a' - 'A'));
        }
        for (i = 0; sub_low[i]; ++i) {
            if (sub_low[i] >= 'A' && sub_low[i] <= 'Z') sub_low[i] = (char)(sub_low[i] + ('a' - 'A'));
        }

        if (strstr(lbl_low, q_low) == NULL && strstr(sub_low, q_low) == NULL) {
            return 0;
        }
    }

    return 1;
}

static void project_nodes(StarMap3D* self) {
    int vw = self->viewport.right - self->viewport.left;
    int vh = self->viewport.bottom - self->viewport.top;
    float cx = (float)self->viewport.left + ((float)vw * 0.5f) + self->pan_x;
    float cy = (float)self->viewport.top + ((float)vh * 0.5f) + self->pan_y;

    float cyaw = cosf(self->yaw);
    float syaw = sinf(self->yaw);
    float cpitch = cosf(self->pitch);
    float spitch = sinf(self->pitch);

    int i;
    for (i = 0; i < self->node_count; ++i) {
        StarNode3D* n = &self->nodes[i];
        float x1 = (n->x * cyaw) - (n->z * syaw);
        float z1 = (n->x * syaw) + (n->z * cyaw);
        float y2 = (n->y * cpitch) - (z1 * spitch);
        float z2 = (n->y * spitch) + (z1 * cpitch) + self->distance;

        n->matched = node_matches_filter_and_search(self, n);
        n->depth = z2;

        if (z2 > 25.0f) {
            float scale = SM3D_FOV_SCALE / z2;
            int r_px = (int)(n->radius * scale);
            if (r_px < 4) r_px = 4;
            if (r_px > 36) r_px = 36;

            n->sx = (int)(cx + (x1 * scale));
            n->sy = (int)(cy - (y2 * scale));
            n->sr = r_px;
            n->visible = 1;
        } else {
            n->visible = 0;
        }
    }
}

static int find_hit_node(const StarMap3D* self, int mx, int my) {
    int best_idx = -1;
    float best_depth = 1e9f;
    int i;

    for (i = 0; i < self->node_count; ++i) {
        const StarNode3D* n = &self->nodes[i];
        int dx;
        int dy;
        int hit_r;

        if (!n->visible || !n->matched) {
            continue;
        }
        dx = mx - n->sx;
        dy = my - n->sy;
        hit_r = n->sr + 5;
        if ((dx * dx) + (dy * dy) <= (hit_r * hit_r) && n->depth < best_depth) {
            best_depth = n->depth;
            best_idx = i;
        }
    }

    return best_idx;
}

static void sm3d_clear_impl(StarMap3D* self) {
    if (!self) {
        return;
    }
    self->node_count = 0;
    self->hover_idx = -1;
}

static int sm3d_add_node_impl(StarMap3D* self, int kind, int index,
                              float x, float y, float z, float radius,
                              COLORREF color, int selected,
                              const char* label, const char* sublabel,
                              const char* payload) {
    StarNode3D* n;
    if (!self || self->node_count >= SM3D_MAX_NODES) {
        return -1;
    }

    n = &self->nodes[self->node_count];
    memset(n, 0, sizeof(*n));
    n->kind = kind;
    n->index = index;
    n->x = x;
    n->y = y;
    n->z = z;
    n->radius = radius;
    n->selected = selected ? 1 : 0;
    n->matched = 1;
    n->color = color;

    if (label) {
        snprintf(n->label, sizeof(n->label), "%s", label);
    }
    if (sublabel) {
        snprintf(n->sublabel, sizeof(n->sublabel), "%s", sublabel);
    }
    if (payload) {
        snprintf(n->payload, sizeof(n->payload), "%s", payload);
    }

    return self->node_count++;
}

static void project_point_3d(const StarMap3D* self,
                             float x, float y, float z,
                             float cx, float cy,
                             float cyaw, float syaw,
                             float cpitch, float spitch,
                             int* out_x, int* out_y, int* out_ok) {
    float x1 = (x * cyaw) - (z * syaw);
    float z1 = (x * syaw) + (z * cyaw);
    float y2 = (y * cpitch) - (z1 * spitch);
    float z2 = (y * spitch) + (z1 * cpitch) + self->distance;

    if (z2 <= 25.0f) {
        *out_ok = 0;
        return;
    }

    *out_x = (int)(cx + (x1 * (SM3D_FOV_SCALE / z2)));
    *out_y = (int)(cy - (y2 * (SM3D_FOV_SCALE / z2)));
    *out_ok = 1;
}

static void draw_logical_grid_3d(const StarMap3D* self, HDC hdc,
                                 float cx, float cy,
                                 float cyaw, float syaw,
                                 float cpitch, float spitch) {
    const float extent = 240.0f;
    const float step = 60.0f;
    const float plane_y = -55.0f;
    HPEN hGridPen = CreatePen(PS_SOLID, 1, dim_color(RGB(20, 36, 62), self->brightness));
    HPEN hAxisPen = CreatePen(PS_SOLID, 1, dim_color(RGB(34, 68, 108), self->brightness));
    HGDIOBJ hOldPen = SelectObject(hdc, hGridPen);
    float coord;

    for (coord = -extent; coord <= extent + 0.1f; coord += step) {
        int x0, y0, ok0, x1, y1, ok1;
        int is_axis = (fabsf(coord) < 0.1f);
        SelectObject(hdc, is_axis ? hAxisPen : hGridPen);

        /* Grid lines along Z */
        project_point_3d(self, coord, plane_y, -extent, cx, cy, cyaw, syaw, cpitch, spitch, &x0, &y0, &ok0);
        project_point_3d(self, coord, plane_y,  extent, cx, cy, cyaw, syaw, cpitch, spitch, &x1, &y1, &ok1);
        if (ok0 && ok1) {
            MoveToEx(hdc, x0 - self->viewport.left, y0 - self->viewport.top, NULL);
            LineTo(hdc, x1 - self->viewport.left, y1 - self->viewport.top);
        }

        /* Grid lines along X */
        project_point_3d(self, -extent, plane_y, coord, cx, cy, cyaw, syaw, cpitch, spitch, &x0, &y0, &ok0);
        project_point_3d(self,  extent, plane_y, coord, cx, cy, cyaw, syaw, cpitch, spitch, &x1, &y1, &ok1);
        if (ok0 && ok1) {
            MoveToEx(hdc, x0 - self->viewport.left, y0 - self->viewport.top, NULL);
            LineTo(hdc, x1 - self->viewport.left, y1 - self->viewport.top);
        }
    }

    SelectObject(hdc, hOldPen);
    DeleteObject(hGridPen);
    DeleteObject(hAxisPen);
}

static int node_smart_visible(const StarMap3D* self, const StarNode3D* n) {
    if (!self || !n) {
        return 0;
    }

    if (self->filter_mode == SM3D_FILTER_LOBBIES &&
        n->kind != SM3D_KIND_LOBBY && n->kind != SM3D_KIND_CORE) {
        return 0;
    }
    if (self->filter_mode == SM3D_FILTER_USERS &&
        n->kind != SM3D_KIND_USER && n->kind != SM3D_KIND_CORE) {
        return 0;
    }
    if (self->filter_mode == SM3D_FILTER_FILES &&
        n->kind != SM3D_KIND_FILE && n->kind != SM3D_KIND_USER) {
        return 0;
    }
    if (self->filter_mode == SM3D_FILTER_ACTIVE &&
        !n->selected && n->kind != SM3D_KIND_CORE) {
        return 0;
    }

    if (self->search_query[0] != '\0') {
        char q_low[64];
        char lbl_low[64];
        char sub_low[64];
        size_t i;

        snprintf(q_low, sizeof(q_low), "%s", self->search_query);
        snprintf(lbl_low, sizeof(lbl_low), "%s", n->label);
        snprintf(sub_low, sizeof(sub_low), "%s", n->sublabel);

        for (i = 0; q_low[i]; ++i) {
            if (q_low[i] >= 'A' && q_low[i] <= 'Z') q_low[i] = (char)(q_low[i] + ('a' - 'A'));
        }
        for (i = 0; lbl_low[i]; ++i) {
            if (lbl_low[i] >= 'A' && lbl_low[i] <= 'Z') lbl_low[i] = (char)(lbl_low[i] + ('a' - 'A'));
        }
        for (i = 0; sub_low[i]; ++i) {
            if (sub_low[i] >= 'A' && sub_low[i] <= 'Z') sub_low[i] = (char)(sub_low[i] + ('a' - 'A'));
        }

        if (strstr(lbl_low, q_low) == NULL && strstr(sub_low, q_low) == NULL) {
            return 0;
        }
    }

    return 1;
}

static void draw_logical_links_3d(const StarMap3D* self, HDC hdc,
                                  float cx, float cy,
                                  float cyaw, float syaw,
                                  float cpitch, float spitch) {
    HPEN hCorePen = CreatePen(PS_SOLID, 1, dim_color(RGB(36, 78, 126), self->brightness));
    HPEN hFilePen = CreatePen(PS_DOT, 1, dim_color(RGB(145, 118, 42), self->brightness));
    HGDIOBJ hOldPen = SelectObject(hdc, hCorePen);
    int core_idx = -1;
    int i;

    for (i = 0; i < self->node_count; ++i) {
        if (self->nodes[i].kind == SM3D_KIND_CORE) {
            core_idx = i;
            break;
        }
    }

    for (i = 0; i < self->node_count; ++i) {
        const StarNode3D* a = &self->nodes[i];
        int ax, ay, aok;

        if (!a->visible || !a->matched || !node_smart_visible(self, a)) {
            continue;
        }
        project_point_3d(self, a->x, a->y, a->z, cx, cy, cyaw, syaw, cpitch, spitch, &ax, &ay, &aok);
        if (!aok) {
            continue;
        }
        ax -= self->viewport.left;
        ay -= self->viewport.top;

        if (core_idx >= 0 && i != core_idx &&
            (a->kind == SM3D_KIND_LOBBY || a->kind == SM3D_KIND_USER)) {
            const StarNode3D* core = &self->nodes[core_idx];
            int bx, by, bok;
            if (core->visible && core->matched && node_smart_visible(self, core)) {
                project_point_3d(
                    self, core->x, core->y, core->z,
                    cx, cy, cyaw, syaw, cpitch, spitch, &bx, &by, &bok
                );
                if (bok) {
                    bx -= self->viewport.left;
                    by -= self->viewport.top;
                    SelectObject(hdc, hCorePen);
                    MoveToEx(hdc, bx, by, NULL);
                    LineTo(hdc, ax, ay);
                }
            }
        }

        if (a->kind == SM3D_KIND_FILE && a->sublabel[0] != '\0') {
            int j;
            for (j = 0; j < self->node_count; ++j) {
                const StarNode3D* u = &self->nodes[j];
                int ux, uy, uok;
                if (u->kind == SM3D_KIND_USER && u->visible && u->matched &&
                    node_smart_visible(self, u) && _stricmp(u->label, a->sublabel) == 0) {
                    project_point_3d(
                        self, u->x, u->y, u->z,
                        cx, cy, cyaw, syaw, cpitch, spitch, &ux, &uy, &uok
                    );
                    if (uok) {
                        ux -= self->viewport.left;
                        uy -= self->viewport.top;
                        SelectObject(hdc, hFilePen);
                        MoveToEx(hdc, ux, uy, NULL);
                        LineTo(hdc, ax, ay);
                    }
                    break;
                }
            }
        }
    }

    SelectObject(hdc, hOldPen);
    DeleteObject(hCorePen);
    DeleteObject(hFilePen);
}

static void draw_node_reticle_brackets(HDC hdc, int lx, int ly, int r, COLORREF col) {
    int pad = r + 5;
    int arm = (r < 10) ? 4 : 6;
    HPEN hPen = CreatePen(PS_SOLID, 1, col);
    HGDIOBJ hOld = SelectObject(hdc, hPen);

    /* Top-left */
    MoveToEx(hdc, lx - pad, ly - pad + arm, NULL);
    LineTo(hdc, lx - pad, ly - pad);
    LineTo(hdc, lx - pad + arm, ly - pad);

    /* Top-right */
    MoveToEx(hdc, lx + pad - arm, ly - pad, NULL);
    LineTo(hdc, lx + pad, ly - pad);
    LineTo(hdc, lx + pad, ly - pad + arm);

    /* Bottom-left */
    MoveToEx(hdc, lx - pad, ly + pad - arm, NULL);
    LineTo(hdc, lx - pad, ly + pad);
    LineTo(hdc, lx - pad + arm, ly + pad);

    /* Bottom-right */
    MoveToEx(hdc, lx + pad - arm, ly + pad, NULL);
    LineTo(hdc, lx + pad, ly + pad);
    LineTo(hdc, lx + pad, ly + pad - arm);

    SelectObject(hdc, hOld);
    DeleteObject(hPen);
}

static void draw_modern_node_3d(const StarMap3D* self, HDC hdc,
                                const StarNode3D* n, int is_hover,
                                int lx, int ly, float shade) {
    int r = n->sr;
    int active = (n->selected || is_hover) ? 1 : 0;

    COLORREF baseCol   = dim_color(n->color, shade);
    COLORREF darkRim   = dim_color(n->color, shade * 0.35f);
    COLORREF brightLit = dim_color(RGB(190, 235, 255), shade);
    COLORREF specCore  = dim_color(RGB(255, 255, 255), shade);
    COLORREF ringCol   = active
        ? dim_color(RGB(110, 235, 255), self->brightness)
        : dim_color(n->color, shade * 0.55f);

    HBRUSH hOldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    HPEN   hOldPen   = (HPEN)SelectObject(hdc, GetStockObject(NULL_PEN));

    /* 1. Soft atmospheric aura / halo ring */
    {
        int gr = r + (active ? 7 : 4);
        HPEN hGlow = CreatePen(PS_SOLID, 1, ringCol);
        SelectObject(hdc, hGlow);
        SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Ellipse(hdc, lx - gr, ly - gr, lx + gr, ly + gr);
        SelectObject(hdc, hOldPen);
        DeleteObject(hGlow);
    }

    /* 2. Dark shadow base sphere */
    {
        HBRUSH hDark = CreateSolidBrush(darkRim);
        SelectObject(hdc, hDark);
        SelectObject(hdc, GetStockObject(NULL_PEN));
        Ellipse(hdc, lx - r, ly - r, lx + r, ly + r);
        SelectObject(hdc, hOldBrush);
        DeleteObject(hDark);
    }

    /* 3. Main body sphere shifted slightly toward upper-left light source */
    if (r >= 3) {
        int mr = (int)((float)r * 0.84f);
        int mx = lx - (int)((float)r * 0.10f);
        int my = ly - (int)((float)r * 0.10f);
        HBRUSH hMid = CreateSolidBrush(baseCol);
        SelectObject(hdc, hMid);
        SelectObject(hdc, GetStockObject(NULL_PEN));
        Ellipse(hdc, mx - mr, my - mr, mx + mr, my + mr);
        SelectObject(hdc, hOldBrush);
        DeleteObject(hMid);
    }

    /* 4. Lit hemisphere highlight */
    if (r >= 5) {
        int hr = (int)((float)r * 0.48f);
        int hx = lx - (int)((float)r * 0.28f);
        int hy = ly - (int)((float)r * 0.28f);
        HBRUSH hHi = CreateSolidBrush(brightLit);
        SelectObject(hdc, hHi);
        SelectObject(hdc, GetStockObject(NULL_PEN));
        Ellipse(hdc, hx - hr, hy - hr, hx + hr, hy + hr);
        SelectObject(hdc, hOldBrush);
        DeleteObject(hHi);
    }

    /* 5. Crisp pin-point specular glints */
    if (r >= 6) {
        int sr1 = (r >= 12) ? 2 : 1;
        int sx1 = lx - (int)((float)r * 0.36f);
        int sy1 = ly - (int)((float)r * 0.36f);
        HBRUSH hSpec = CreateSolidBrush(specCore);
        SelectObject(hdc, hSpec);
        SelectObject(hdc, GetStockObject(NULL_PEN));
        Ellipse(hdc, sx1 - sr1, sy1 - sr1, sx1 + sr1, sy1 + sr1);

        if (n->kind == SM3D_KIND_CORE || n->kind == SM3D_KIND_LOBBY || active) {
            int sx2 = lx + (int)((float)r * 0.25f);
            int sy2 = ly + (int)((float)r * 0.25f);
            Ellipse(hdc, sx2 - 1, sy2 - 1, sx2 + 1, sy2 + 1);
        }
        SelectObject(hdc, hOldBrush);
        DeleteObject(hSpec);
    }

    /* 6. Crisp tactical rim stroke */
    {
        COLORREF edgeCol = active
            ? dim_color(RGB(255, 255, 255), self->brightness)
            : dim_color(RGB(140, 205, 255), shade * 0.85f);
        HPEN hEdge = CreatePen(PS_SOLID, active ? 2 : 1, edgeCol);
        SelectObject(hdc, hEdge);
        SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Ellipse(hdc, lx - r, ly - r, lx + r, ly + r);
        SelectObject(hdc, hOldPen);
        DeleteObject(hEdge);
    }

    /* 7. Corner reticle brackets when hovered or selected */
    if (active) {
        draw_node_reticle_brackets(
            hdc, lx, ly, r, dim_color(RGB(120, 235, 255), self->brightness)
        );
    }

    SelectObject(hdc, hOldBrush);
    SelectObject(hdc, hOldPen);
}

static void draw_node_callout_badge(const StarMap3D* self, HDC hdc,
                                   const StarNode3D* n, int is_hover,
                                   int lx, int ly, float shade) {
    SIZE sz = { 0, 0 };
    int len;
    int tx;
    int ty;
    int active = (n->selected || is_hover) ? 1 : 0;

    if (!n->matched || n->label[0] == '\0') {
        return;
    }

    /* Keep dense file clutter clean unless searched, filtered to Files, or hovered/selected */
    if (n->kind == SM3D_KIND_FILE && !active &&
        self->filter_mode != SM3D_FILTER_FILES && self->search_query[0] == '\0') {
        return;
    }

    len = (int)strlen(n->label);
    GetTextExtentPoint32A(hdc, n->label, len, &sz);

    tx = lx + n->sr + 9;
    ty = ly - (sz.cy / 2);

    {
        RECT tagRc;
        HBRUSH hBox = CreateSolidBrush(dim_color(RGB(12, 20, 36), self->brightness));
        HPEN hBorder = CreatePen(
            PS_SOLID, 1,
            active
                ? dim_color(RGB(95, 220, 255), self->brightness)
                : dim_color(RGB(34, 58, 92), shade)
        );
        HGDIOBJ hOldB = SelectObject(hdc, hBox);
        HGDIOBJ hOldP = SelectObject(hdc, hBorder);

        tagRc.left   = tx - 4;
        tagRc.top    = ty - 2;
        tagRc.right  = tx + sz.cx + 5;
        tagRc.bottom = ty + sz.cy + 2;

        /* Leader tick from node edge to label pill */
        MoveToEx(hdc, lx + n->sr + 2, ly, NULL);
        LineTo(hdc, tagRc.left, ly);

        Rectangle(hdc, tagRc.left, tagRc.top, tagRc.right, tagRc.bottom);

        SetTextColor(
            hdc,
            active
                ? dim_color(RGB(255, 255, 255), self->brightness)
                : dim_color(RGB(215, 235, 255), shade)
        );
        TextOutA(hdc, tx, ty, n->label, len);

        SelectObject(hdc, hOldP);
        SelectObject(hdc, hOldB);
        DeleteObject(hBorder);
        DeleteObject(hBox);
    }
}

static void sm3d_render_impl(StarMap3D* self, HDC hdc) {
    int vw;
    int vh;
    HDC hMemDc;
    HBITMAP hBmp;
    HBITMAP hOldBmp;
    RECT localRc;
    HBRUSH hBgBrush;
    HPEN hGridPen;
    HGDIOBJ hOldPen;
    HGDIOBJ hOldBrush;
    HGDIOBJ hOldFont;
    int i;
    int order[SM3D_MAX_NODES];
    float cx;
    float cy;
    float cyaw;
    float syaw;
    float cpitch;
    float spitch;

    if (!self || !hdc) {
        return;
    }

    vw = self->viewport.right - self->viewport.left;
    vh = self->viewport.bottom - self->viewport.top;
    if (vw <= 0 || vh <= 0) {
        return;
    }

    hMemDc = CreateCompatibleDC(hdc);
    hBmp = CreateCompatibleBitmap(hdc, vw, vh);
    if (!hMemDc || !hBmp) {
        if (hBmp) DeleteObject(hBmp);
        if (hMemDc) DeleteDC(hMemDc);
        return;
    }
    hOldBmp = (HBITMAP)SelectObject(hMemDc, hBmp);

    localRc.left = 0;
    localRc.top = 0;
    localRc.right = vw;
    localRc.bottom = vh;

    hBgBrush = CreateSolidBrush(dim_color(RGB(8, 12, 22), self->brightness));
    FillRect(hMemDc, &localRc, hBgBrush);
    DeleteObject(hBgBrush);

    cx = (float)self->viewport.left + ((float)vw * 0.5f) + self->pan_x;
    cy = (float)self->viewport.top  + ((float)vh * 0.5f) + self->pan_y;
    cyaw = cosf(self->yaw);
    syaw = sinf(self->yaw);
    cpitch = cosf(self->pitch);
    spitch = sinf(self->pitch);

    draw_logical_grid_3d(self, hMemDc, cx, cy, cyaw, syaw, cpitch, spitch);

    project_nodes(self);
    draw_logical_links_3d(self, hMemDc, cx, cy, cyaw, syaw, cpitch, spitch);

    for (i = 0; i < self->node_count; ++i) {
        order[i] = i;
    }
    for (i = 0; i < self->node_count; ++i) {
        int j;
        for (j = i + 1; j < self->node_count; ++j) {
            if (self->nodes[order[i]].depth < self->nodes[order[j]].depth) {
                int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }

    hOldFont = SelectObject(hMemDc, GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(hMemDc, TRANSPARENT);

    for (i = 0; i < self->node_count; ++i) {
        const StarNode3D* n = &self->nodes[order[i]];
        float shade;
        int lx;
        int ly;

        if (!n->visible || !node_smart_visible(self, n)) {
            continue;
        }

        lx = n->sx - self->viewport.left;
        ly = n->sy - self->viewport.top;
        shade = self->brightness * (n->matched ? 1.0f : 0.28f);

        draw_modern_node_3d(self, hMemDc, n, (order[i] == self->hover_idx), lx, ly, shade);
        draw_node_callout_badge(self, hMemDc, n, (order[i] == self->hover_idx), lx, ly, shade);
    }

    hGridPen = CreatePen(PS_SOLID, 1, dim_color(RGB(38, 62, 98), self->brightness));
    hOldPen = SelectObject(hMemDc, hGridPen);
    hOldBrush = SelectObject(hMemDc, GetStockObject(NULL_BRUSH));
    Rectangle(hMemDc, 0, 0, vw, vh);
    SelectObject(hMemDc, hOldPen);
    SelectObject(hMemDc, hOldBrush);
    DeleteObject(hGridPen);

    SelectObject(hMemDc, hOldFont);

    BitBlt(
        hdc,
        self->viewport.left,
        self->viewport.top,
        vw,
        vh,
        hMemDc,
        0,
        0,
        SRCCOPY
    );

    SelectObject(hMemDc, hOldBmp);
    DeleteObject(hBmp);
    DeleteDC(hMemDc);
}

static void sm3d_mouse_down_impl(StarMap3D* self, int button, int mx, int my) {
    if (!self) {
        return;
    }
    self->drag_mode = button;
    self->down_x = mx;
    self->down_y = my;
    self->last_x = mx;
    self->last_y = my;
    self->moved_px = 0;
}

static void sm3d_mouse_move_impl(StarMap3D* self, int mx, int my) {
    int dx;
    int dy;

    if (!self) {
        return;
    }

    dx = mx - self->last_x;
    dy = my - self->last_y;
    self->moved_px += abs(dx) + abs(dy);

    if (self->drag_mode == 1) {
        self->yaw += (float)dx * 0.008f;
        self->pitch += (float)dy * 0.008f;
        if (self->pitch > 1.45f) self->pitch = 1.45f;
        if (self->pitch < -1.45f) self->pitch = -1.45f;
    } else if (self->drag_mode == 2) {
        self->pan_x += (float)dx;
        self->pan_y += (float)dy;
    }

    self->last_x = mx;
    self->last_y = my;
    self->hover_idx = find_hit_node(self, mx, my);
}

static int sm3d_mouse_up_impl(StarMap3D* self, int button, int mx, int my,
                              StarNode3D* clicked_out) {
    int was_click;
    int hit;

    if (!self) {
        return 0;
    }

    was_click = (button == 1 && self->moved_px <= 5);
    self->drag_mode = 0;

    if (!was_click) {
        return 0;
    }

    project_nodes(self);
    hit = find_hit_node(self, mx, my);
    if (hit >= 0) {
        if (clicked_out) {
            *clicked_out = self->nodes[hit];
        }
        return 1;
    }
    return 0;
}

static void sm3d_mouse_wheel_impl(StarMap3D* self, int delta) {
    if (!self) {
        return;
    }
    self->distance -= (float)delta * 0.25f;
    if (self->distance < SM3D_MIN_DIST) self->distance = SM3D_MIN_DIST;
    if (self->distance > SM3D_MAX_DIST) self->distance = SM3D_MAX_DIST;
}

static void sm3d_set_brightness_impl(StarMap3D* self, float brightness) {
    if (!self) {
        return;
    }
    if (brightness < 0.15f) brightness = 0.15f;
    if (brightness > 1.0f) brightness = 1.0f;
    self->brightness = brightness;
}

static void sm3d_set_filter_impl(StarMap3D* self, int filter_mode) {
    if (!self) {
        return;
    }
    self->filter_mode = filter_mode;
}

static void sm3d_set_search_impl(StarMap3D* self, const char* query) {
    if (!self) {
        return;
    }
    if (query) {
        snprintf(self->search_query, sizeof(self->search_query), "%s", query);
    } else {
        self->search_query[0] = '\0';
    }
}

static void sm3d_reset_camera_impl(StarMap3D* self) {
    if (!self) {
        return;
    }
    self->yaw = 0.35f;
    self->pitch = 0.28f;
    self->distance = 460.0f;
    self->pan_x = 0.0f;
    self->pan_y = 0.0f;
}

static void sm3d_destroy_impl(StarMap3D* self) {
    if (!self) {
        return;
    }
    SecureZeroMemory(self, sizeof(*self));
    free(self);
}

StarMap3D* StarMap3D_Create(int left, int top, int right, int bottom) {
    StarMap3D* m = (StarMap3D*)calloc(1, sizeof(StarMap3D));
    if (!m) {
        return NULL;
    }

    m->viewport.left = left;
    m->viewport.top = top;
    m->viewport.right = right;
    m->viewport.bottom = bottom;

    m->brightness = 1.0f;
    m->filter_mode = SM3D_FILTER_ALL;
    m->hover_idx = -1;

    m->Clear         = sm3d_clear_impl;
    m->AddNode       = sm3d_add_node_impl;
    m->Render        = sm3d_render_impl;
    m->OnMouseDown   = sm3d_mouse_down_impl;
    m->OnMouseMove   = sm3d_mouse_move_impl;
    m->OnMouseUp     = sm3d_mouse_up_impl;
    m->OnMouseWheel  = sm3d_mouse_wheel_impl;
    m->SetBrightness = sm3d_set_brightness_impl;
    m->SetFilter     = sm3d_set_filter_impl;
    m->SetSearch     = sm3d_set_search_impl;
    m->ResetCamera   = sm3d_reset_camera_impl;
    m->Destroy       = sm3d_destroy_impl;

    sm3d_reset_camera_impl(m);
    return m;
}