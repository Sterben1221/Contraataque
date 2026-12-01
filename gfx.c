/* gfx.c - transformacion, recorte y dibujo. */
#include "gfx.h"
#include <string.h>
#include <stdio.h>

int g_scr_w = 640, g_scr_h = 448;

/* ------------------------------------------------------------------ */
/* Backend                                                             */
/* ------------------------------------------------------------------ */
#ifdef PC_PREVIEW
/* Rasterizador simple para probar en PC (no se usa en la PS2) */
static uint32_t fb[640 * 512];
static uint16_t zb[640 * 512];

static void be_init(void) { g_scr_w = 640; g_scr_h = 448; }

static void be_clear(uint32_t c)
{
    int i, n = g_scr_w * g_scr_h;
    for (i = 0; i < n; i++) { fb[i] = c; zb[i] = 0; }
}

static float edgef(float ax, float ay, float bx, float by, float px, float py)
{
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}

static void be_tri(float x1, float y1, int z1, float x2, float y2, int z2,
                   float x3, float y3, int z3, uint32_t c)
{
    int minx = (int)floorf(fminf(x1, fminf(x2, x3)));
    int maxx = (int)ceilf(fmaxf(x1, fmaxf(x2, x3)));
    int miny = (int)floorf(fminf(y1, fminf(y2, y3)));
    int maxy = (int)ceilf(fmaxf(y1, fmaxf(y2, y3)));
    float area = edgef(x1, y1, x2, y2, x3, y3);
    int x, y;
    if (fabsf(area) < 1e-6f) return;
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx > g_scr_w - 1) maxx = g_scr_w - 1;
    if (maxy > g_scr_h - 1) maxy = g_scr_h - 1;
    for (y = miny; y <= maxy; y++)
        for (x = minx; x <= maxx; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w1 = edgef(x2, y2, x3, y3, px, py) / area;
            float w2 = edgef(x3, y3, x1, y1, px, py) / area;
            float w3 = 1.0f - w1 - w2;
            int z;
            if (w1 < 0 || w2 < 0 || w3 < 0) continue;
            z = (int)(w1 * z1 + w2 * z2 + w3 * z3);
            if (z >= zb[y * g_scr_w + x]) {
                zb[y * g_scr_w + x] = (uint16_t)z;
                fb[y * g_scr_w + x] = c;
            }
        }
}

static void be_tex_upload(gfx_tex_t *t) { t->hw = (void *)t; }

static void tex_rgb(const gfx_tex_t *t, int x, int y, float *c)
{
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= t->w) x = t->w - 1;
    if (y >= t->h) y = t->h - 1;
    if (t->pix16) {
        uint16_t p = t->pix16[y * t->w + x];
        c[0] = (p & 31) * 255.0f / 31; c[1] = ((p >> 5) & 31) * 255.0f / 31; c[2] = ((p >> 10) & 31) * 255.0f / 31;
    } else {
        uint32_t p = t->pix[y * t->w + x];
        c[0] = (float)(p & 255); c[1] = (float)((p >> 8) & 255); c[2] = (float)((p >> 16) & 255);
    }
}

static void be_sprite_tex(float x0, float y0, float x1, float y1, gfx_tex_t *t)
{
    int x, y;
    for (y = (int)y0; y < (int)y1 && y < g_scr_h; y++)
        for (x = (int)x0; x < (int)x1 && x < g_scr_w; x++) {
            float u = (x + 0.5f - x0) / (x1 - x0) * t->w - 0.5f, v = (y + 0.5f - y0) / (y1 - y0) * t->h - 0.5f;
            int iu = (int)floorf(u), iv = (int)floorf(v), k;
            float fu = u - iu, fv = v - iv, a[3], b[3], c[3], d[3], o[3];
            if (x < 0 || y < 0) continue;
            tex_rgb(t, iu, iv, a); tex_rgb(t, iu + 1, iv, b); tex_rgb(t, iu, iv + 1, c); tex_rgb(t, iu + 1, iv + 1, d);
            for (k = 0; k < 3; k++)
                o[k] = (a[k] * (1 - fu) + b[k] * fu) * (1 - fv) + (c[k] * (1 - fu) + d[k] * fu) * fv;
            fb[y * g_scr_w + x] = RGB((int)o[0], (int)o[1], (int)o[2]);
        }
}

static void be_tri_tex(const float *x, const float *y, const int *z, const float *u, const float *v,
                       gfx_tex_t *t, float s)
{
    int minx = (int)floorf(fminf(x[0], fminf(x[1], x[2])));
    int maxx = (int)ceilf(fmaxf(x[0], fmaxf(x[1], x[2])));
    int miny = (int)floorf(fminf(y[0], fminf(y[1], y[2])));
    int maxy = (int)ceilf(fmaxf(y[0], fmaxf(y[1], y[2])));
    float area = edgef(x[0], y[0], x[1], y[1], x[2], y[2]);
    int px, py;
    if (fabsf(area) < 1e-6f) return;
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx > g_scr_w - 1) maxx = g_scr_w - 1;
    if (maxy > g_scr_h - 1) maxy = g_scr_h - 1;
    for (py = miny; py <= maxy; py++)
        for (px = minx; px <= maxx; px++) {
            float fx = px + 0.5f, fy = py + 0.5f;
            float w1 = edgef(x[1], y[1], x[2], y[2], fx, fy) / area;
            float w2 = edgef(x[2], y[2], x[0], y[0], fx, fy) / area;
            float w3 = 1.0f - w1 - w2;
            int zz, tu, tv, r, g, b;
            uint32_t c;
            if (w1 < 0 || w2 < 0 || w3 < 0) continue;
            zz = (int)(w1 * z[0] + w2 * z[1] + w3 * z[2]);
            if (zz < zb[py * g_scr_w + px]) continue;
            tu = (int)(w1 * u[0] + w2 * u[1] + w3 * u[2]); /* afin, como el GS con UV */
            tv = (int)(w1 * v[0] + w2 * v[1] + w3 * v[2]);
            if (tu < 0) tu = 0;
            if (tv < 0) tv = 0;
            if (tu >= t->w) tu = t->w - 1;
            if (tv >= t->h) tv = t->h - 1;
            c = t->pix[tv * t->w + tu];
            r = (int)((c & 255) * s); g = (int)(((c >> 8) & 255) * s); b = (int)(((c >> 16) & 255) * s);
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;
            zb[py * g_scr_w + px] = (uint16_t)zz;
            fb[py * g_scr_w + px] = RGB(r, g, b);
        }
}

static void be_rect(float x0, float y0, float x1, float y1, uint32_t c, int a)
{
    int x, y;
    int ix0 = (int)x0, iy0 = (int)y0, ix1 = (int)x1, iy1 = (int)y1;
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > g_scr_w) ix1 = g_scr_w;
    if (iy1 > g_scr_h) iy1 = g_scr_h;
    for (y = iy0; y < iy1; y++)
        for (x = ix0; x < ix1; x++) {
            uint32_t d = fb[y * g_scr_w + x];
            int r = (CR(c) * a + CR(d) * (128 - a)) / 128;
            int g = (CG(c) * a + CG(d) * (128 - a)) / 128;
            int b = (CB(c) * a + CB(d) * (128 - a)) / 128;
            fb[y * g_scr_w + x] = RGB(r, g, b);
        }
}

static void be_flip(void) {}

void gfx_save_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    int i;
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", g_scr_w, g_scr_h);
    for (i = 0; i < g_scr_w * g_scr_h; i++) {
        unsigned char p[3] = { (unsigned char)CR(fb[i]), (unsigned char)CG(fb[i]), (unsigned char)CB(fb[i]) };
        fwrite(p, 1, 3, f);
    }
    fclose(f);
}

#else
/* ----------------------------- PS2 / gsKit ------------------------ */
#include <kernel.h>
#include <stdlib.h>
#include <gsKit.h>
#include <dmaKit.h>

static GSGLOBAL *gs;

static inline u64 gscol(uint32_t c, int a)
{
    return GS_SETREG_RGBAQ(CR(c), CG(c), CB(c), a, 0x00);
}

static void be_init(void)
{
    gs = gsKit_init_global();
    gs->PSM = GS_PSM_CT32;
    gs->PSMZ = GS_PSMZ_16S;
    gs->ZBuffering = GS_SETTING_ON;
    gs->DoubleBuffering = GS_SETTING_ON;
    gs->PrimAlphaEnable = GS_SETTING_ON;

    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);

    gsKit_init_screen(gs);
    gsKit_mode_switch(gs, GS_ONESHOT);

    gsKit_set_primalpha(gs, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
    gs->Test->ZTST = 2; /* GEQUAL: z mas grande = mas cerca */
    gsKit_set_test(gs, GS_ZTEST_ON);

    g_scr_w = gs->Width;
    g_scr_h = gs->Height;
}

static void be_clear(uint32_t c)
{
    gsKit_clear(gs, gscol(c, 0x80));
    gs->Test->ZTST = 2;
    gsKit_set_test(gs, GS_ZTEST_ON);
}

static void be_tri(float x1, float y1, int z1, float x2, float y2, int z2,
                   float x3, float y3, int z3, uint32_t c)
{
    gsKit_prim_triangle_3d(gs, x1, y1, z1, x2, y2, z2, x3, y3, z3, gscol(c, 0x80));
}

static void be_rect(float x0, float y0, float x1, float y1, uint32_t c, int a)
{
    gsKit_prim_sprite(gs, x0, y0, x1, y1, 65000, gscol(c, a));
}

static void be_tex_upload(gfx_tex_t *t)
{
    GSTEXTURE *g = (GSTEXTURE *)calloc(1, sizeof(GSTEXTURE));
    if (!g) return;
    g->Width = t->w;
    g->Height = t->h;
    g->PSM = t->pix16 ? GS_PSM_CT16 : GS_PSM_CT32;
    g->Mem = t->pix16 ? (u32 *)t->pix16 : (u32 *)t->pix;   /* alineados a 128 bytes */
    g->Filter = t->linear ? GS_FILTER_LINEAR : GS_FILTER_NEAREST;
    g->Vram = gsKit_vram_alloc(gs, gsKit_texture_size(t->w, t->h, g->PSM), GSKIT_ALLOC_USERBUFFER);
    if (g->Vram == GSKIT_ALLOC_ERROR) { /* sin memoria de video: se usa el modelo sin textura */
        free(g);
        return;
    }
    gsKit_texture_upload(gs, g);
    t->hw = g;
}

static void be_sprite_tex(float x0, float y0, float x1, float y1, gfx_tex_t *t)
{
    if (!t->hw) return;
    gsKit_prim_sprite_texture(gs, (GSTEXTURE *)t->hw, x0, y0, 0.0f, 0.0f, x1, y1, (float)t->w, (float)t->h,
                              2, GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x00));
}

static void be_tri_tex(const float *x, const float *y, const int *z, const float *u, const float *v,
                       gfx_tex_t *t, float s)
{
    int k = (int)(s * 128.0f);
    if (k > 255) k = 255;
    if (!t->hw) return;
    gsKit_prim_triangle_texture_3d(gs, (GSTEXTURE *)t->hw,
                                   x[0], y[0], z[0], u[0], v[0],
                                   x[1], y[1], z[1], u[1], v[1],
                                   x[2], y[2], z[2], u[2], v[2],
                                   GS_SETREG_RGBAQ(k, k, k, 0x80, 0x00));
}

static void be_flip(void)
{
    gsKit_queue_exec(gs);
    gsKit_sync_flip(gs);
}
#endif

/* ------------------------------------------------------------------ */
/* Matematica                                                          */
/* ------------------------------------------------------------------ */
xform xf_identity(void)
{
    xform m;
    m.x = v3(1, 0, 0); m.y = v3(0, 1, 0); m.z = v3(0, 0, 1); m.o = v3(0, 0, 0);
    return m;
}
xform xf_translate(float x, float y, float z) { xform m = xf_identity(); m.o = v3(x, y, z); return m; }
xform xf_rot_x(float a)
{
    xform m = xf_identity(); float c = cosf(a), s = sinf(a);
    m.y = v3(0, c, s); m.z = v3(0, -s, c);
    return m;
}
xform xf_rot_y(float a)
{
    xform m = xf_identity(); float c = cosf(a), s = sinf(a);
    m.x = v3(c, 0, -s); m.z = v3(s, 0, c);
    return m;
}
xform xf_rot_z(float a)
{
    xform m = xf_identity(); float c = cosf(a), s = sinf(a);
    m.x = v3(c, s, 0); m.y = v3(-s, c, 0);
    return m;
}
xform xf_scale(float s)
{
    xform m = xf_identity();
    m.x = v3(s, 0, 0); m.y = v3(0, s, 0); m.z = v3(0, 0, s);
    return m;
}
vec3 xf_dir(const xform *m, vec3 d)
{
    return v3(m->x.x * d.x + m->y.x * d.y + m->z.x * d.z,
              m->x.y * d.x + m->y.y * d.y + m->z.y * d.z,
              m->x.z * d.x + m->y.z * d.y + m->z.z * d.z);
}
vec3 xf_apply(const xform *m, vec3 p) { return vadd(m->o, xf_dir(m, p)); }
xform xf_mul(const xform *a, const xform *b)
{
    xform r;
    r.x = xf_dir(a, b->x); r.y = xf_dir(a, b->y); r.z = xf_dir(a, b->z);
    r.o = xf_apply(a, b->o);
    return r;
}
xform xf_segment(const xform *parent, vec3 a, vec3 b, float *len_out)
{
    xform l;
    vec3 d = vsub(b, a);
    vec3 up = v3(0, 1, 0);
    float len = vlen(d);
    l.z = vnorm(d);
    if (fabsf(l.z.y) > 0.95f) up = v3(1, 0, 0);
    l.x = vnorm(vcross(up, l.z));
    l.y = vcross(l.z, l.x);
    l.o = a;
    if (len_out) *len_out = len;
    return xf_mul(parent, &l);
}

/* ------------------------------------------------------------------ */
/* Camara, recorte y proyeccion                                        */
/* ------------------------------------------------------------------ */
static vec3 cam_pos, cam_r, cam_u, cam_f;
static int vm_mode;
static float fx, fy, cx0, cy0, tx, ty;
static vec3 light_world, light_cam, light_vm;
static uint32_t fog_col = RGB(190, 200, 210);
static float fog_s = 25.0f, fog_e = 58.0f;

#define FAR_Z 62.0f
#define NEAR_W 0.08f
#define NEAR_VM 0.015f

void gfx_init(void)
{
    be_init();
    cx0 = g_scr_w * 0.5f;
    cy0 = g_scr_h * 0.5f;
    fx = cx0;                                   /* FOV horizontal 90 grados */
    fy = fx * ((float)g_scr_h / (g_scr_w * 0.75f)); /* corrige pixel no cuadrado */
    tx = cx0 / fx * 1.01f;
    ty = cy0 / fy * 1.01f;
    light_world = vnorm(v3(0.45f, 0.8f, 0.3f));
    light_vm = vnorm(v3(-0.35f, 0.85f, -0.4f));
}

void gfx_set_fog(uint32_t c, float s, float e) { fog_col = c; fog_s = s; fog_e = e; }

void gfx_set_camera(const camera_t *c)
{
    float sy = sinf(c->yaw), cy = cosf(c->yaw), sp = sinf(c->pitch), cp = cosf(c->pitch);
    cam_pos = c->pos;
    cam_r = v3(cy, 0, -sy);
    cam_f = v3(sy * cp, sp, cy * cp);
    cam_u = v3(-sy * sp, cp, -cy * sp);
    light_cam = v3(vdot(light_world, cam_r), vdot(light_world, cam_u), vdot(light_world, cam_f));
}

void gfx_set_viewmodel(int on) { vm_mode = on; }

static inline vec3 to_cam(vec3 p)
{
    vec3 d;
    if (vm_mode) return p;
    d = vsub(p, cam_pos);
    return v3(vdot(d, cam_r), vdot(d, cam_u), vdot(d, cam_f));
}
static inline vec3 dir_to_cam(vec3 n)
{
    if (vm_mode) return n;
    return v3(vdot(n, cam_r), vdot(n, cam_u), vdot(n, cam_f));
}

int gfx_project(vec3 p, float *sx, float *sy)
{
    vec3 c = to_cam(p);
    if (c.z < 0.1f) return 0;
    *sx = cx0 + c.x / c.z * fx;
    *sy = cy0 - c.y / c.z * fy;
    return 1;
}

static float plane_d(int pl, vec3 v)
{
    switch (pl) {
    case 0: return v.z - (vm_mode ? NEAR_VM : NEAR_W);
    case 1: return v.x + v.z * tx;
    case 2: return -v.x + v.z * tx;
    case 3: return v.y + v.z * ty;
    default: return -v.y + v.z * ty;
    }
}

static int clip_poly(vec3 *in, int n, vec3 *out, int pl)
{
    int i, m = 0;
    for (i = 0; i < n; i++) {
        vec3 a = in[i], b = in[(i + 1) % n];
        float da = plane_d(pl, a), db = plane_d(pl, b);
        if (da >= 0) out[m++] = a;
        if ((da >= 0) != (db >= 0)) {
            float t = da / (da - db);
            out[m++] = vlerp(a, b, t);
        }
    }
    return m;
}

static inline int depth_of(float z)
{
    int d;
    if (vm_mode) {
        d = 45000 + (int)((1.0f - z * 0.5f) * 15000.0f);
        if (d < 45000) d = 45000;
        if (d > 60000) d = 60000;
    } else {
        d = 1000 + (int)((1.0f - z / FAR_Z) * 39000.0f);
        if (d < 1000) d = 1000;
        if (d > 40000) d = 40000;
    }
    return d;
}

static uint32_t shade(uint32_t c, vec3 ncam, float zavg)
{
    vec3 L = vm_mode ? light_vm : light_cam;
    float k = vdot(ncam, L);
    float s, f;
    int r, g, b;
    if (k < 0) k = 0;
    s = 0.58f + 0.48f * k;
    r = (int)(CR(c) * s); g = (int)(CG(c) * s); b = (int)(CB(c) * s);
    if (!vm_mode && zavg > fog_s) {
        f = (zavg - fog_s) / (fog_e - fog_s);
        if (f > 1) f = 1;
        r = (int)(r + (CR(fog_col) - r) * f);
        g = (int)(g + (CG(fog_col) - g) * f);
        b = (int)(b + (CB(fog_col) - b) * f);
    }
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return RGB(r, g, b);
}

/* poligono ya en coordenadas de camara */
static void poly_cam(const vec3 *vc, int n, vec3 ncam, uint32_t color)
{
    vec3 a[12], b[12];
    int i, pl, m = n;
    float zs = 0, sx[12], sy[12];
    int sz[12];
    uint32_t c;

    /* cara de espaldas */
    if (vdot(ncam, vc[0]) >= 0) return;

    /* rechazo rapido */
    for (pl = 0; pl < 5; pl++) {
        int out = 0;
        for (i = 0; i < n; i++) if (plane_d(pl, vc[i]) < 0) out++;
        if (out == n) return;
    }
    if (!vm_mode) {
        int far = 0;
        for (i = 0; i < n; i++) if (vc[i].z > FAR_Z) far++;
        if (far == n) return;
    }

    for (i = 0; i < n; i++) { a[i] = vc[i]; zs += vc[i].z; }
    for (pl = 0; pl < 5 && m >= 3; pl++) {
        int k;
        m = clip_poly(a, m, b, pl);
        for (k = 0; k < m; k++) a[k] = b[k];
    }
    if (m < 3) return;

    c = shade(color, ncam, zs / n);
    for (i = 0; i < m; i++) {
        float iz = 1.0f / a[i].z;
        sx[i] = cx0 + a[i].x * iz * fx;
        sy[i] = cy0 - a[i].y * iz * fy;
        sz[i] = depth_of(a[i].z);
    }
    for (i = 1; i + 1 < m; i++)
        be_tri(sx[0], sy[0], sz[0], sx[i], sy[i], sz[i], sx[i + 1], sy[i + 1], sz[i + 1], c);
}

void gfx_poly(const vec3 *v, int n, vec3 normal, uint32_t color)
{
    vec3 c[4];
    int i;
    for (i = 0; i < n && i < 4; i++) c[i] = to_cam(v[i]);
    poly_cam(c, n, dir_to_cam(normal), color);
}

static inline uint32_t hash32(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}

/* indices de las esquinas de cada cara (0..7 = bits x,y,z) y su normal local */
static const int FACE_IDX[6][4] = {
    { 1, 3, 7, 5 }, /* +x */
    { 0, 4, 6, 2 }, /* -x */
    { 2, 6, 7, 3 }, /* +y */
    { 0, 1, 5, 4 }, /* -y */
    { 4, 5, 7, 6 }, /* +z */
    { 0, 2, 3, 1 }, /* -z */
};
static const float FACE_N[6][3] = {
    { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
};

void gfx_box(const xform *m, vec3 lo, vec3 hi, const uint32_t *pal, int npal, int sub, uint32_t seed)
{
    vec3 cc[8];
    int i, f;
    if (sub < 1) sub = 1;
    if (sub > 6) sub = 6;
    for (i = 0; i < 8; i++) {
        vec3 p = v3((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
        cc[i] = to_cam(xf_apply(m, p));
    }
    for (f = 0; f < 6; f++) {
        vec3 nl = v3(FACE_N[f][0], FACE_N[f][1], FACE_N[f][2]);
        vec3 nc = dir_to_cam(vnorm(xf_dir(m, nl)));
        vec3 p0 = cc[FACE_IDX[f][0]], p1 = cc[FACE_IDX[f][1]];
        vec3 p2 = cc[FACE_IDX[f][2]], p3 = cc[FACE_IDX[f][3]];
        if (vdot(nc, p0) >= 0) continue;
        if (sub == 1 || npal == 1) {
            vec3 q[4];
            q[0] = p0; q[1] = p1; q[2] = p2; q[3] = p3;
            poly_cam(q, 4, nc, pal[(npal > 1) ? hash32(seed + f) % npal : 0]);
        } else {
            int u, w;
            for (u = 0; u < sub; u++)
                for (w = 0; w < sub; w++) {
                    float u0 = (float)u / sub, u1 = (float)(u + 1) / sub;
                    float w0 = (float)w / sub, w1 = (float)(w + 1) / sub;
                    vec3 a0 = vlerp(p0, p1, u0), a1 = vlerp(p0, p1, u1);
                    vec3 b0 = vlerp(p3, p2, u0), b1 = vlerp(p3, p2, u1);
                    vec3 q[4];
                    q[0] = vlerp(a0, b0, w0);
                    q[1] = vlerp(a1, b1, w0);
                    q[2] = vlerp(a1, b1, w1);
                    q[3] = vlerp(a0, b0, w1);
                    poly_cam(q, 4, nc, pal[hash32(seed * 131u + f * 37u + u * 7u + w) % npal]);
                }
        }
    }
}

static void box_corners(const xform *m, vec3 lo, vec3 hi, vec3 *cc)
{
    int i;
    for (i = 0; i < 8; i++) {
        vec3 p = v3((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
        cc[i] = to_cam(xf_apply(m, p));
    }
}

void gfx_box_mask(const xform *m, vec3 lo, vec3 hi, uint32_t color, int faces)
{
    vec3 cc[8], q[4];
    int f;
    box_corners(m, lo, hi, cc);
    for (f = 0; f < 6; f++) {
        vec3 nc;
        if (!(faces & (1 << f))) continue;
        nc = dir_to_cam(vnorm(xf_dir(m, v3(FACE_N[f][0], FACE_N[f][1], FACE_N[f][2]))));
        q[0] = cc[FACE_IDX[f][0]]; q[1] = cc[FACE_IDX[f][1]];
        q[2] = cc[FACE_IDX[f][2]]; q[3] = cc[FACE_IDX[f][3]];
        if (vdot(nc, q[0]) >= 0) continue;
        poly_cam(q, 4, nc, color);
    }
}

/* esquinas de cada cara vistas "de frente": arriba-izq, arriba-der, abajo-izq, abajo-der */
static const int GFACE[6][4] = {
    { 7, 3, 5, 1 }, /* +x */
    { 2, 6, 0, 4 }, /* -x */
    { 3, 2, 7, 6 }, /* +y */
    { 5, 4, 1, 0 }, /* -y */
    { 7, 6, 5, 4 }, /* +z (frente) */
    { 2, 3, 0, 1 }, /* -z (espalda) */
};

static void grid_face(const vec3 *cc, int f, vec3 nc, int nu, int nv, const uint32_t *grid, int gw, int gh,
                      int step, uint32_t back)
{
    vec3 tl = cc[GFACE[f][0]], tr = cc[GFACE[f][1]], bl = cc[GFACE[f][2]], br = cc[GFACE[f][3]];
    int u, v;
    for (v = 0; v < nv; v++)
        for (u = 0; u < nu; u++) {
            float u0 = (float)u / nu, u1 = (float)(u + 1) / nu, v0 = (float)v / nv, v1 = (float)(v + 1) / nv;
            vec3 q[4];
            int gi = 0, gj = 0;
            uint32_t c;
            switch (f) {
            case 0: gi = 0; gj = v * step; break;
            case 1: gi = gw - 1; gj = v * step; break;
            case 2: gi = u * step; gj = 0; break;
            case 3: gi = u * step; gj = gh - 1; break;
            case 4: gi = u * step; gj = v * step; break;
            default: gi = gw - 1 - u * step; gj = v * step; break;
            }
            if (gi < 0) gi = 0;
            if (gi > gw - 1) gi = gw - 1;
            if (gj > gh - 1) gj = gh - 1;
            c = (f == 5 && back != GRID_MIRROR) ? back : grid[gj * gw + gi];
            q[0] = vlerp(vlerp(tl, tr, u0), vlerp(bl, br, u0), v0);
            q[1] = vlerp(vlerp(tl, tr, u1), vlerp(bl, br, u1), v0);
            q[2] = vlerp(vlerp(tl, tr, u1), vlerp(bl, br, u1), v1);
            q[3] = vlerp(vlerp(tl, tr, u0), vlerp(bl, br, u0), v1);
            poly_cam(q, 4, nc, c);
        }
}

void gfx_box_grid(const xform *m, vec3 lo, vec3 hi, const uint32_t *grid, int gw, int gh, int step, uint32_t back)
{
    vec3 cc[8];
    int f, cw, ch;
    if (step < 1) step = 1;
    cw = (gw + step - 1) / step;
    ch = (gh + step - 1) / step;
    box_corners(m, lo, hi, cc);
    for (f = 0; f < 6; f++) {
        vec3 nc = dir_to_cam(vnorm(xf_dir(m, v3(FACE_N[f][0], FACE_N[f][1], FACE_N[f][2]))));
        int nu = 1, nv = 1;
        if (vdot(nc, cc[GFACE[f][0]]) >= 0) continue;
        if (f == 0 || f == 1) nv = ch;
        else if (f == 2 || f == 3) nu = cw;
        else if (f == 4 || back == GRID_MIRROR) { nu = cw; nv = ch; }
        grid_face(cc, f, nc, nu, nv, grid, gw, gh, step, back);
    }
}

#define MESH_MAXV 1024
void gfx_mesh(const xform *m, const vec3 *verts, int nv, const uint16_t *idx, const vec3 *normals,
              const uint32_t *cols, int nt)
{
    static vec3 vc[MESH_MAXV];
    int i;
    if (nv > MESH_MAXV) nv = MESH_MAXV;
    for (i = 0; i < nv; i++) vc[i] = to_cam(xf_apply(m, verts[i]));
    for (i = 0; i < nt; i++) {
        const uint16_t *t = idx + i * 3;
        vec3 q[3], nc;
        if (t[0] >= nv || t[1] >= nv || t[2] >= nv) continue;
        nc = dir_to_cam(xf_dir(m, normals[i]));
        q[0] = vc[t[0]];
        if (vdot(nc, q[0]) >= 0) continue;
        q[1] = vc[t[1]];
        q[2] = vc[t[2]];
        poly_cam(q, 3, nc, cols[i]);
    }
}

/* ---------------- poligonos con textura ---------------- */
typedef struct { vec3 p; float u, v; } tvert_t;

static int clip_poly_t(tvert_t *in, int n, tvert_t *out, int pl)
{
    int i, m = 0;
    for (i = 0; i < n; i++) {
        tvert_t a = in[i], b = in[(i + 1) % n];
        float da = plane_d(pl, a.p), db = plane_d(pl, b.p);
        if (da >= 0) out[m++] = a;
        if ((da >= 0) != (db >= 0)) {
            float t = da / (da - db);
            out[m].p = vlerp(a.p, b.p, t);
            out[m].u = a.u + (b.u - a.u) * t;
            out[m].v = a.v + (b.v - a.v) * t;
            m++;
        }
    }
    return m;
}

static void tri_cam_tex(const tvert_t *tv, vec3 ncam, gfx_tex_t *tex)
{
    tvert_t a[12], b[12];
    int i, pl, m = 3;
    float sx[12], sy[12], uu[12], vv[12], k, s;
    int sz[12];
    vec3 L = vm_mode ? light_vm : light_cam;

    if (vdot(ncam, tv[0].p) >= 0) return;
    for (pl = 0; pl < 5; pl++) {
        int out = 0;
        for (i = 0; i < 3; i++) if (plane_d(pl, tv[i].p) < 0) out++;
        if (out == 3) return;
    }
    for (i = 0; i < 3; i++) a[i] = tv[i];
    for (pl = 0; pl < 5 && m >= 3; pl++) {
        int q;
        m = clip_poly_t(a, m, b, pl);
        for (q = 0; q < m; q++) a[q] = b[q];
    }
    if (m < 3) return;
    k = vdot(ncam, L);
    if (k < 0) k = 0;
    s = 0.62f + 0.5f * k;
    for (i = 0; i < m; i++) {
        float iz = 1.0f / a[i].p.z;
        sx[i] = cx0 + a[i].p.x * iz * fx;
        sy[i] = cy0 - a[i].p.y * iz * fy;
        sz[i] = depth_of(a[i].p.z);
        uu[i] = a[i].u;
        vv[i] = a[i].v;
    }
    for (i = 1; i + 1 < m; i++) {
        float X[3], Y[3], U[3], V[3];
        int Z[3];
        X[0] = sx[0]; Y[0] = sy[0]; Z[0] = sz[0]; U[0] = uu[0]; V[0] = vv[0];
        X[1] = sx[i]; Y[1] = sy[i]; Z[1] = sz[i]; U[1] = uu[i]; V[1] = vv[i];
        X[2] = sx[i + 1]; Y[2] = sy[i + 1]; Z[2] = sz[i + 1]; U[2] = uu[i + 1]; V[2] = vv[i + 1];
        be_tri_tex(X, Y, Z, U, V, tex, s);
    }
}

void gfx_tex_upload(gfx_tex_t *t)
{
    if (!t->hw) be_tex_upload(t);
}

void gfx_sprite_tex(gfx_tex_t *t, float x0, float y0, float x1, float y1)
{
    if (!t->hw) gfx_tex_upload(t);
    if (t->hw) be_sprite_tex(x0, y0, x1, y1, t);
}

void gfx_mesh_tex(const xform *m, const vec3 *verts, int nv, const uint16_t *idx, const vec3 *normals,
                  const uint16_t *uv16, gfx_tex_t *tex, int nt)
{
    static vec3 vc[MESH_MAXV];
    int i, k;
    if (nv > MESH_MAXV) nv = MESH_MAXV;
    for (i = 0; i < nv; i++) vc[i] = to_cam(xf_apply(m, verts[i]));
    for (i = 0; i < nt; i++) {
        const uint16_t *t = idx + i * 3;
        tvert_t q[3];
        vec3 nc;
        if (t[0] >= nv || t[1] >= nv || t[2] >= nv) continue;
        nc = dir_to_cam(xf_dir(m, normals[i]));
        if (vdot(nc, vc[t[0]]) >= 0) continue;
        for (k = 0; k < 3; k++) {
            q[k].p = vc[t[k]];
            q[k].u = uv16[i * 6 + k * 2] * (1.0f / 16.0f);
            q[k].v = uv16[i * 6 + k * 2 + 1] * (1.0f / 16.0f);
        }
        tri_cam_tex(q, nc, tex);
    }
}

void gfx_box1(const xform *m, vec3 lo, vec3 hi, uint32_t color)
{
    gfx_box(m, lo, hi, &color, 1, 1, 0);
}

/* ------------------------------------------------------------------ */
void gfx_begin(uint32_t clear_color) { be_clear(clear_color); }
void gfx_end(void) { be_flip(); }

void gfx_rect(float x0, float y0, float x1, float y1, uint32_t color, int alpha)
{
    be_rect(x0, y0, x1, y1, color, alpha);
}

/* ------------------------------------------------------------------ */
/* Fuente 5x7                                                          */
/* ------------------------------------------------------------------ */
typedef struct { char c; const char *r; } glyph_t;
static const glyph_t FONT[] = {
    { '0', ".###.#...##..###.#.###..##...#.###." },
    { '1', "..#...##....#....#....#....#...###." },
    { '2', ".###.#...#....#...#...#...#...#####" },
    { '3', "#####...#...#.....#.....##...#.###." },
    { '4', "...#...##..#.#.#..#.#####...#....#." },
    { '5', "######....####.....#....##...#.###." },
    { '6', "..##..#...#....####.#...##...#.###." },
    { '7', "#####....#...#...#...#....#....#..." },
    { '8', ".###.#...##...#.###.#...##...#.###." },
    { '9', ".###.#...##...#.####....#...#..##.." },
    { 'A', ".###.#...##...#######...##...##...#" },
    { 'B', "####.#...##...#####.#...##...#####." },
    { 'C', ".###.#...##....#....#....#...#.###." },
    { 'D', "###..#..#.#...##...##...##..#.###.." },
    { 'E', "######....#....####.#....#....#####" },
    { 'F', "######....#....####.#....#....#...." },
    { 'G', ".###.#...##....#.####...##...#.####" },
    { 'H', "#...##...##...#######...##...##...#" },
    { 'I', ".###...#....#....#....#....#...###." },
    { 'J', "..###...#....#....#....#.#..#..##.." },
    { 'K', "#...##..#.#.#..##...#.#..#..#.#...#" },
    { 'L', "#....#....#....#....#....#....#####" },
    { 'M', "#...###.###.#.##.#.##...##...##...#" },
    { 'N', "#...##...###..##.#.##..###...##...#" },
    { 'O', ".###.#...##...##...##...##...#.###." },
    { 'P', "####.#...##...#####.#....#....#...." },
    { 'Q', ".###.#...##...##...##.#.##..#..##.#" },
    { 'R', "####.#...##...#####.#.#..#..#.#...#" },
    { 'S', ".#####....#.....###.....#....#####." },
    { 'T', "#####..#....#....#....#....#....#.." },
    { 'U', "#...##...##...##...##...##...#.###." },
    { 'V', "#...##...##...##...##...#.#.#...#.." },
    { 'W', "#...##...##...##.#.##.#.##.#.#.#.#." },
    { 'X', "#...##...#.#.#...#...#.#.#...##...#" },
    { 'Y', "#...##...#.#.#...#....#....#....#.." },
    { 'Z', "#####....#...#...#...#...#....#####" },
    { '!', "..#....#....#....#....#.........#.." },
    { '$', "..#...#####.#...###...#.#####...#.." },
    { '%', "##..###.#....#...#...#....#.###..##" },
    { '(', "...#...#...#....#....#.....#.....#." },
    { ')', ".#.....#.....#....#....#...#...#..." },
    { '+', ".......#....#..#####..#....#......." },
    { ',', ".....................##....#...#..." },
    { '-', "...............#####..............." },
    { '.', "..........................##...##.." },
    { '/', "....#...#....#...#...#....#...#...." },
    { ':', "......##...##........##...##......." },
    { '?', ".###.#...#....#...#...#.........#.." },
    { '|', "..#....#....#....#....#....#....#.." },
    { '<', "...#...#...#...#.....#.....#.....#." },
    { '>', ".#.....#.....#.....#...#...#...#..." },
    { '=', "..........#####.....#####.........." },
    { '_', "..............................#####" },
    { '*', ".......#..#.#.#.###.#.#.#..#......." },
    { '[', ".###..#....#....#....#....#....###." },
    { ']', ".###....#....#....#....#....#..###." },
    { '\'', "..#....#...#......................." },
};

static const char *glyph_rows(char ch)
{
    unsigned i;
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    for (i = 0; i < sizeof(FONT) / sizeof(FONT[0]); i++)
        if (FONT[i].c == ch) return FONT[i].r;
    return 0;
}

int gfx_text_w(int scale, const char *s)
{
    int n = (int)strlen(s);
    return n * 6 * scale - scale;
}

void gfx_text(float x, float y, int scale, uint32_t color, const char *s)
{
    float sh = (float)scale;
    for (; *s; s++, x += 6 * scale) {
        const char *r = glyph_rows(*s);
        int row, col;
        if (!r) continue;
        for (row = 0; row < 7; row++) {
            col = 0;
            while (col < 5) {
                int start;
                if (r[row * 5 + col] != '#') { col++; continue; }
                start = col;
                while (col < 5 && r[row * 5 + col] == '#') col++;
                /* sombra + letra */
                be_rect(x + start * sh + 1, y + row * sh + 1, x + col * sh + 1, y + (row + 1) * sh + 1, 0, 0x60);
                be_rect(x + start * sh, y + row * sh, x + col * sh, y + (row + 1) * sh, color, 0x80);
            }
        }
    }
}

void gfx_text_center(float y, int scale, uint32_t color, const char *s)
{
    gfx_text((g_scr_w - gfx_text_w(scale, s)) * 0.5f, y, scale, color, s);
}
