#ifndef MODELS_H
#define MODELS_H
#include "gfx.h"
#include "defs.h"

typedef struct {
    float bob_x, bob_y;
    float kick;    /* 0..1 retroceso del disparo */
    float reload;  /* 0..1 animacion de recarga */
    float swing;   /* 0..1 cuchillazo */
    float raise;   /* 0..1 sacar arma (1 = lista) */
    float flash;   /* 0..1 fogonazo */
} vm_anim_t;

/* tipos de muerte */
enum { DEATH_BACK = 0, DEATH_FORWARD, DEATH_SIDE_L, DEATH_SIDE_R };
/* estado de animacion de un soldado */
typedef struct {
    float time;    /* reloj (respirar) */
    float walk;    /* fase de caminar (radianes) */
    float speed;   /* velocidad (m/s) */
    float shoot;   /* segundos desde el ultimo disparo */
    float knife;   /* 1..0 cuchillazo en curso */
    float death;   /* segundos desde que murio (0 = vivo) */
    int death_type;
} sanim_t;
void model_soldier(int team, vec3 pos, float yaw, float pitch, const sanim_t *a,
                   int weapon, float flash, int lod);
/* brazos + arma en primera persona */
void model_viewmodel(int team, int weapon, const vm_anim_t *a);
/* arma suelta (para menu de compra / vista previa) */
void model_weapon(const xform *m, int weapon, float slide, float flash);

#endif
