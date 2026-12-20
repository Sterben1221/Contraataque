/* models.c - modelos 3D construidos a partir de las imagenes de referencia
 * (datos en assets.h, generados por tools/make_assets.py) */
#include "models.h"
#include "assets.h"
#include "player_model.h"
#include "skinned_model.h"

/* 1 = usar los personajes con huesos y animaciones (skinned_model.h) si estan */
#define USE_SKINNED 1

/* 1 = usar el modelo 3D importado (.obj) para los dos equipos; 0 = modelos de cajas */
#define USE_CUSTOM_MODEL 1

typedef struct {
    const grid_t *head, *torso, *legr, *legl, *bootr, *bootl;
    const grid_t *uarmr, *farmr, *uarml, *farml, *handr, *handl;
    uint32_t head_back;
    const grid_t *sleeve_l, *sleeve_r;
    uint32_t glove, skin;
} team_art_t;

static const team_art_t ART[2] = {
    { &G_HEAD, &G_TORSO, &G_LEGR, &G_LEGL, &G_BOOTR, &G_BOOTL,
      &G_UARMR, &G_FARMR, &G_UARML, &G_FARML, &G_HANDR, &G_HANDL,
      G_HEAD_BACK, &G_SLEEVEL, &G_SLEEVER, G_GLOVE, G_SKIN },
    { &N_HEAD, &N_TORSO, &N_LEGR, &N_LEGL, &N_BOOTR, &N_BOOTL,
      &N_UARMR, &N_FARMR, &N_UARML, &N_FARML, &N_HANDR, &N_HANDL,
      N_HEAD_BACK, &N_SLEEVEL, &N_SLEEVER, N_GLOVE, N_SKIN },
};

static xform mulx(xform a, xform b) { return xf_mul(&a, &b); }

static uint32_t darker(uint32_t c, int num)
{
    return RGB(CR(c) * num / 8, CG(c) * num / 8, CB(c) * num / 8);
}

/* ------------------------------------------------------------------ */
/* Armas: silueta de la imagen extruida                                */
/* ------------------------------------------------------------------ */
static const sprite3d_t *weapon_sprite(int w)
{
    switch (w) {
    case W_KNIFE: return &SPR_KNIFE;
    case W_GLOCK: return &SPR_GLOCK;
    case W_USP: return &SPR_USP;
    case W_BERETTA: return &SPR_BERETTA;
    case W_M1911: return &SPR_M1911;
    default: return &SPR_DEAGLE;
    }
}

static void draw_sprite3d(const xform *m, const sprite3d_t *s, float thick)
{
    int i;
    for (i = 0; i < s->n; i++) {
        const srun_t *r = &s->runs[i];
        float t = r->thick ? r->thick * 0.0005f : thick;
        float z0 = (s->ox - r->x1) * s->scale, z1 = (s->ox - r->x0) * s->scale;
        float y0 = (s->oy - r->row - 1) * s->scale, y1 = (s->oy - r->row) * s->scale;
        int faces = 1 | 2;
        if (r->flags & 1) faces |= 4;  /* arriba */
        if (r->flags & 2) faces |= 8;  /* abajo */
        if (r->flags & 4) faces |= 16; /* punta (+z) */
        if (r->flags & 8) faces |= 32; /* atras */
        gfx_box_mask(m, v3(-t * 0.5f, y0, z0), v3(t * 0.5f, y1, z1), r->c, faces);
    }
}

static void muzzle_flash(const xform *m, vec3 at, float f, int small)
{
    float s = (small ? 0.016f : 0.034f) * (0.6f + 0.4f * f);
    xform r = mulx(*m, xf_translate(at.x, at.y, at.z + s * 0.6f));
    xform r2 = mulx(r, xf_rot_z(0.785f));
    gfx_box1(&r, v3(-s, -0.006f, -0.01f), v3(s, 0.006f, s * 1.4f), RGB(255, 210, 90));
    gfx_box1(&r, v3(-0.006f, -s, -0.01f), v3(0.006f, s, s * 1.4f), RGB(255, 170, 50));
    gfx_box1(&r2, v3(-s * 0.7f, -0.005f, 0), v3(s * 0.7f, 0.005f, s), RGB(255, 240, 160));
}

void model_weapon(const xform *m, int w, float slide, float flash)
{
    const sprite3d_t *s = weapon_sprite(w);
    (void)slide;
    draw_sprite3d(m, s, w == W_DEAGLE ? 0.034f : 0.03f);
    if (flash > 0.01f && w != W_KNIFE) {
        vec3 at = v3(0, (s->oy - s->my) * s->scale, (s->ox - s->mx) * s->scale);
        muzzle_flash(m, at, flash, w == W_USP);
    }
}

/* ------------------------------------------------------------------ */
/* Primera persona                                                     */
/* ------------------------------------------------------------------ */
/* caja pintada a lo largo de un segmento (fila 0 de la grilla en el extremo b) */
static void limb_grid(const xform *base, vec3 a, vec3 b, float w, float h, const grid_t *g, int step)
{
    float len;
    xform s = xf_segment(base, a, b, &len);
    s = mulx(s, xf_rot_x(1.5708f));
    gfx_box_grid(&s, v3(-w * 0.5f, 0, -h * 0.5f), v3(w * 0.5f, len, h * 0.5f), g->c, g->w, g->h, step, GRID_MIRROR);
}

static void forearm(int team, vec3 elbow, vec3 wrist, int right)
{
    const team_art_t *A = &ART[team];
    xform id = xf_identity();
    limb_grid(&id, elbow, wrist, 0.082f, 0.076f, right ? A->sleeve_r : A->sleeve_l, 1);
    /* puno del guante */
    {
        float len;
        xform s = xf_segment(&id, elbow, wrist, &len);
        gfx_box1(&s, v3(-0.034f, -0.032f, len - 0.03f), v3(0.034f, 0.032f, len + 0.008f), A->glove);
    }
}

/* mano derecha agarrando la empunadura (coordenadas de la empunadura) */
static void right_hand_grip(const xform *g, uint32_t glove, uint32_t skin)
{
    int i;
    gfx_box1(g, v3(-0.022f, -0.112f, -0.042f), v3(0.032f, -0.012f, -0.012f), glove);
    gfx_box1(g, v3(0.016f, -0.112f, -0.03f), v3(0.032f, -0.02f, 0.03f), glove);
    for (i = 0; i < 3; i++) {
        float y0 = -0.052f - i * 0.022f;
        gfx_box1(g, v3(-0.02f, y0 - 0.019f, 0.022f), v3(0.03f, y0, 0.036f), i == 1 ? darker(skin, 7) : skin);
    }
    gfx_box1(g, v3(-0.03f, -0.03f, -0.02f), v3(-0.016f, -0.014f, 0.045f), skin);
}

static void left_hand_support(const xform *g, uint32_t glove, uint32_t skin)
{
    int i;
    gfx_box1(g, v3(-0.05f, -0.108f, -0.02f), v3(-0.017f, -0.03f, 0.035f), glove);
    for (i = 0; i < 3; i++) {
        float y0 = -0.05f - i * 0.02f;
        gfx_box1(g, v3(-0.034f, y0 - 0.018f, 0.036f), v3(0.022f, y0, 0.048f), i == 0 ? skin : darker(skin, 7));
    }
    gfx_box1(g, v3(-0.046f, -0.03f, 0.0f), v3(-0.03f, -0.016f, 0.06f), skin);
}

void model_viewmodel(int team, int weapon, const vm_anim_t *a)
{
    const team_art_t *A = &ART[team];
    xform m, g;
    float drop = (1.0f - a->raise) * 0.32f;
    gfx_set_viewmodel(1);

    if (weapon == W_KNIFE) {
        float s = a->swing;
        float arc = s > 0 ? sinf((1.0f - s) * 3.14159f) : 0.0f;
        float yaw = (s > 0) ? (0.75f - 1.6f * (1.0f - s)) : -0.25f;
        vec3 wr;
        m = xf_translate(0.15f + a->bob_x - arc * 0.08f, -0.17f + a->bob_y - drop + arc * 0.03f, 0.34f + arc * 0.08f);
        m = mulx(m, xf_rot_y(yaw));
        m = mulx(m, xf_rot_x(-0.25f));
        m = mulx(m, xf_rot_z(s > 0 ? -0.6f * arc : 0.0f));
        model_weapon(&m, W_KNIFE, 0, 0);
        /* mano en el mango */
        gfx_box1(&m, v3(-0.024f, -0.03f, -0.105f), v3(0.024f, 0.022f, -0.02f), A->glove);
        gfx_box1(&m, v3(-0.022f, -0.036f, -0.1f), v3(0.02f, -0.022f, -0.03f), A->skin);
        gfx_box1(&m, v3(-0.028f, 0.0f, -0.08f), v3(-0.014f, 0.026f, -0.02f), A->skin);
        wr = xf_apply(&m, v3(0.0f, -0.004f, -0.1f));
        forearm(team, v3(0.28f, -0.36f, 0.16f), wr, 1);
        gfx_set_viewmodel(0);
        return;
    }

    {
        float k = a->kick, r = a->reload;
        float rd = sinf(r * 3.14159f);
        vec3 rw, lw;
        m = xf_translate(0.15f + a->bob_x, -0.135f + a->bob_y - drop - rd * 0.09f, 0.36f - k * 0.035f);
        m = mulx(m, xf_rot_y(-0.32f)); /* muestra el costado del arma, como en CS */
        m = mulx(m, xf_rot_x(-k * 0.32f + rd * 0.55f));
        m = mulx(m, xf_rot_z(rd * 0.5f));
        model_weapon(&m, weapon, 0, a->flash);

        /* la mano agarra la empunadura (origen del modelo = parte de arriba de la empunadura) */
        g = mulx(m, xf_translate(0, 0.004f, 0.0f));
        g = mulx(g, xf_rot_x(0.26f));
        right_hand_grip(&g, A->glove, A->skin);
        rw = xf_apply(&g, v3(0.006f, -0.08f, -0.03f));
        forearm(team, v3(0.27f, -0.35f, 0.17f), rw, 1);

        if (r < 0.05f || r > 0.95f) {
            left_hand_support(&g, A->glove, A->skin);
            lw = xf_apply(&g, v3(-0.036f, -0.075f, -0.004f));
        } else {
            /* mano izquierda va a buscar el cargador */
            xform lh = xf_translate(0.06f, -0.26f + rd * 0.05f, 0.38f);
            lh = mulx(lh, xf_rot_z(0.5f));
            gfx_box1(&lh, v3(-0.022f, -0.03f, -0.02f), v3(0.018f, 0.025f, 0.02f), A->glove);
            gfx_box1(&lh, v3(-0.008f, 0.02f, -0.012f), v3(0.008f, 0.07f, 0.01f), RGB(30, 30, 32));
            lw = xf_apply(&lh, v3(-0.01f, -0.025f, -0.015f));
        }
        forearm(team, v3(-0.09f, -0.37f, 0.2f), lw, 0);
    }
    gfx_set_viewmodel(0);
}

/* ------------------------------------------------------------------ */
/* Tercera persona (pose T de la referencia -> partes del cuerpo)      */
/* ------------------------------------------------------------------ */
#define GB(g) (g)->c, (g)->w, (g)->h

static void soldier_boxes(int team, vec3 pos, float yaw, float pitch, float walk, float death,
                          int weapon, float flash, int lod)
{
    const team_art_t *A = &ART[team];
    xform b, leg, t;
    int st = lod == 0 ? 1 : (lod == 1 ? 2 : 4);
    float sw = sinf(walk) * 0.5f;
    float aimy = 1.30f + pitch * 0.25f;
    vec3 rh, lh;
    int i;

    b = xf_translate(pos.x, pos.y, pos.z);
    b = mulx(b, xf_rot_y(yaw));
    if (death > 0.0f) {
        float a = (death > 1.0f ? 1.0f : death) * 1.5708f;
        b = mulx(b, xf_translate(0, sinf(a) * 0.15f, 0));
        b = mulx(b, xf_rot_x(-a));
        sw = 0;
    }

    /* piernas + botas (i = 0 derecha del modelo = izquierda de la imagen) */
    for (i = 0; i < 2; i++) {
        float x0 = i ? -0.235f : 0.005f, x1 = i ? -0.005f : 0.235f;
        float a = i ? sw : -sw;
        const grid_t *lg = i ? A->legl : A->legr, *bt = i ? A->bootl : A->bootr;
        leg = mulx(b, xf_translate(0, 0.81f, 0));
        leg = mulx(leg, xf_rot_x(a));
        leg = mulx(leg, xf_translate(0, -0.81f, 0));
        gfx_box_grid(&leg, v3(x0, 0.27f, -0.1f), v3(x1, 0.81f, 0.1f), GB(lg), st, GRID_MIRROR);
        gfx_box_grid(&leg, v3(x0 + 0.02f, 0.0f, -0.1f), v3(x1 - 0.02f, 0.27f, 0.15f), GB(bt), st, GRID_MIRROR);
    }
    /* torso y cabeza */
    gfx_box_grid(&b, v3(-0.24f, 0.81f, -0.14f), v3(0.24f, 1.45f, 0.14f), GB(A->torso), st, GRID_MIRROR);
    gfx_box_grid(&b, v3(-0.12f, 1.45f, -0.12f), v3(0.12f, 1.8f, 0.12f), GB(A->head), st, A->head_back);
    if (team == TEAM_GIGN && lod == 0) /* filtro de la mascara de gas */
        gfx_box1(&b, v3(0.03f, 1.5f, 0.12f), v3(0.11f, 1.58f, 0.19f), RGB(50, 52, 54));

    /* brazos apuntando */
    if (weapon == W_KNIFE) {
        rh = v3(0.22f, 1.05f, 0.3f);
        lh = v3(-0.3f, 0.95f, 0.06f);
    } else {
        rh = v3(0.04f, aimy, 0.46f);
        lh = v3(-0.03f, aimy - 0.02f, 0.44f);
    }
    limb_grid(&b, v3(0.31f, 1.40f, 0.0f), v3(0.27f, 1.16f, 0.17f), 0.14f, 0.14f, A->uarmr, st);
    limb_grid(&b, v3(0.27f, 1.16f, 0.17f), rh, 0.12f, 0.12f, A->farmr, st);
    limb_grid(&b, v3(-0.31f, 1.40f, 0.0f), v3(-0.25f, 1.16f, 0.17f), 0.14f, 0.14f, A->uarml, st);
    limb_grid(&b, v3(-0.25f, 1.16f, 0.17f), lh, 0.12f, 0.12f, A->farml, st);
    gfx_box_grid(&b, vsub(rh, v3(0.045f, 0.05f, 0.045f)), vadd(rh, v3(0.045f, 0.05f, 0.045f)), GB(A->handr), st, GRID_MIRROR);
    gfx_box_grid(&b, vsub(lh, v3(0.045f, 0.05f, 0.045f)), vadd(lh, v3(0.045f, 0.05f, 0.045f)), GB(A->handl), st, GRID_MIRROR);

    /* arma (modelo de la imagen, tamano real) */
    t = mulx(b, xf_translate(rh.x, rh.y + 0.05f, rh.z - 0.02f));
    t = mulx(t, xf_rot_x(-pitch * 0.6f));
    if (lod == 0) {
        t = mulx(t, xf_scale(1.1f));
        model_weapon(&t, weapon, 0, flash);
    } else if (weapon == W_KNIFE) {
        gfx_box1(&t, v3(-0.01f, -0.02f, 0.0f), v3(0.01f, 0.02f, 0.2f), RGB(160, 160, 164));
    } else {
        gfx_box1(&t, v3(-0.02f, -0.02f, -0.06f), v3(0.02f, 0.04f, 0.16f), RGB(40, 40, 42));
    }
}

/* ------------------------------------------------------------------ */
/* Modelo importado (player_model.h, generado desde el .obj)           */
/* ------------------------------------------------------------------ */
#define RM_MAXV 1024
#define RM_MAXT 1600
typedef struct {
    vec3 pos[RM_MAXV];
    float legw[RM_MAXV], armw[RM_MAXV], kneew[RM_MAXV];
    signed char side[RM_MAXV];
    vec3 nrm[RM_MAXT];
    uint16_t idx[RM_MAXT * 3];
    int nv, nt, ready;
} rmesh_t;
static rmesh_t RM[2][2];   /* [equipo][nivel de detalle] */
static gfx_tex_t TEX[2];
static const pmodel_t *PMD; /* modelo del soldado que se esta dibujando */

static void rm_init(rmesh_t *r, const pmesh_t *p)
{
    int i;
    r->nv = p->nv > RM_MAXV ? RM_MAXV : p->nv;
    r->nt = p->nt > RM_MAXT ? RM_MAXT : p->nt;
    for (i = 0; i < r->nv; i++) {
        r->pos[i] = v3(p->v[i].x * 0.001f, p->v[i].y * 0.001f, p->v[i].z * 0.001f);
        r->legw[i] = p->v[i].leg / 255.0f;
        r->armw[i] = p->v[i].arm / 255.0f;
        r->kneew[i] = p->v[i].knee / 255.0f;
        r->side[i] = p->v[i].side;
    }
    for (i = 0; i < r->nt; i++) {
        r->idx[i * 3 + 0] = p->t[i].a;
        r->idx[i * 3 + 1] = p->t[i].b;
        r->idx[i * 3 + 2] = p->t[i].c;
        r->nrm[i] = vnorm(v3(p->t[i].nx, p->t[i].ny, p->t[i].nz));
    }
    r->ready = 1;
}

static float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static float ease(float x) { x = clamp01(x); return x * x * (3 - 2 * x); }
static float grav(float x) { x = clamp01(x); return x * x; }

/* pose de muerte calculada a partir del tiempo (t en segundos) */
typedef struct {
    float arm, knee, drop, fall;  /* bajar brazos, doblar rodillas, bajar cuerpo, angulo de caida */
    int axis;                     /* 0 = cae hacia atras/adelante (eje X), 1 = de costado (eje Z) */
    float px, py, pz;             /* punto de apoyo de la caida */
    float landed;                 /* 0..1 tiempo desde que toco el piso */
} dpose_t;

static void death_pose(float t, int type, dpose_t *d)
{
    float tl, fl, bounce;
    d->axis = 0;
    d->px = d->py = d->pz = 0;
    switch (type) {
    case DEATH_FORWARD: /* se arrodilla y cae de cara */
        d->arm = ease(t / 0.4f) * 1.15f;
        d->knee = ease(t / 0.32f) * 1.42f - ease((t - 0.62f) / 0.45f) * 1.25f; /* se estiran al caer */
        tl = 0.32f + 0.55f;
        fl = grav((t - 0.32f) / 0.55f);
        d->fall = fl * 1.5708f;
        d->pz = PMD->chest_f + 0.06f;
        break;
    case DEATH_SIDE_L:
    case DEATH_SIDE_R: /* se le aflojan las piernas y cae de costado */
        d->arm = ease(t / 0.45f) * 1.3f;
        d->knee = ease(t / 0.3f) * 0.75f;
        tl = 0.12f + 0.62f;
        fl = grav((t - 0.12f) / 0.62f);
        d->axis = 1;
        d->fall = fl * 1.5708f * (type == DEATH_SIDE_L ? 1.0f : -1.0f);
        d->px = (type == DEATH_SIDE_L ? -1.0f : 1.0f) * (PMD->torso_w + 0.04f);
        break;
    default: /* el impacto lo tira de espaldas */
        d->arm = ease(t / 0.5f) * 1.45f;
        d->knee = ease(t / 0.35f) * 0.5f;
        tl = 0.06f + 0.6f;
        fl = grav((t - 0.06f) / 0.6f);
        d->fall = -fl * 1.5708f - (t < 0.12f ? sinf(t / 0.12f * 3.14159f) * 0.12f : 0.0f);
        d->pz = PMD->chest_b;
        break;
    }
    /* rebote al tocar el piso */
    d->landed = clamp01((t - tl) / 1.5f);
    bounce = (t > tl && t < tl + 0.3f) ? sinf((t - tl) / 0.3f * 3.14159f) * 0.09f : 0.0f;
    if (d->fall > 0) d->fall -= bounce;
    else if (d->fall < 0) d->fall += bounce;
    if (d->axis == 1 && type == DEATH_SIDE_R) d->fall = -fabsf(d->fall);
    d->drop = PMD->knee_y * (1.0f - cosf(d->knee));
}

static vec3 rot_x_about(vec3 p, float py, float pz, float a)
{
    float c = cosf(a), s = sinf(a), dy = p.y - py, dz = p.z - pz;
    return v3(p.x, py + dy * c - dz * s, pz + dy * s + dz * c);
}
static vec3 rot_z_about(vec3 p, float px, float py, float a)
{
    float c = cosf(a), s = sinf(a), dx = p.x - px, dy = p.y - py;
    return v3(px + dx * c - dy * s, py + dx * s + dy * c, p.z);
}

static void custom_soldier(int team, vec3 pos, float yaw, float pitch, float walk, float death, int dtype,
                           int weapon, float flash, int lod)
{
    static vec3 tmp[RM_MAXV], nrm[RM_MAXT];
    const pmesh_t *pm;
    rmesh_t *r;
    xform b0, b, t;
    float sw = sinf(walk) * 0.45f;
    int i, dead = death > 0.0f;
    dpose_t dp;

    PMD = &PMODEL[team];
    if (PMD->tex && !TEX[team].pix) {
        TEX[team].pix = PMD->tex;
        TEX[team].w = PMD->tw;
        TEX[team].h = PMD->th;
        gfx_tex_upload(&TEX[team]);
    }
    if (lod == 0 && PMD->lod[0].uv && !TEX[team].hw) lod = 1; /* textura no disponible */
    pm = &PMD->lod[lod == 0 ? 0 : 1];
    r = &RM[team][lod == 0 ? 0 : 1];
    if (!r->ready) rm_init(r, pm);

    b0 = xf_translate(pos.x, pos.y, pos.z);
    b0 = mulx(b0, xf_rot_y(yaw));
    b = b0;
    if (dead) death_pose(death, dtype, &dp);

    for (i = 0; i < r->nv; i++) {
        vec3 p = r->pos[i];
        if (!dead) {
            /* piernas: giran desde la cadera al caminar */
            if (r->legw[i] > 0.0f && sw != 0.0f)
                p = rot_x_about(p, PMD->hip_y, 0, (r->side[i] > 0 ? -sw : sw) * r->legw[i]);
        } else {
            if (r->armw[i] > 0) p = rot_x_about(p, PMD->shoulder_y, 0, dp.arm * r->armw[i]);    /* brazos caen */
            if (r->kneew[i] > 0) p = rot_x_about(p, PMD->knee_y, 0, dp.knee * r->kneew[i]);     /* rodillas */
            p.y -= dp.drop;
            if (dp.axis == 0) p = rot_x_about(p, dp.py, dp.pz, dp.fall);                      /* caida */
            else p = rot_z_about(p, dp.px, dp.py, dp.fall);
            if (p.y < 0.005f) p.y = 0.005f; /* que no atraviese el piso */
        }
        tmp[i] = p;
    }
    if (dead) {
        /* normales nuevas: el cuerpo cambio de forma */
        for (i = 0; i < r->nt; i++) {
            vec3 a = tmp[r->idx[i * 3]], c1 = tmp[r->idx[i * 3 + 1]], c2 = tmp[r->idx[i * 3 + 2]];
            nrm[i] = vnorm(vcross(vsub(c1, a), vsub(c2, a)));
        }
        if (pm->uv) gfx_mesh_tex(&b0, tmp, r->nv, r->idx, nrm, pm->uv, &TEX[team], r->nt);
        else gfx_mesh(&b0, tmp, r->nv, r->idx, nrm, pm->col, r->nt);

        /* charco de sangre que crece cuando cae */
        if (dp.landed > 0) {
            float rr = 0.15f + 0.4f * ease(dp.landed);
            vec3 c = v3(0, 0.012f, 0), q[4];
            if (dp.axis == 0) c.z = dp.fall > 0 ? 0.85f : -0.7f;
            else c.x = dp.fall > 0 ? -0.7f : 0.7f;
            q[0] = xf_apply(&b0, v3(c.x - rr, c.y, c.z - rr * 0.8f));
            q[1] = xf_apply(&b0, v3(c.x - rr, c.y, c.z + rr * 0.8f));
            q[2] = xf_apply(&b0, v3(c.x + rr, c.y, c.z + rr * 0.8f));
            q[3] = xf_apply(&b0, v3(c.x + rr, c.y, c.z - rr * 0.8f));
            gfx_poly(q, 4, v3(0, 1, 0), RGB(96, 12, 10));
        }
    } else {
        if (pm->uv) gfx_mesh_tex(&b, tmp, r->nv, r->idx, r->nrm, pm->uv, &TEX[team], r->nt);
        else gfx_mesh(&b, tmp, r->nv, r->idx, r->nrm, pm->col, r->nt);
    }

    /* equipo extra: sigue al cuerpo solo cuando esta vivo (al morir se cae con el) */
    if (dead) {
        /* el chaleco y la mascara giran con la caida */
        xform f = b0;
        if (dp.axis == 0) {
            f = mulx(f, xf_translate(0, dp.py, dp.pz));
            f = mulx(f, xf_rot_x(dp.fall));
            f = mulx(f, xf_translate(0, -dp.py, -dp.pz));
        } else {
            f = mulx(f, xf_translate(dp.px, dp.py, 0));
            f = mulx(f, xf_rot_z(dp.fall));
            f = mulx(f, xf_translate(-dp.px, -dp.py, 0));
        }
        f = mulx(f, xf_translate(0, -dp.drop, 0));
        b = f;
    }

    /* equipo extra en 3D (solo para modelos sin textura) */
    if (PMD->extras) {
        float tw = PMD->torso_w * 0.88f, cy0 = PMD->hip_y + 0.12f, cy1 = PMD->neck_y - 0.06f;
        float cf = PMD->chest_f, cb = PMD->chest_b, hw = PMD->head_w, ey = PMD->eye_y, fz = PMD->face_z;
        if (team == TEAM_GIGN) {
            static const uint32_t PLATE[3] = { RGB(58, 76, 46), RGB(48, 64, 38), RGB(66, 84, 52) };
            gfx_box(&b, v3(-tw, cy0, cf - 0.05f), v3(tw, cy1, cf + 0.025f), PLATE, 3, lod == 0 ? 2 : 1, 7); /* chaleco */
            gfx_box(&b, v3(-tw, cy0, cb - 0.025f), v3(tw, cy1, cb + 0.04f), PLATE, 3, 1, 8);
            if (lod == 0) {
                float pw = tw * 2.0f / 3.0f;
                for (i = 0; i < 3; i++) /* bolsillos */
                    gfx_box1(&b, v3(-tw + i * pw + 0.008f, cy0 + 0.02f, cf + 0.02f),
                             v3(-tw + (i + 1) * pw - 0.008f, cy0 + 0.11f, cf + 0.045f), RGB(46, 60, 36));
                gfx_box1(&b, v3(-hw * 0.62f, ey - 0.09f, fz - 0.05f), v3(hw * 0.62f, ey + 0.045f, fz + 0.02f), RGB(44, 46, 48)); /* mascara */
                gfx_box1(&b, v3(hw * 0.12f, ey - 0.005f, fz + 0.012f), v3(hw * 0.5f, ey + 0.035f, fz + 0.028f), RGB(232, 128, 44)); /* lentes */
                gfx_box1(&b, v3(-hw * 0.5f, ey - 0.005f, fz + 0.012f), v3(-hw * 0.12f, ey + 0.035f, fz + 0.028f), RGB(232, 128, 44));
                gfx_box1(&b, v3(-0.022f, ey - 0.085f, fz + 0.01f), v3(0.022f, ey - 0.04f, fz + 0.045f), RGB(34, 34, 36));   /* respirador */
                gfx_box1(&b, v3(hw * 0.3f, ey - 0.1f, fz - 0.02f), v3(hw * 0.3f + 0.06f, ey - 0.04f, fz + 0.06f), RGB(54, 56, 58)); /* filtro */
            }
        } else if (lod == 0) {
            /* GUERRILLA: bolsillos de la chaqueta y parche del puno */
            gfx_box1(&b, v3(-tw, cy0 + 0.04f, cf - 0.025f), v3(-0.025f, cy0 + 0.13f, cf + 0.01f), RGB(120, 96, 62));
            gfx_box1(&b, v3(0.025f, cy0 + 0.04f, cf - 0.025f), v3(tw, cy0 + 0.13f, cf + 0.01f), RGB(120, 96, 62));
            gfx_box1(&b, v3(0.03f, cy1 - 0.12f, cf - 0.01f), v3(0.09f, cy1 - 0.05f, cf + 0.012f), RGB(62, 46, 30));
        }
    }

    /* arma en las manos; al morir se le cae y queda en el piso */
    if (dead) {
        float tf = death, land = sqrtf(2.0f * (PMD->gun_y - 0.03f) / 9.8f);
        float y = PMD->gun_y - 4.9f * tf * tf, spin = tf < land ? tf / land : 1.0f;
        if (y < 0.03f) y = 0.03f;
        t = mulx(b0, xf_translate(0.12f * spin, y, PMD->gun_z + 0.25f * spin));
        t = mulx(t, xf_rot_y(0.9f * spin));
        t = mulx(t, xf_rot_z(1.5708f * spin)); /* queda acostada */
    } else {
        t = mulx(b, xf_translate(0.0f, PMD->gun_y, PMD->gun_z));
        t = mulx(t, xf_rot_x(-pitch * 0.6f));
    }
    if (lod == 0) {
        t = mulx(t, xf_scale(1.1f));
        model_weapon(&t, weapon, 0, flash);
    } else if (weapon == W_KNIFE) {
        gfx_box1(&t, v3(-0.01f, -0.02f, 0.0f), v3(0.01f, 0.02f, 0.2f), RGB(160, 160, 164));
    } else {
        gfx_box1(&t, v3(-0.02f, -0.02f, -0.06f), v3(0.02f, 0.04f, 0.16f), RGB(40, 40, 42));
    }
}

/* ------------------------------------------------------------------ */
/* Personajes con huesos y animaciones (skinned_model.h, desde FBX)    */
/* ------------------------------------------------------------------ */
typedef struct { float m[12]; } m34;   /* columnas x, y, z y origen */
#define SK_MAXB 64
#define SK_MAXV 2048
#define SK_MAXT 2048

static vec3 m34_apply(const m34 *a, vec3 p)
{
    return v3(a->m[0] * p.x + a->m[3] * p.y + a->m[6] * p.z + a->m[9],
              a->m[1] * p.x + a->m[4] * p.y + a->m[7] * p.z + a->m[10],
              a->m[2] * p.x + a->m[5] * p.y + a->m[8] * p.z + a->m[11]);
}
static void m34_mul(const m34 *a, const m34 *b, m34 *r)   /* r = a * b */
{
    m34 t;
    int c;
    for (c = 0; c < 3; c++) {
        vec3 col = v3(b->m[c * 3], b->m[c * 3 + 1], b->m[c * 3 + 2]);
        t.m[c * 3] = a->m[0] * col.x + a->m[3] * col.y + a->m[6] * col.z;
        t.m[c * 3 + 1] = a->m[1] * col.x + a->m[4] * col.y + a->m[7] * col.z;
        t.m[c * 3 + 2] = a->m[2] * col.x + a->m[5] * col.y + a->m[8] * col.z;
    }
    {
        vec3 o = m34_apply(a, v3(b->m[9], b->m[10], b->m[11]));
        t.m[9] = o.x; t.m[10] = o.y; t.m[11] = o.z;
    }
    *r = t;
}
static void m34_inv(const m34 *a, m34 *r)   /* inversa de rotacion + traslacion */
{
    m34 t;
    int i, j;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++) t.m[i * 3 + j] = a->m[j * 3 + i];
    t.m[9] = -(t.m[0] * a->m[9] + t.m[3] * a->m[10] + t.m[6] * a->m[11]);
    t.m[10] = -(t.m[1] * a->m[9] + t.m[4] * a->m[10] + t.m[7] * a->m[11]);
    t.m[11] = -(t.m[2] * a->m[9] + t.m[5] * a->m[10] + t.m[8] * a->m[11]);
    *r = t;
}

/* matrices de todos los huesos en el tiempo t (interpola entre cuadros) */
static void sk_sample(const skanim_t *A, int nb, float t, int loop, m34 *out)
{
    float f = t * A->fps, a;
    int nf = A->nframes, f0, f1, b, k;
    if (nf <= 1) f = 0;
    else if (loop) {
        f = fmodf(f, (float)(nf - 1));
        if (f < 0) f += (float)(nf - 1);
    } else {
        if (f > nf - 1) f = (float)(nf - 1);
        if (f < 0) f = 0;
    }
    f0 = (int)f;
    f1 = f0 + 1 < nf ? f0 + 1 : f0;
    a = f - f0;
    for (b = 0; b < nb; b++) {
        const int16_t *p0 = A->frames[f0 * nb + b].m, *p1 = A->frames[f1 * nb + b].m;
        for (k = 0; k < 12; k++) {
            float v = p0[k] + (p1[k] - p0[k]) * a;
            out[b].m[k] = v * (k < 9 ? (1.0f / 16384.0f) : 0.001f);
        }
    }
}

static gfx_tex_t SKTEX[2];

static void skinned_soldier(int team, vec3 pos, float yaw, const sanim_t *an, int weapon, float flash, int lod)
{
    static vec3 vb[SK_MAXV], nrm[SK_MAXT];
    static m34 low[SK_MAXB], up[SK_MAXB], fin[SK_MAXB];
    const skmodel_t *M = &SKMODEL[team];
    int nb = M->nbones < SK_MAXB ? M->nbones : SK_MAXB;
    int nv = M->nv < SK_MAXV ? M->nv : SK_MAXV, nt = M->nt < SK_MAXT ? M->nt : SK_MAXT;
    int i, b;
    xform base, t;

    if (!SKTEX[team].pix) {
        SKTEX[team].pix = M->tex;
        SKTEX[team].w = M->tw;
        SKTEX[team].h = M->th;
        gfx_tex_upload(&SKTEX[team]);
    }

    /* elegir animaciones */
    if (an->death > 0.0f) {
        int fwd = an->death_type == DEATH_FORWARD || an->death_type == DEATH_SIDE_L;
        sk_sample(&M->anim[fwd ? ANIM_DIE_FWD : ANIM_DIE_BACK], nb, an->death, 0, fin);
    } else {
        int over = 0;
        const skanim_t *A;
        /* piernas: caminar o respirar */
        if (an->speed > 0.6f) sk_sample(&M->anim[ANIM_WALK], nb, an->walk / 6.2832f * M->anim[ANIM_WALK].dur, 1, low);
        else sk_sample(&M->anim[ANIM_IDLE], nb, an->time, 1, low);
        /* torso y brazos: apuntar/disparar o cuchillazo */
        if (weapon == W_KNIFE) {
            if (an->knife > 0.0f) {
                A = &M->anim[ANIM_KNIFE];
                sk_sample(A, nb, (1.0f - an->knife) * A->dur, 0, up);
                over = 1;
            }
        } else if (an->shoot >= 0.0f) {   /* shoot < 0: sin apuntar (pantalla de titulo) */
            A = &M->anim[ANIM_SHOOT];
            sk_sample(A, nb, an->shoot < A->dur ? an->shoot : A->dur * 0.5f, 0, up);
            over = 1;
        }
        if (over) {
            /* el torso de la accion se cuelga de la cadera de la animacion de piernas */
            m34 rel, inv;
            m34_inv(&up[M->root], &inv);
            m34_mul(&low[M->root], &inv, &rel);
            for (b = 0; b < nb; b++) {
                if (M->lower[b]) fin[b] = low[b];
                else m34_mul(&rel, &up[b], &fin[b]);
            }
        } else {
            for (b = 0; b < nb; b++) fin[b] = low[b];
        }
    }

    /* deformar la malla: cada vertice sigue a sus 2 huesos */
    for (i = 0; i < nv; i++) {
        const skvert_t *v = &M->v[i];
        vec3 p = v3(v->x * 0.001f, v->y * 0.001f, v->z * 0.001f);
        float w = v->w0 * (1.0f / 255.0f);
        vec3 a = m34_apply(&fin[v->b0 < nb ? v->b0 : 0], p);
        if (w < 0.999f) {
            vec3 c = m34_apply(&fin[v->b1 < nb ? v->b1 : 0], p);
            a = vadd(vscale(a, w), vscale(c, 1.0f - w));
        }
        vb[i] = a;
    }
    for (i = 0; i < nt; i++) {
        vec3 a = vb[M->idx[i * 3]], b1 = vb[M->idx[i * 3 + 1]], c = vb[M->idx[i * 3 + 2]];
        nrm[i] = vnorm(vcross(vsub(b1, a), vsub(c, a)));
    }

    base = xf_translate(pos.x, pos.y, pos.z);
    base = mulx(base, xf_rot_y(yaw));
    if (SKTEX[team].hw) {
        gfx_mesh_tex(&base, vb, nv, M->idx, nrm, M->uv, &SKTEX[team], nt);
    } else {
        /* sin memoria de video para la textura: color liso */
        static uint32_t col[SK_MAXT];
        for (i = 0; i < nt; i++) col[i] = team == TEAM_GIGN ? RGB(64, 84, 52) : RGB(150, 126, 88);
        gfx_mesh(&base, vb, nv, M->idx, nrm, col, nt);
    }

    /* charco de sangre */
    if (an->death > 0.9f) {
        float rr = 0.15f + 0.4f * ease((an->death - 0.9f) / 1.5f);
        vec3 c = v3(0, 0, 0), q[4];
        for (i = 0; i < nv; i += 7) c = vadd(c, vb[i]);
        c = vscale(c, 7.0f / nv);
        q[0] = xf_apply(&base, v3(c.x - rr, 0.012f, c.z - rr * 0.8f));
        q[1] = xf_apply(&base, v3(c.x - rr, 0.012f, c.z + rr * 0.8f));
        q[2] = xf_apply(&base, v3(c.x + rr, 0.012f, c.z + rr * 0.8f));
        q[3] = xf_apply(&base, v3(c.x + rr, 0.012f, c.z - rr * 0.8f));
        gfx_poly(q, 4, v3(0, 1, 0), RGB(96, 12, 10));
    }

    /* arma en la mano derecha (sigue al hueso de la mano) */
    {
        m34 g, off;
        xform h;
        for (i = 0; i < 12; i++) off.m[i] = M->gun[i];
        m34_mul(&fin[M->hand < nb ? M->hand : 0], &off, &g);
        h.x = v3(g.m[0], g.m[1], g.m[2]);
        h.y = v3(g.m[3], g.m[4], g.m[5]);
        h.z = v3(g.m[6], g.m[7], g.m[8]);
        h.o = v3(g.m[9], g.m[10], g.m[11]);
        t = mulx(base, h);
        if (lod == 0) {
            t = mulx(t, xf_scale(1.1f));
            model_weapon(&t, weapon, 0, an->death > 0 ? 0 : flash);
        } else if (weapon == W_KNIFE) {
            gfx_box1(&t, v3(-0.01f, -0.02f, 0.0f), v3(0.01f, 0.02f, 0.2f), RGB(160, 160, 164));
        } else {
            gfx_box1(&t, v3(-0.02f, -0.02f, -0.06f), v3(0.02f, 0.04f, 0.16f), RGB(40, 40, 42));
        }
    }
}

void model_soldier(int team, vec3 pos, float yaw, float pitch, const sanim_t *a,
                   int weapon, float flash, int lod)
{
#if USE_SKINNED
    if (SKMODEL[team].nv > 0) {
        skinned_soldier(team, pos, yaw, a, weapon, flash, lod);
        (void)pitch;
        return;
    }
#endif
#if USE_CUSTOM_MODEL
    custom_soldier(team, pos, yaw, pitch, a->walk, a->death, a->death_type, weapon, flash, lod);
    (void)soldier_boxes;
#else
    soldier_boxes(team, pos, yaw, pitch, a->walk, a->death * 2.2f, weapon, flash, lod);
#endif
}
