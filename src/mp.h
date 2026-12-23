// Multiplayer session: who is in the room, what they are playing, and how the shared world stays in step.
// The host runs machines, missions and scores. Every PC moves, aims and damages on behalf of its own player only.
#pragma once
#include "game.h"
#include "net.h"

namespace mp {
enum GameMode { G_OPERATION, G_WAVES, G_CROSSFIRE, G_FFA, G_TEAMS, G_HILL, G_FLAGS, G_ARSENAL, G_COUNT };
struct ModeInfo { const wchar_t *name, *tag, *blurb; bool coop, teams; int score, minutes; };
extern const ModeInfo MODES[G_COUNT];
enum Phase { LOBBY, COUNTDOWN, LIVE, ENDED };
enum Task { T_NONE, T_RELAYS, T_ZONE, T_INTEL, T_HUNT, T_DEFEND, T_LION, T_EXTRACT };
enum Flags { F_ALIVE = 1, F_CROUCH = 2, F_AIM = 4, F_SPRINT = 8, F_USE = 16, F_SAFE = 32, F_RELOAD = 64, F_LOADED = 128 };

struct Member {
    bool used = false; std::wstring name; int team = 0; vec3 p, v; float yaw = 0, pitch = 0; int weapon = 0, flags = 0, shots = 0, ping = 0; float hp = 100; int kills = 0, deaths = 0, score = 0, rank = 0; // replicated
    vec3 netP; float netYaw = 0, netPitch = 0, age = 0; int seenShots = -1; Enemy body{}; bool posed = false, fresh = false; float ragAcc = 0, deadT = 0, revive = 0, hitFlash = 0; vec3 muzzle; // local presentation
    bool is(int f) const { return flags & f; }
};
struct Match {
    int mode = G_OPERATION, map = 0, phase = LOBBY, level = 1, machines = 0; float time = 0, phaseT = 0; int score[2] = {0, 0}, wave = 0, task = T_NONE, step = 0, stage = 0, stages = 0; float progress = 0; int carrier[2] = {-1, -1}; vec3 mark[4]; int marks = 0, winner = -1; bool won = false; uint32_t boss = 0;
    const ModeInfo& info() const { return MODES[mode]; }
};
struct ChatLine { int from; std::wstring text; float t; };
struct FeedLine { int killer, victim; bool head; float t; };

extern Match match; extern std::array<Member, net::MAX_PLAYERS> members; extern int me, attacker, myShots; // attacker: whose hit the host is applying, -1 for the local player
extern std::vector<ChatLine> chat; extern std::vector<FeedLine> feed; extern bool chatOpen; extern std::wstring chatText, roomName, notice; extern float respawnIn;
extern const vec3 COLORS[net::MAX_PLAYERS]; extern const wchar_t* const TEAM_NAMES[2];

bool inRoom(); bool playing(); bool host(); bool client(); bool coop(); bool hostile(int a, int b); vec3 colorOf(int id); int count(); int alivePlayers();
void init(); void poll(float dt);                                    // every frame, menu included
bool openRoom(); void quit(); void begin(); void setMode(int m); void setMap(int m); std::wstring waitingFor(); // names of players still loading the map
    void switchTeam(); void say(const std::wstring& s);
void update(float dt, const Input& in); Input gate(const Input& in); void deathCam(RenderScene& s); void draw(RenderScene& s);
// called by the simulation
void fillTargets(std::vector<Target>& out); vec3 eyeOf(int id);
void sendHit(const Enemy& e, float dmg, int bone, vec3 p, vec3 dir, bool blast); void foeDied(const Enemy& e, int bone, vec3 p, vec3 dir, bool blast, bool head);
void foeShot(vec3 from, vec3 dir, float dist, Sfx s); void stomp(vec3 p); void threw(const Grenade& g); void propGone(int k);
void hurt(int id, float dmg, vec3 from, int attackerId, bool head); void blast(vec3 p, float r, float dmg, bool mine); void melee(vec3 eye, vec3 dir);
int rayPlayers(vec3 o, vec3 d, float maxT, float& t, int& bone); void hitPlayer(int id, float dmg, int bone, vec3 p, vec3 dir); void localDied(int killer, vec3 from);
std::wstring taskTitle(); std::wstring taskText();
void hud(Ui& u, const Input& in); void menu(Ui& u, const Input& in);  // mphud.cpp
Mesh buildOperator(vec3 color); Mesh buildMarker(int kind, vec3 color); // models: 0 flag, 1 relay, 2 case, 3 generator
}
