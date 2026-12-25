#include <kernel.h>
#include <stdio.h>
#include <math.h>
#include <gsKit.h>
#include <dmaKit.h>

#define SCREEN_W      640
#define SCREEN_H      448
#define NUM_LEVELS    30
#define LEVEL_POINTS  80
#define POINT_STEP    160.0f
#define MAX_RAMPS     6
#define MAX_SPIKES    12
#define RAMP_W        140.0f

#define GRAVITY    0.35f
#define ACCEL      0.12f
#define MAX_SPEED  9.0f
#define WHEEL_R    22.0f
#define SUSP_K     0.30f
#define SUSP_DAMP  0.15f
#define SUSP_MAX   14.0f
#define CRASH_ANG  1.2f

/* Ejes de la moto respecto al centro del sprite (ajustar con tu PNG) */
#define REAR_AX   -45.0f
#define FRONT_AX   45.0f
#define AXLE_Y     24.0f
#define SPR_W      300
#define SPR_H      220

typedef struct { float r, g, b; } Color3;
typedef struct { float x, w, h, freq, phase; } Ramp;   /* rampa que sube y baja */
typedef struct { float x; } Spike;                     /* pinchos en el suelo */
typedef struct { float step, flat, ramp_h, ramp_freq; int n_ramps, n_spikes; } LevelParams;

/* ---------- estado del nivel ---------- */
static float terrain[LEVEL_POINTS];
static Ramp  ramps[MAX_RAMPS];
static Spike spikes[MAX_SPIKES];
static int   n_ramps, n_spikes;
static float level_time;
static unsigned int seed_state;
static Color3 sky_top, sky_bot, ground_col, ramp_col;

static unsigned int rnd(void) {
    seed_state = seed_state * 1103515245u + 12345u;
    return (seed_state >> 16) & 0x7fff;
}

static Color3 hsv(float h, float s, float v) {
    float c = v * s;
    float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    float m = v - c, r = 0, g = 0, b = 0;
    if (h < 60)       { r = c; g = x; }
    else if (h < 120) { r = x; g = c; }
    else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; }
    else if (h < 300) { r = x; b = c; }
    else              { r = c; b = x; }
    return (Color3){ (r + m) * 255, (g + m) * 255, (b + m) * 255 };
}

/* Cada nivel tiene parámetros propios: no hay dos iguales */
static LevelParams params_for(int level) {
    float d = (float)level / (NUM_LEVELS - 1);
    LevelParams p;
    p.step      = 30.0f + d * 60.0f;
    p.flat      = 0.55f - d * 0.30f;
    p.ramp_h    = 40.0f + d * 70.0f;
    p.ramp_freq = 0.015f + (level % 5) * 0.008f + d * 0.02f;
    p.n_ramps   = 1 + (level % 6);
    p.n_spikes  = 3 + (level * 7) % 10;
    return p;
}

static void build_level(int level) {
    LevelParams p = params_for(level);
    seed_state = 1000u + (unsigned)level * 7919u;
    level_time = 0;

    /* terreno */
    float h = 300.0f;
    terrain[0] = h;
    for (int i = 1; i < LEVEL_POINTS; i++) {
        int r = rnd() % 100;
        float delta = 0.0f;
        if (i < 6 || r < p.flat * 100) delta = 0.0f;
        else if (r < 75)               delta = p.step * 0.5f;
        else                           delta = -p.step * 0.5f;
        h += delta;
        if (h < 140.0f) h = 140.0f;
        if (h > 390.0f) h = 390.0f;
        terrain[i] = h;
    }

    /* rampas que se mueven (posiciones repartidas por el nivel) */
    n_ramps = p.n_ramps;
    float span = LEVEL_POINTS * POINT_STEP;
    for (int i = 0; i < n_ramps; i++) {
        float jitter = (rnd() % 100) * 0.8f;
        ramps[i].x     = 500.0f + (span - 800.0f) * (i + 1) / (n_ramps + 1) + jitter;
        ramps[i].w     = RAMP_W;
        ramps[i].h     = p.ramp_h;
        ramps[i].freq  = p.ramp_freq;
        ramps[i].phase = (rnd() % 628) * 0.01f;
    }

    /* pinchos en el suelo, después de la salida de la línea */
    n_spikes = p.n_spikes;
    for (int i = 0; i < n_spikes; i++) {
        spikes[i].x = 600.0f + (rnd() % (int)(span - 1000.0f));
    }

    /* colores únicos por nivel */
    float hue = (float)((level * 37) % 360);
    sky_top  = hsv(hue, 0.55f, 0.95f);
    sky_bot  = hsv(fmodf(hue + 40, 360), 0.35f, 0.75f);
    ground_col = hsv(fmodf(hue + 120, 360), 0.60f, 0.55f);
    ramp_col   = hsv(fmodf(hue + 200, 360), 0.70f, 0.90f);
}

static float base_at(float x) {
    int i = (int)(x / POINT_STEP);
    if (i < 0) return terrain[0];
    if (i >= LEVEL_POINTS - 1) return terrain[LEVEL_POINTS - 1];
    float t = (x - i * POINT_STEP) / POINT_STEP;
    return terrain[i] + (terrain[i + 1] - terrain[i]) * t;
}

/* suelo final: terreno + rampas en movimiento */
static float ground_at(float x) {
    float g = base_at(x);
    for (int i = 0; i < n_ramps; i++) {
        Ramp *r = &ramps[i];
        if (x < r->x || x > r->x + r->w) continue;
        float t   = (x - r->x) / r->w;
        float cur = r->h * (0.5f + 0.5f * sinf(level_time * r->freq + r->phase));
        float top = base_at(r->x) + cur * t;
        if (top > g) g = top;
    }
    return g;
}

/* ---------- moto ---------- */
typedef struct { float ox, oy, comp, comp_vel; } Wheel;
typedef struct { float x, y, vx, vy, angle, ang_vel; Wheel front, rear; } Bike;

static void bike_reset(Bike *b) {
    b->x = 100; b->y = 200; b->vx = 0; b->vy = 0;
    b->angle = 0; b->ang_vel = 0;
    b->rear  = (Wheel){ REAR_AX,  AXLE_Y, 0, 0 };
    b->front = (Wheel){ FRONT_AX, AXLE_Y, 0, 0 };
}

static void update_wheel(Bike *b, Wheel *w) {
    float wx = b->x + w->ox;
    float wy = b->y + w->oy + w->comp;
    float pen = (wy + WHEEL_R) - ground_at(wx);
    if (pen > 0) {
        w->comp_vel += -pen * SUSP_K;
        w->comp_vel *= (1.0f - SUSP_DAMP);
        w->comp += w->comp_vel;
        b->y -= pen * 0.5f;
        b->vy *= 0.6f;
        b->vx *= 0.995f;
    } else {
        w->comp_vel *= 0.9f;
        w->comp += w->comp_vel;
    }
    if (w->comp < 0) w->comp = 0;
    if (w->comp > SUSP_MAX) w->comp = SUSP_MAX;
}

static void bike_update(Bike *b) {
    if (b->vx < MAX_SPEED) b->vx += ACCEL;
    b->vy += GRAVITY;
    b->x  += b->vx;
    b->y  += b->vy;
    update_wheel(b, &b->rear);
    update_wheel(b, &b->front);
    float target = atan2f(
        (b->front.oy + b->front.comp) - (b->rear.oy + b->rear.comp),
        b->front.ox - b->rear.ox);
    b->ang_vel += (target - b->angle) * 0.08f;
    b->ang_vel *= 0.85f;
    b->angle   += b->ang_vel;
}

/* pinchos: si una rueda toca la punta, se pierde */
static int hit_spike(const Bike *b) {
    float wx = b->x + b->rear.ox;
    float wy = b->y + b->rear.oy + b->rear.comp + WHEEL_R;
    for (int i = 0; i < n_spikes; i++) {
        if (fabsf(wx - spikes[i].x) < 16.0f && wy > ground_at(spikes[i].x) - 8.0f)
            return 1;
    }
    return 0;
}

/* ---------- humo de escape ---------- */
#define MAX_PARTICLES 48
typedef struct { float x, y, vx, vy, life; int active; } Particle;
static Particle smoke[MAX_PARTICLES];

static void smoke_spawn(float x, float y) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (smoke[i].active) continue;
        smoke[i] = (Particle){ x, y,
            -1.0f - (rnd() % 100) * 0.01f,
            -0.4f - (rnd() % 50) * 0.01f,
            1.0f, 1 };
        return;
    }
}

static void smoke_update(void) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (!smoke[i].active) continue;
        smoke[i].x += smoke[i].vx;
        smoke[i].y += smoke[i].vy;
        smoke[i].life -= 0.03f;
        if (smoke[i].life <= 0) smoke[i].active = 0;
    }
}

/* ---------- dibujo ---------- */
static void draw_wheel(GSGLOBAL *gs, float cx, float cy, float spin) {
    const int seg = 16;
    for (int i = 0; i < seg; i++) {
        float a1 = i * 2.0f * M_PI / seg, a2 = (i + 1) * 2.0f * M_PI / seg;
        gsKit_prim_triangle(gs,
            cx, cy,
            cx + cosf(a1) * WHEEL_R, cy + sinf(a1) * WHEEL_R,
            cx + cosf(a2) * WHEEL_R, cy + sinf(a2) * WHEEL_R,
            1, GS_SETREG_RGBAQ(12, 12, 12, 0x80, 0));
    }
    for (int i = 0; i < 8; i++) {
        float a = spin + i * (2.0f * M_PI / 8);
        gsKit_prim_line(gs, cx, cy,
            cx + cosf(a) * (WHEEL_R - 3), cy + sinf(a) * (WHEEL_R - 3),
            1, GS_SETREG_RGBAQ(170, 170, 170, 0x80, 0));
    }
}

static void draw_background(GSGLOBAL *gs) {
    gsKit_prim_sprite(gs, 0, 0, SCREEN_W, SCREEN_H * 0.6f, 0,
        GS_SETREG_RGBAQ(sky_top.r, sky_top.g, sky_top.b, 0x80, 0));
    gsKit_prim_sprite(gs, 0, SCREEN_H * 0.6f, SCREEN_W, SCREEN_H, 0,
        GS_SETREG_RGBAQ(sky_bot.r, sky_bot.g, sky_bot.b, 0x80, 0));
}

static int on_ramp(float x) {
    for (int i = 0; i < n_ramps; i++)
        if (x >= ramps[i].x && x <= ramps[i].x + ramps[i].w) return 1;
    return 0;
}

static void draw_terrain(GSGLOBAL *gs, float cam_x) {
    for (float x = 0; x < SCREEN_W + POINT_STEP; x += 8) {
        float wx = cam_x + x;
        float y0 = ground_at(wx);
        float y1 = ground_at(wx + 8);
        Color3 c = on_ramp(wx) ? ramp_col : ground_col;
        gsKit_prim_line(gs, x, y0, x + 8, y1, 2,
            GS_SETREG_RGBAQ(c.r, c.g, c.b, 0x80, 0));
    }
}

static void draw_spikes(GSGLOBAL *gs, float cam_x) {
    for (int i = 0; i < n_spikes; i++) {
        float sx = spikes[i].x - cam_x;
        if (sx < -20 || sx > SCREEN_W + 20) continue;
        float gy = ground_at(spikes[i].x);
        gsKit_prim_triangle(gs,
            sx - 10, gy, sx + 10, gy, sx, gy - 22, 3,
            GS_SETREG_RGBAQ(220, 220, 230, 0x80, 0));
    }
}

static void draw_bike(GSGLOBAL *gs, Bike *b, float cam_x, float spin) {
    float sx = b->x - cam_x;
    /* TODO: sprite PNG con gsKit_prim_sprite_texture (cargado en main) */
    gsKit_prim_sprite(gs, sx - SPR_W / 2, b->y - SPR_H / 2 - 20,
                      sx + SPR_W / 2, b->y + SPR_H / 2 - 20, 3,
                      GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0));
    draw_wheel(gs, sx + b->rear.ox,  b->y + b->rear.oy  + b->rear.comp  + WHEEL_R, spin);
    draw_wheel(gs, sx + b->front.ox, b->y + b->front.oy + b->front.comp + WHEEL_R, spin);
}

static void smoke_draw(GSGLOBAL *gs, float cam_x) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (!smoke[i].active) continue;
        unsigned char a = (unsigned char)(smoke[i].life * 120);
        float sx = smoke[i].x - cam_x;
        float r = 6.0f + (1.0f - smoke[i].life) * 8.0f;
        gsKit_prim_sprite(gs, sx - r, smoke[i].y - r, sx + r, smoke[i].y + r, 4,
            GS_SETREG_RGBAQ(200, 200, 200, a, 0));
    }
}

int main(void) {
    GSGLOBAL *gs = gsKit_init_global();
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STD_OFF,
                D_CTRL_RCYC_OFF, D_CTRL_STD_OFF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
    gsKit_init_screen(gs);
    gsKit_set_test(gs, GS_ZTEST_OFF);

    int level = 0;
    build_level(level);
    Bike bike;
    bike_reset(&bike);
    float spin = 0;

    while (1) {
        level_time += 1.0f;
        bike_update(&bike);
        spin += bike.vx / WHEEL_R;

        if (bike.vx < MAX_SPEED * 0.9f && (rnd() % 3) == 0)
            smoke_spawn(bike.x - SPR_W / 2 + 30, bike.y + 12);
        smoke_update();

        /* caída: pinchos o dar vuelta -> reinicia el nivel */
        if (fabsf(bike.angle) > CRASH_ANG || hit_spike(&bike)) {
            bike_reset(&bike);
        }

        /* llegada: siguiente nivel (30 en total, cada uno distinto) */
        if (bike.x > (LEVEL_POINTS - 3) * POINT_STEP) {
            level = (level + 1) % NUM_LEVELS;
            build_level(level);
            bike_reset(&bike);
        }

        float cam_x = bike.x - 150.0f;

        gsKit_clear(gs, GS_SETREG_RGBAQ(0, 0, 0, 0x00, 0));
        draw_background(gs);
        draw_terrain(gs, cam_x);
        draw_spikes(gs, cam_x);
        smoke_draw(gs, cam_x);
        draw_bike(gs, &bike, cam_x, spin);
        gsKit_queue_exec(gs);
        gsKit_sync_flip(gs);
    }
    return 0;
}
