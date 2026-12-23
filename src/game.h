// Shared simulation state. One Game exists; the modules player/ai/fx/mission/hud each own part of its behaviour.
#pragma once
#include "audio.h"
#include "models.h"
#include "render.h"
#include "ui.h"
#include "world.h"
#include <string>

struct Input { // one frame of player intent, filled by Win32 or by the test bot
    float mx = 0, my = 0, fwd = 0, side = 0; bool fire = false, firePressed = false, ads = false, reload = false, jump = false, crouch = false, crouchPressed = false, sprint = false, use = false, usePressed = false, grenade = false, melee = false, escape = false, space = false, help = false; int weapon = -1, wheel = 0;
    float cx = 0, cy = 0; bool click = false, down = false; // menu cursor in pixels
    std::wstring typed; bool chatPressed = false; // text entry this frame, control characters included
};
// Everything difficulty changes lives in this one table.
struct Tuning { const wchar_t* name; float damage, spread, pause, notice, count, health, lion; int attackers; float grenades; int ammoPerKill; };
extern const Tuning TUNING[3];
// Rebindable actions. Codes are Win32 virtual keys; 1, 2, 4, 5 and 6 are mouse buttons.
enum Act { K_FWD, K_BACK, K_LEFT, K_RIGHT, K_FIRE, K_AIM, K_RELOAD, K_SPRINT, K_CROUCH, K_JUMP, K_RIFLE, K_PISTOL, K_SHOTGUN, K_GRENADE, K_MELEE, K_USE, K_HELP, K_CHAT, K_COUNT };
extern const wchar_t* const ACT_NAMES[K_COUNT];
std::wstring keyName(int code);
struct Settings { float sens = 1, fov = 53, volume = .8f, music = .7f; int quality = 0, level = 1, rung = 4; int key[K_COUNT]; Settings() { resetKeys(); } void resetKeys(); void bind(Act a, int code); bool keysValid() const; bool blur = true, invert = false; std::wstring name; void apply() const; void load(); void save() const; };

// ---- effects
struct Particle { vec3 p, v, c; float a = 1, size = .1f, grow = 0, life = 1, age = 0, drag = 0, grav = 0, rot = 0, spin = 0, seed = 0, gain = 1, stretch = 0; PartType type = P_SMOKE; vec3 axis{}; };
struct Debris { vec3 p, v; float ang = 0, spin = 0; vec3 axis{0, 1, 0}; float size = 1, life = 6; int kind = 0; bool rest = false; }; // 0 casing 1 shell 2 chunk 3 rifle mag 4 pistol mag
struct Flash { vec3 p, c; float r, life, age = 0; };
struct Grenade { vec3 p, v; float fuse; bool mine; float ang = 0; bool ghost = false; }; // ghost: thrown on another PC, which works out who it hurts
struct Fx {
    std::vector<Particle> parts; std::vector<Debris> debris; std::vector<Flash> flashes; std::vector<DecalGpu> decals; std::vector<Grenade> grenades; Rng rng{99}; float shake = 0, emitT = 0;
    void update(float dt); void emit(RenderScene& s);
    void impact(const Hit& h, vec3 dir, bool big = false); void sparks(vec3 p, vec3 n, int n2, float speed); void muzzle(vec3 p, vec3 dir, float size); void tracer(vec3 a, vec3 b, vec3 c); void explosion(vec3 p, float r); void dust(vec3 p, int n, float size, vec3 col); void clear();
};

// ---- actors
enum EnemyKind { E_CUSTODE, E_ASSALTATORE, E_TIRATORE, E_DRONE, E_LION };
struct Enemy {
    EnemyKind kind; vec3 p, v; float yaw = 0, hp = 100, maxHp = 100; bool alive = true; float dead = 0;
    int state = 0; float t = 0, think = 0, fireT = 0, seenT = 9; int burst = 0; bool los = false; float crouch = 0, crouchTo = 0, phase = 0, speed = 0, aim = 0, flinch = 0, flash = 0, react = 0;
    std::vector<vec3> path; size_t node = 0; vec3 goal; bool hasCover = false; vec3 coverAt; float home = 0; uint32_t id = 0; bool aware = false; float notice = 0; vec3 post;
    Pose pose; vec3 prev[J_COUNT]; bool ragdoll = false; float still = 0; uint32_t lost = 0; float laser = 0; vec3 look; float pitch = 0; int tgt = 0; vec3 netP, netV; float netYaw = 0, netAge = 0; bool puppet = false; // lost = bitmask of shot-off bones
};
struct Player {
    vec3 p, v; float yaw = 0, pitch = 0, eye = 1.65f, hp = 100, regen = 0; bool ground = true, crouch = false; float slide = 0, mantle = 0; vec3 slideDir, mantleTo, mantleFrom; float step = 0, bob = 0, land = 0;
    int weapon = 0, next = -1; int mag[W_COUNT], reserve[W_COUNT]; float fireT = 0, reload = 0, reloadLen = 1, swap = 0, ads = 0, sprint = 0, spread = 0, melee = 0, throwT = 0, bolt = 0; int grenades = 3; bool magDropped = false, magIn = false;
    float kick = 0, kickV = 0, rx = 0, ry = 0, swayX = 0, swayY = 0, roll = 0, hurt = 0; bool alive = true; vec3 view() const { return p + vec3(0, eye, 0); }
};
// Someone the machines can hunt: the local player, or a teammate or rival on another PC.
struct Target { int id = 0; vec3 p; float eye = 1.65f; bool alive = true, crouch = false; vec3 view() const { return p + vec3(0, eye, 0); } };
struct HurtArc { vec3 from; float t; };
struct Toast { std::wstring s; float t; bool gold; };
struct Subtitle { int line = -1; float t = 0, len = 0; };

enum Mode { M_MENU, M_INTRO, M_PLAY, M_DEAD, M_WIN };
enum Page { PG_MAIN, PG_SETTINGS, PG_CONTROLS, PG_PAUSE, PG_MAPS, PG_LAN, PG_CODE, PG_LOBBY };
struct Objective { std::wstring title, sub, label; vec3 mark; bool marker = false; float shown = 0; };

struct Game {
    Settings set; Mode mode = M_MENU; Page page = PG_MAIN; bool paused = false, holdout = false, quit = false, wantCursor = true; float time = 0, modeT = 0, titleT = 99, fade = 1, slow = 1;
    Player pl; std::vector<Enemy> foes; Fx fx; std::vector<bool> propDead;
    Objective obj; std::vector<Toast> toasts; Subtitle sub; std::vector<int> lineQueue; std::vector<HurtArc> arcs; float hitT = 9, killT = 9; bool hitKill = false; int combo = 0; std::wstring prompt; float promptHold = 0;
    int tut = 0; float tutT = 0, tutDone = 0, walked = 0; bool showKeys = false; int capture = -1; /* action waiting for a key, or -1 */ float safe = 0; int part = 0, stage = 0, wave = 0, kills = 0, heads = 0, shots = 0, hits = 0; float partT = 0, waveT = 0, skip = 0, rescue = 0, extract = -1; std::vector<std::pair<float, std::function<void()>>> later; RenderScene scene; bool cut = true; float menuSel = 0; uint32_t nextId = 1; float hum = 0;
    vec3 shipPos; float shipYaw = 0, shipRoll = 0; bool shipOn = false;

    void init();                                    // after the first map is built
    std::function<void(int)> travel; void useMap(int m); void mapReady(); // travel builds a map behind a loading screen
    void update(float dt, const Input& in);
    void buildScene(int w, int h);
    void hud(Ui& u, const Input& in); void alert(Enemy& e, float delay);
    // mission
    void startCampaign(); void startSurvival(int map); void beginPart(int n); void carry(int n, size_t limit); void tutorial(float dt, const Input& in); const Tuning& tune() const; void missionUpdate(float dt, const Input& in); void say(int line, bool now = false); void toast(const std::wstring& s, bool gold); void onKill(Enemy& e, bool head); void toMenu(); void resetPlayer(vec3 p, float yaw);
    // player
    void playerUpdate(float dt, const Input& in); void hurtPlayer(float dmg, vec3 from, int attacker = -1); void restock(const Input& in); int lockWeapon = -1; bool meleeOnly = false; void viewModel(); void shoot(); mat4 camera() const; float fovY() const;
    // ai
    Enemy& spawn(EnemyKind k, vec3 p, float yaw = 0); void foesUpdate(float dt); void damage(Enemy& e, float dmg, int bone, vec3 p, vec3 dir, bool blast = false); void explode(vec3 p, float r, float dmg, bool mine); void die(Enemy& e, int bone, vec3 p, vec3 dir, bool blast, bool head); void reward(Enemy& e, bool head); void puppets(float dt); std::vector<Target> targets; const Target& prey(const Enemy& e) const; void retarget(Enemy& e); int alive() const; Enemy* rayFoe(vec3 o, vec3 d, float maxT, float& t, int& bone); bool bullet(vec3 o, vec3 d, float dmg, bool tracer, vec3 from);
};
extern Game game;
void animateActor(Enemy& e, float dt); void ragdollStep(Enemy& e); void startRagdoll(Enemy& e, vec3 p, vec3 dir, bool blast); float rayActor(const Enemy& e, vec3 o, vec3 d, float maxT, int& bone); void restoreProps(Game& g); int weaponMag(int w); int weaponReserve(int w); const wchar_t* weaponName(int w); float weaponDamage(int w); Sfx weaponSfx(int w);
namespace nav { void build(); bool path(vec3 a, vec3 b, std::vector<vec3>& out); bool walkable(vec3 p); vec3 nearest(vec3 p); extern std::vector<vec3> cover; }
float groundAt(vec3 p, float step = .45f);          // highest walkable surface under p
void collide(vec3& p, float radius, float height);  // push a cylinder out of the solids
extern const wchar_t* const LINES[][2];             // speaker, text
enum Line { V_INTRO, V_START, V_CUSTODI, V_CONTI, V_ALLEY, V_DRONES, V_FLASH, V_PIAZZA, V_MARKSMAN, V_RESPOND, V_FREE, V_FREED, V_HOLD, V_HALF, V_LION, V_LIONCORE, V_LIONDOWN, V_EXTRACT, V_END, V_COUNT };
