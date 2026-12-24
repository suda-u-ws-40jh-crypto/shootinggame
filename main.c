#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WIN_W 480
#define WIN_H 640
#define TIMER_ID 1
#define PI 3.14159265f

#define MAX_BULLETS   64
#define MAX_EBULLETS  128
#define MAX_ENEMIES   32
#define MAX_ITEMS     12
#define MAX_PARTICLES 120
#define MAX_STARS     70

enum GameState {
    STATE_TITLE = 0,
    STATE_PLAYING = 1,
    STATE_PAUSED = 2,
    STATE_GAMEOVER = 3
};

typedef struct {
    int active;
    float x, y, vx, vy;
} Bullet;

typedef struct {
    int active;
    int type;       /* 0: Scout, 1: Wave, 2: Heavy */
    int hp;
    int maxHp;
    int fireTimer;
    float x, y, baseX, vy, phase, radius;
} Enemy;

typedef struct {
    int active;
    int type;       /* 0: Power('P'), 1: Heal('H') */
    float x, y, vy;
} Item;

typedef struct {
    int active;
    int life, maxLife;
    float x, y, vx, vy;
    COLORREF color;
} Particle;

typedef struct {
    float x, y, speed;
    int size;
    COLORREF color;
} Star;

/* GDI resources */
static HDC g_memDC = NULL;
static HBITMAP g_memBmp = NULL;
static HBITMAP g_oldBmp = NULL;
static HFONT g_fontLarge = NULL;
static HFONT g_fontMid = NULL;
static HFONT g_fontSmall = NULL;

/* Input & game state */
static unsigned char g_keys[256];
static int g_state = STATE_TITLE;
static int g_frame = 0;

static float g_playerX = WIN_W / 2.0f;
static float g_playerY = WIN_H - 80.0f;
static int g_hp = 3;
static int g_weaponLv = 1;
static int g_invTimer = 0;
static int g_shotCooldown = 0;

static int g_score = 0;
static int g_highScore = 0;
static int g_wave = 1;
static int g_spawnTimer = 30;

static Bullet   g_bullets[MAX_BULLETS];
static Bullet   g_ebullets[MAX_EBULLETS];
static Enemy    g_enemies[MAX_ENEMIES];
static Item     g_items[MAX_ITEMS];
static Particle g_particles[MAX_PARTICLES];
static Star     g_stars[MAX_STARS];

static void load_highscore(void) {
    FILE *fp = fopen("highscore.dat", "r");
    if (fp) {
        int val = 0;
        if (fscanf(fp, "%d", &val) == 1 && val >= 0) {
            g_highScore = val;
        }
        fclose(fp);
    }
}

static void save_highscore(void) {
    FILE *fp = fopen("highscore.dat", "w");
    if (fp) {
        fprintf(fp, "%d\n", g_highScore);
        fclose(fp);
    }
}

static void add_score(int pts) {
    g_score += pts;
    if (g_score > g_highScore) {
        g_highScore = g_score;
    }
}

static void init_stars(void) {
    int i;
    for (i = 0; i < MAX_STARS; i++) {
        int layer = rand() % 3;
        g_stars[i].x = (float)(rand() % WIN_W);
        g_stars[i].y = (float)(rand() % WIN_H);
        if (layer == 0) {
            g_stars[i].speed = 0.8f;
            g_stars[i].size = 1;
            g_stars[i].color = RGB(90, 100, 140);
        } else if (layer == 1) {
            g_stars[i].speed = 1.8f;
            g_stars[i].size = 2;
            g_stars[i].color = RGB(150, 170, 220);
        } else {
            g_stars[i].speed = 3.2f;
            g_stars[i].size = 2;
            g_stars[i].color = RGB(230, 240, 255);
        }
    }
}

static void start_game(void) {
    memset(g_bullets, 0, sizeof(g_bullets));
    memset(g_ebullets, 0, sizeof(g_ebullets));
    memset(g_enemies, 0, sizeof(g_enemies));
    memset(g_items, 0, sizeof(g_items));
    memset(g_particles, 0, sizeof(g_particles));

    g_playerX = WIN_W / 2.0f;
    g_playerY = WIN_H - 80.0f;
    g_hp = 3;
    g_weaponLv = 1;
    g_invTimer = 60;
    g_shotCooldown = 8;
    g_score = 0;
    g_wave = 1;
    g_spawnTimer = 30;
    g_state = STATE_PLAYING;
}

static void spawn_explosion(float x, float y, int count, COLORREF color) {
    int spawned = 0;
    int i;
    for (i = 0; i < MAX_PARTICLES && spawned < count; i++) {
        if (!g_particles[i].active) {
            float angle = ((float)(rand() % 628) / 100.0f);
            float spd = 1.2f + ((float)(rand() % 35) / 10.0f);
            g_particles[i].active = 1;
            g_particles[i].x = x;
            g_particles[i].y = y;
            g_particles[i].vx = cosf(angle) * spd;
            g_particles[i].vy = sinf(angle) * spd;
            g_particles[i].maxLife = 16 + (rand() % 18);
            g_particles[i].life = g_particles[i].maxLife;
            g_particles[i].color = color;
            spawned++;
        }
    }
}

static void spawn_pbullet(float x, float y, float vx, float vy) {
    int i;
    for (i = 0; i < MAX_BULLETS; i++) {
        if (!g_bullets[i].active) {
            g_bullets[i].active = 1;
            g_bullets[i].x = x;
            g_bullets[i].y = y;
            g_bullets[i].vx = vx;
            g_bullets[i].vy = vy;
            return;
        }
    }
}

static void spawn_ebullet(float x, float y, float vx, float vy) {
    int i;
    for (i = 0; i < MAX_EBULLETS; i++) {
        if (!g_ebullets[i].active) {
            g_ebullets[i].active = 1;
            g_ebullets[i].x = x;
            g_ebullets[i].y = y;
            g_ebullets[i].vx = vx;
            g_ebullets[i].vy = vy;
            return;
        }
    }
}

static void spawn_item(float x, float y, int type) {
    int i;
    for (i = 0; i < MAX_ITEMS; i++) {
        if (!g_items[i].active) {
            g_items[i].active = 1;
            g_items[i].type = type;
            g_items[i].x = x;
            g_items[i].y = y;
            g_items[i].vy = 2.0f;
            return;
        }
    }
}

static void spawn_enemy(void) {
    int i;
    for (i = 0; i < MAX_ENEMIES; i++) {
        if (!g_enemies[i].active) {
            int r = rand() % 100;
            int type = 0;
            if (g_wave >= 2 && r < 12 + g_wave * 2) {
                type = 2;
            } else if (r < 50) {
                type = 1;
            }

            g_enemies[i].active = 1;
            g_enemies[i].type = type;
            g_enemies[i].x = (float)(34 + rand() % (WIN_W - 68));
            g_enemies[i].y = -30.0f;
            g_enemies[i].baseX = g_enemies[i].x;
            g_enemies[i].phase = (float)(rand() % 628) / 100.0f;

            if (type == 0) {
                g_enemies[i].maxHp = 1;
                g_enemies[i].radius = 15.0f;
                g_enemies[i].vy = 2.4f + g_wave * 0.22f;
                g_enemies[i].fireTimer = 45 + (rand() % 60);
            } else if (type == 1) {
                g_enemies[i].maxHp = 2;
                g_enemies[i].radius = 16.0f;
                g_enemies[i].vy = 2.0f + g_wave * 0.18f;
                g_enemies[i].fireTimer = 50 + (rand() % 55);
            } else {
                g_enemies[i].maxHp = 5 + (g_wave / 3);
                g_enemies[i].radius = 24.0f;
                g_enemies[i].vy = 1.15f + g_wave * 0.08f;
                g_enemies[i].fireTimer = 55 + (rand() % 45);
            }
            g_enemies[i].hp = g_enemies[i].maxHp;
            return;
        }
    }
}

static void damage_player(void) {
    if (g_invTimer > 0) return;

    g_hp--;
    g_invTimer = 90;
    if (g_weaponLv > 1) {
        g_weaponLv--;
    }
    spawn_explosion(g_playerX, g_playerY, 22, RGB(120, 220, 255));

    if (g_hp <= 0) {
        g_hp = 0;
        g_state = STATE_GAMEOVER;
        save_highscore();
    }
}

static void update_game(void) {
    int i, j;

    if (g_state == STATE_PAUSED) return;

    /* Starfield always scrolls for lively background */
    for (i = 0; i < MAX_STARS; i++) {
        g_stars[i].y += g_stars[i].speed;
        if (g_stars[i].y > WIN_H) {
            g_stars[i].y = -2.0f;
            g_stars[i].x = (float)(rand() % WIN_W);
        }
    }

    if (g_state != STATE_PLAYING) return;

    g_frame++;

    /* Player movement */
    {
        float speed = 5.0f;
        float dx = 0.0f;
        float dy = 0.0f;
        if (g_keys[VK_LEFT]  || g_keys['A']) dx -= 1.0f;
        if (g_keys[VK_RIGHT] || g_keys['D']) dx += 1.0f;
        if (g_keys[VK_UP]    || g_keys['W']) dy -= 1.0f;
        if (g_keys[VK_DOWN]  || g_keys['S']) dy += 1.0f;

        if (dx != 0.0f && dy != 0.0f) {
            dx *= 0.7071f;
            dy *= 0.7071f;
        }

        g_playerX += dx * speed;
        g_playerY += dy * speed;

        if (g_playerX < 20.0f) g_playerX = 20.0f;
        if (g_playerX > WIN_W - 20.0f) g_playerX = WIN_W - 20.0f;
        if (g_playerY < 56.0f) g_playerY = 56.0f;
        if (g_playerY > WIN_H - 26.0f) g_playerY = WIN_H - 26.0f;
    }

    /* Player shooting */
    if (g_invTimer > 0) g_invTimer--;
    if (g_shotCooldown > 0) g_shotCooldown--;

    if ((g_keys[VK_SPACE] || g_keys['Z']) && g_shotCooldown <= 0) {
        if (g_weaponLv == 1) {
            spawn_pbullet(g_playerX, g_playerY - 18.0f, 0.0f, -11.0f);
            g_shotCooldown = 8;
        } else if (g_weaponLv == 2) {
            spawn_pbullet(g_playerX - 10.0f, g_playerY - 14.0f, 0.0f, -11.0f);
            spawn_pbullet(g_playerX + 10.0f, g_playerY - 14.0f, 0.0f, -11.0f);
            g_shotCooldown = 7;
        } else {
            spawn_pbullet(g_playerX, g_playerY - 18.0f, 0.0f, -11.5f);
            spawn_pbullet(g_playerX - 12.0f, g_playerY - 12.0f, -2.2f, -11.0f);
            spawn_pbullet(g_playerX + 12.0f, g_playerY - 12.0f,  2.2f, -11.0f);
            g_shotCooldown = 7;
        }
    }

    /* Wave & enemy spawning */
    g_wave = 1 + (g_score / 1500);
    if (g_wave > 10) g_wave = 10;

    g_spawnTimer--;
    if (g_spawnTimer <= 0) {
        int baseInterval = 52 - g_wave * 4;
        if (baseInterval < 16) baseInterval = 16;
        spawn_enemy();
        g_spawnTimer = baseInterval + (rand() % 14);
    }

    /* Update player bullets */
    for (i = 0; i < MAX_BULLETS; i++) {
        if (!g_bullets[i].active) continue;
        g_bullets[i].x += g_bullets[i].vx;
        g_bullets[i].y += g_bullets[i].vy;
        if (g_bullets[i].y < -20.0f || g_bullets[i].x < -20.0f || g_bullets[i].x > WIN_W + 20.0f) {
            g_bullets[i].active = 0;
        }
    }

    /* Update enemies & collisions */
    for (i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &g_enemies[i];
        if (!e->active) continue;

        if (e->type == 1) {
            e->x = e->baseX + sinf(e->phase) * 58.0f;
            e->phase += 0.05f;
            if (e->x < 24.0f) e->x = 24.0f;
            if (e->x > WIN_W - 24.0f) e->x = WIN_W - 24.0f;
        }
        e->y += e->vy;

        if (e->y > WIN_H + 40.0f) {
            e->active = 0;
            continue;
        }

        /* Enemy firing */
        e->fireTimer--;
        if (e->fireTimer <= 0 && e->y > 24.0f && e->y < WIN_H - 120.0f) {
            float spd = 3.8f + g_wave * 0.18f;
            if (e->type == 0) {
                spawn_ebullet(e->x, e->y + 14.0f, 0.0f, spd + 0.4f);
                e->fireTimer = 75 + (rand() % 45);
            } else if (e->type == 1) {
                float adx = g_playerX - e->x;
                float ady = g_playerY - e->y;
                float len = sqrtf(adx * adx + ady * ady);
                if (len > 1.0f) {
                    spawn_ebullet(e->x, e->y + 14.0f, (adx / len) * spd, (ady / len) * spd);
                }
                e->fireTimer = 70 + (rand() % 40);
            } else {
                spawn_ebullet(e->x, e->y + 18.0f, -1.6f, spd - 0.3f);
                spawn_ebullet(e->x, e->y + 18.0f,  0.0f, spd + 0.1f);
                spawn_ebullet(e->x, e->y + 18.0f,  1.6f, spd - 0.3f);
                e->fireTimer = 65 + (rand() % 35);
            }
        }

        /* Hit by player bullets */
        for (j = 0; j < MAX_BULLETS; j++) {
            float dx, dy, hitR;
            if (!g_bullets[j].active) continue;
            dx = g_bullets[j].x - e->x;
            dy = g_bullets[j].y - e->y;
            hitR = e->radius + 6.0f;
            if (dx * dx + dy * dy <= hitR * hitR) {
                g_bullets[j].active = 0;
                e->hp--;
                spawn_explosion(g_bullets[j].x, g_bullets[j].y, 3, RGB(255, 230, 120));

                if (e->hp <= 0) {
                    int dropRoll = rand() % 100;
                    e->active = 0;
                    if (e->type == 0) {
                        add_score(100);
                        spawn_explosion(e->x, e->y, 14, RGB(255, 130, 80));
                    } else if (e->type == 1) {
                        add_score(200);
                        spawn_explosion(e->x, e->y, 16, RGB(220, 120, 255));
                    } else {
                        add_score(500);
                        spawn_explosion(e->x, e->y, 26, RGB(255, 190, 60));
                    }

                    if ((e->type == 2 && dropRoll < 45) || (e->type != 2 && dropRoll < 12)) {
                        int itemType = (rand() % 100 < 65) ? 0 : 1;
                        spawn_item(e->x, e->y, itemType);
                    }
                    break;
                }
            }
        }

        /* Collide with player body */
        if (e->active && g_invTimer == 0) {
            float dx = g_playerX - e->x;
            float dy = g_playerY - e->y;
            float hitR = e->radius + 8.0f;
            if (dx * dx + dy * dy <= hitR * hitR) {
                damage_player();
                if (e->type != 2) {
                    e->active = 0;
                    spawn_explosion(e->x, e->y, 12, RGB(255, 130, 80));
                } else {
                    e->hp -= 2;
                    if (e->hp <= 0) {
                        e->active = 0;
                        spawn_explosion(e->x, e->y, 22, RGB(255, 190, 60));
                    }
                }
            }
        }
    }

    /* Update enemy bullets */
    for (i = 0; i < MAX_EBULLETS; i++) {
        Bullet *b = &g_ebullets[i];
        if (!b->active) continue;
        b->x += b->vx;
        b->y += b->vy;
        if (b->y < -20.0f || b->y > WIN_H + 20.0f || b->x < -20.0f || b->x > WIN_W + 20.0f) {
            b->active = 0;
            continue;
        }
        if (g_invTimer == 0) {
            float dx = g_playerX - b->x;
            float dy = g_playerY - b->y;
            if (dx * dx + dy * dy <= 9.0f * 9.0f) {
                b->active = 0;
                damage_player();
            }
        }
    }

    /* Update items */
    for (i = 0; i < MAX_ITEMS; i++) {
        Item *it = &g_items[i];
        if (!it->active) continue;
        it->y += it->vy;
        if (it->y > WIN_H + 20.0f) {
            it->active = 0;
            continue;
        }
        {
            float dx = g_playerX - it->x;
            float dy = g_playerY - it->y;
            if (dx * dx + dy * dy <= 26.0f * 26.0f) {
                it->active = 0;
                if (it->type == 0) {
                    if (g_weaponLv < 3) g_weaponLv++;
                    else add_score(200);
                    spawn_explosion(it->x, it->y, 8, RGB(255, 230, 80));
                } else {
                    if (g_hp < 3) g_hp++;
                    else add_score(200);
                    spawn_explosion(it->x, it->y, 8, RGB(90, 255, 130));
                }
            }
        }
    }

    /* Update particles */
    for (i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &g_particles[i];
        if (!p->active) continue;
        p->x += p->vx;
        p->y += p->vy;
        p->life--;
        if (p->life <= 0) {
            p->active = 0;
        }
    }
}

static void fill_rect(HDC hdc, int x, int y, int w, int h, COLORREF color) {
    RECT rc;
    rc.left = x;
    rc.top = y;
    rc.right = x + w;
    rc.bottom = y + h;
    SetBkColor(hdc, color);
    ExtTextOutA(hdc, 0, 0, ETO_OPAQUE, &rc, NULL, 0, NULL);
}

static void draw_circle(HDC hdc, int cx, int cy, int r, COLORREF fill, COLORREF border) {
    SelectObject(hdc, GetStockObject(DC_BRUSH));
    SetDCBrushColor(hdc, fill);
    if (border == CLR_NONE) {
        SelectObject(hdc, GetStockObject(NULL_PEN));
    } else {
        SelectObject(hdc, GetStockObject(DC_PEN));
        SetDCPenColor(hdc, border);
    }
    Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
}

static void draw_text_centered(HDC hdc, HFONT font, int y, const char *text, COLORREF color) {
    RECT rc;
    rc.left = 0;
    rc.top = y;
    rc.right = WIN_W;
    rc.bottom = y + 60;
    SelectObject(hdc, font);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextA(hdc, text, -1, &rc, DT_CENTER | DT_SINGLELINE | DT_NOCLIP);
}

static void draw_game(HDC hdc) {
    int i;
    char buf[128];

    /* Background */
    fill_rect(hdc, 0, 0, WIN_W, WIN_H, RGB(10, 12, 26));

    /* Stars */
    for (i = 0; i < MAX_STARS; i++) {
        fill_rect(hdc, (int)g_stars[i].x, (int)g_stars[i].y,
                  g_stars[i].size, g_stars[i].size, g_stars[i].color);
    }

    if (g_state != STATE_TITLE) {
        /* Items */
        for (i = 0; i < MAX_ITEMS; i++) {
            Item *it = &g_items[i];
            RECT rc;
            if (!it->active) continue;
            draw_circle(hdc, (int)it->x, (int)it->y, 12,
                        it->type == 0 ? RGB(230, 180, 20) : RGB(40, 200, 90),
                        RGB(255, 255, 255));
            rc.left = (int)it->x - 12;
            rc.top = (int)it->y - 9;
            rc.right = (int)it->x + 12;
            rc.bottom = (int)it->y + 12;
            SelectObject(hdc, g_fontSmall);
            SetTextColor(hdc, RGB(10, 10, 20));
            SetBkMode(hdc, TRANSPARENT);
            DrawTextA(hdc, it->type == 0 ? "P" : "H", 1, &rc, DT_CENTER | DT_SINGLELINE | DT_NOCLIP);
        }

        /* Player bullets */
        for (i = 0; i < MAX_BULLETS; i++) {
            if (!g_bullets[i].active) continue;
            fill_rect(hdc, (int)g_bullets[i].x - 2, (int)g_bullets[i].y - 8, 5, 16, RGB(100, 240, 255));
            fill_rect(hdc, (int)g_bullets[i].x - 1, (int)g_bullets[i].y - 6, 3, 12, RGB(240, 255, 255));
        }

        /* Enemies */
        for (i = 0; i < MAX_ENEMIES; i++) {
            Enemy *e = &g_enemies[i];
            int ex, ey;
            if (!e->active) continue;
            ex = (int)e->x;
            ey = (int)e->y;

            SelectObject(hdc, GetStockObject(DC_BRUSH));
            SelectObject(hdc, GetStockObject(DC_PEN));

            if (e->type == 0) {
                POINT pts[3] = {
                    { ex, ey + 15 },
                    { ex - 14, ey - 12 },
                    { ex + 14, ey - 12 }
                };
                SetDCBrushColor(hdc, RGB(230, 75, 70));
                SetDCPenColor(hdc, RGB(255, 170, 140));
                Polygon(hdc, pts, 3);
            } else if (e->type == 1) {
                POINT pts[4] = {
                    { ex, ey + 16 },
                    { ex - 17, ey - 2 },
                    { ex, ey - 15 },
                    { ex + 17, ey - 2 }
                };
                SetDCBrushColor(hdc, RGB(190, 70, 235));
                SetDCPenColor(hdc, RGB(240, 180, 255));
                Polygon(hdc, pts, 4);
            } else {
                POINT pts[6] = {
                    { ex - 22, ey - 18 },
                    { ex + 22, ey - 18 },
                    { ex + 26, ey + 6 },
                    { ex + 10, ey + 20 },
                    { ex - 10, ey + 20 },
                    { ex - 26, ey + 6 }
                };
                int barW;
                SetDCBrushColor(hdc, RGB(180, 50, 55));
                SetDCPenColor(hdc, RGB(255, 200, 90));
                Polygon(hdc, pts, 6);

                /* Heavy enemy HP bar */
                barW = (int)(40.0f * ((float)e->hp / (float)e->maxHp));
                fill_rect(hdc, ex - 20, ey - 26, 40, 4, RGB(60, 30, 30));
                fill_rect(hdc, ex - 20, ey - 26, barW, 4, RGB(255, 200, 70));
            }
        }

        /* Enemy bullets */
        for (i = 0; i < MAX_EBULLETS; i++) {
            if (!g_ebullets[i].active) continue;
            draw_circle(hdc, (int)g_ebullets[i].x, (int)g_ebullets[i].y, 6,
                        RGB(255, 90, 60), CLR_NONE);
            draw_circle(hdc, (int)g_ebullets[i].x, (int)g_ebullets[i].y, 3,
                        RGB(255, 245, 210), CLR_NONE);
        }

        /* Player ship */
        if (g_hp > 0 && !(g_invTimer > 0 && (g_invTimer / 4) % 2 == 0)) {
            int px = (int)g_playerX;
            int py = (int)g_playerY;
            int flame = 16 + (g_frame % 6) * 2;
            POINT thr[3] = {
                { px - 6, py + 12 },
                { px + 6, py + 12 },
                { px, py + 12 + flame }
            };
            POINT wing[3] = {
                { px, py - 20 },
                { px - 18, py + 14 },
                { px + 18, py + 14 }
            };
            POINT body[3] = {
                { px, py - 18 },
                { px - 8, py + 12 },
                { px + 8, py + 12 }
            };

            SelectObject(hdc, GetStockObject(NULL_PEN));
            SelectObject(hdc, GetStockObject(DC_BRUSH));

            SetDCBrushColor(hdc, RGB(255, 160, 40));
            Polygon(hdc, thr, 3);

            SelectObject(hdc, GetStockObject(DC_PEN));
            SetDCBrushColor(hdc, RGB(215, 235, 255));
            SetDCPenColor(hdc, RGB(80, 180, 255));
            Polygon(hdc, wing, 3);

            SelectObject(hdc, GetStockObject(NULL_PEN));
            SetDCBrushColor(hdc, RGB(50, 175, 255));
            Polygon(hdc, body, 3);
        }

        /* Particles */
        for (i = 0; i < MAX_PARTICLES; i++) {
            Particle *p = &g_particles[i];
            int sz;
            if (!p->active) continue;
            sz = 2 + (p->life * 3) / p->maxLife;
            fill_rect(hdc, (int)p->x - sz / 2, (int)p->y - sz / 2, sz, sz, p->color);
        }
    }

    /* HUD Bar */
    fill_rect(hdc, 0, 0, WIN_W, 38, RGB(18, 22, 46));
    fill_rect(hdc, 0, 38, WIN_W, 2, RGB(60, 95, 170));

    SelectObject(hdc, g_fontSmall);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(230, 240, 255));
    snprintf(buf, sizeof(buf), "SCORE:%06d   HIGH:%06d   W:%d   LV:%d",
             g_score, g_highScore, g_wave, g_weaponLv);
    TextOutA(hdc, 12, 11, buf, (int)strlen(buf));

    /* HP indicators */
    for (i = 0; i < 3; i++) {
        fill_rect(hdc, WIN_W - 76 + i * 22, 12, 15, 14,
                  i < g_hp ? RGB(70, 235, 130) : RGB(60, 45, 55));
    }

    /* Overlays */
    if (g_state == STATE_TITLE) {
        draw_text_centered(hdc, g_fontLarge, 190, "STAR BREAKER", RGB(100, 225, 255));
        draw_text_centered(hdc, g_fontMid, 275, "PRESS ENTER / SPACE", RGB(255, 240, 120));
        draw_text_centered(hdc, g_fontSmall, 355, "MOVE: ARROWS / WASD", RGB(190, 205, 235));
        draw_text_centered(hdc, g_fontSmall, 380, "SHOT: SPACE / Z   PAUSE: P", RGB(190, 205, 235));
        draw_text_centered(hdc, g_fontSmall, 405, "P: POWER UP   H: RECOVER HP", RGB(190, 205, 235));
    } else if (g_state == STATE_PAUSED) {
        draw_text_centered(hdc, g_fontLarge, 270, "PAUSED", RGB(255, 240, 140));
        draw_text_centered(hdc, g_fontSmall, 330, "PRESS P / ENTER TO RESUME", RGB(210, 225, 245));
    } else if (g_state == STATE_GAMEOVER) {
        draw_text_centered(hdc, g_fontLarge, 210, "GAME OVER", RGB(255, 95, 95));
        snprintf(buf, sizeof(buf), "FINAL SCORE: %d", g_score);
        draw_text_centered(hdc, g_fontMid, 275, buf, RGB(255, 255, 255));
        snprintf(buf, sizeof(buf), "HIGH SCORE : %d", g_highScore);
        draw_text_centered(hdc, g_fontSmall, 315, buf, RGB(255, 225, 110));
        draw_text_centered(hdc, g_fontMid, 375, "PRESS ENTER / R TO RETRY", RGB(120, 235, 255));
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            HDC hdc = GetDC(hwnd);
            g_memDC = CreateCompatibleDC(hdc);
            g_memBmp = CreateCompatibleBitmap(hdc, WIN_W, WIN_H);
            g_oldBmp = (HBITMAP)SelectObject(g_memDC, g_memBmp);
            ReleaseDC(hwnd, hdc);

            g_fontLarge = CreateFontA(40, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                      ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      DEFAULT_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
            g_fontMid   = CreateFontA(22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                      ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      DEFAULT_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
            g_fontSmall = CreateFontA(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                      ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      DEFAULT_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");

            srand((unsigned int)time(NULL));
            load_highscore();
            init_stars();
            SetTimer(hwnd, TIMER_ID, 16, NULL);
            return 0;
        }
        case WM_TIMER:
            update_game();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            draw_game(g_memDC);
            BitBlt(hdc, 0, 0, WIN_W, WIN_H, g_memDC, 0, 0, SRCCOPY);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_KEYDOWN: {
            int isRepeat = ((lParam & (1 << 30)) != 0);
            if (wParam < 256) g_keys[wParam] = 1;
            if (wParam == VK_ESCAPE) {
                DestroyWindow(hwnd);
                return 0;
            }
            if (!isRepeat) {
                if (g_state == STATE_TITLE) {
                    if (wParam == VK_RETURN || wParam == VK_SPACE) {
                        start_game();
                    }
                } else if (g_state == STATE_PLAYING) {
                    if (wParam == 'P') {
                        g_state = STATE_PAUSED;
                    }
                } else if (g_state == STATE_PAUSED) {
                    if (wParam == 'P' || wParam == VK_RETURN) {
                        g_state = STATE_PLAYING;
                    }
                } else if (g_state == STATE_GAMEOVER) {
                    if (wParam == VK_RETURN || wParam == 'R') {
                        start_game();
                    }
                }
            }
            return 0;
        }
        case WM_KEYUP:
            if (wParam < 256) g_keys[wParam] = 0;
            return 0;
        case WM_KILLFOCUS:
            memset(g_keys, 0, sizeof(g_keys));
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, TIMER_ID);
            if (g_memDC) {
                if (g_oldBmp) SelectObject(g_memDC, g_oldBmp);
                if (g_memBmp) DeleteObject(g_memBmp);
                DeleteDC(g_memDC);
            }
            if (g_fontLarge) DeleteObject(g_fontLarge);
            if (g_fontMid)   DeleteObject(g_fontMid);
            if (g_fontSmall) DeleteObject(g_fontSmall);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    const char *CLASS_NAME = "StarBreakerWndClass";
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc = { 0, 0, WIN_W, WIN_H };
    WNDCLASSA wc;
    HWND hwnd;
    MSG msg;

    (void)hPrevInstance;
    (void)lpCmdLine;

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassA(&wc);

    AdjustWindowRect(&rc, style, FALSE);
    hwnd = CreateWindowA(
        CLASS_NAME,
        "STAR BREAKER - C Shooting Game",
        style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left,
        rc.bottom - rc.top,
        NULL, NULL, hInstance, NULL
    );
    if (!hwnd) return 0;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}