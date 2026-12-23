#include "mp.h"
#include <algorithm>
using net::Reader;
using net::Writer;
namespace mp {
const ModeInfo MODES[G_COUNT] = {
    {L"Team Missions", L"Everyone together", L"Work through a string of missions as one team, then fight the lion.", true, false, 0, 0},
    {L"Survival", L"Everyone together", L"Hold out against endless waves. Revive each other. The fallen return when a wave is cleared.", true, false, 0, 0},
    {L"Players and Machines", L"Everyone for themselves", L"Fight the other players on a map full of guards. Guards score 1 or 2, players 3, the lion 15. Most points wins.", false, false, 50, 10},
    {L"Free for All", L"Everyone for themselves", L"No teams. First player to 20 kills wins.", false, false, 20, 10},
    {L"Team Deathmatch", L"Two teams", L"Orange against Blue. First team to 40 kills wins.", false, true, 40, 10},
    {L"King of the Hill", L"Two teams", L"Stand in the ring without enemies in it to score. The ring moves every 45 seconds.", false, true, 120, 12},
    {L"Capture the Flag", L"Two teams", L"Take the other team's flag and bring it to your base. Touch your own dropped flag to return it. Three captures win.", false, true, 3, 12},
    {L"Gun Game", L"Everyone for themselves", L"Every kill gives you the next weapon. The last kill must be a melee hit.", false, false, 7, 12}};
const vec3 COLORS[net::MAX_PLAYERS] = {{.96f, .62f, .16f}, {.22f, .56f, .96f}, {.90f, .24f, .22f}, {.32f, .78f, .36f}, {.74f, .40f, .92f}, {.96f, .88f, .30f}, {.22f, .82f, .82f}, {.96f, .48f, .70f}, {.62f, .84f, .24f}, {.92f, .92f, .92f}};
const wchar_t* const TEAM_NAMES[2] = {L"Orange", L"Blue"};
static const int LADDER[7] = {W_RIFLE, W_SHOTGUN, W_PISTOL, W_RIFLE, W_SHOTGUN, W_PISTOL, -1}; // Arsenal; -1 is bare hands

Match match; std::array<Member, net::MAX_PLAYERS> members; int me = 0, attacker = -1, myShots = 0; std::vector<ChatLine> chat; std::vector<FeedLine> feed; bool chatOpen = false; std::wstring chatText, roomName, notice; float respawnIn = 0;

namespace {
enum Msg : uint8_t { // C = client to host, S = host to clients
    C_HIT = 1, C_PVP, C_DIED, C_GRENADE, C_PROP, C_CHAT, C_TEAM, C_RESPAWN,
    S_ROSTER, S_BEGIN, S_SPAWN, S_HURT, S_DIE, S_SHOT, S_STOMP, S_GRENADE, S_PROP, S_CHAT, S_FEED, S_REVIVE, S_SAY, S_TOAST, S_END, S_LOBBY, S_HITOK };
bool live = false, holding = false; std::vector<std::pair<int, std::vector<uint8_t>>> held; std::function<void()> closedLater; float waited = 0; // while a map loads, what the others send waits its turn
float sendT = 0, guardT = 0, taskT = 0; Rng rng(77); vec3 deathAt, killerAt; int killedBy = -1; std::vector<int> plan; float flagHome[2] = {0, 0}; vec3 flagBase[2]; std::vector<vec3> hillSpots; int hillAt = 0; float hillT = 0; float hillAcc[2] = {0, 0}; bool lionOut = false;

constexpr int NA = std::extent_v<decltype(MapInfo::areas)>, NS = std::extent_v<decltype(MapInfo::sites)>;
const MapInfo& place() { return world.info(); }

vec3 ground(vec3 p) { return nav::nearest(p); }
float scale() { return 1.15f + .55f * float(std::max(0, count() - 1)); }
void toast(const std::wstring& s, bool gold, int to = -1) { if (to < 0 || to == me) game.toast(s, gold); if (to < 0) net::broadcast(Writer().u8(S_TOAST).u8(gold).str(s)); else if (to != me) net::send(to, Writer().u8(S_TOAST).u8(gold).str(s)); }
void speak(int line) { game.say(line); net::broadcast(Writer().u8(S_SAY).u8(line)); }
bool validId(int id) { return id >= 0 && id < net::MAX_PLAYERS && members[size_t(id)].used; }
Member& M(int id) { return members[size_t(id)]; }

void roster() { Writer w; w.u8(S_ROSTER).str(roomName).u8(match.mode).u8(match.map).u8(match.level).u8(match.machines).u8(count()); for (int i = 0; i < net::MAX_PLAYERS; i++) if (M(i).used) w.u8(i).u8(M(i).team).str(M(i).name); net::broadcast(w); }
void balance() { int n[2] = {0, 0}; for (auto& m : members) if (m.used) { m.team = n[0] <= n[1] ? 0 : 1; n[m.team]++; } }

// ---- spawning
void enter(vec3 p, float yaw) { // this PC's player takes the field
    int keep = game.pl.weapon; game.resetPlayer(p, yaw); game.pl.weapon = keep; game.mode = M_PLAY; game.modeT = 0; game.fade = .6f; game.safe = 3; respawnIn = 0; killedBy = -1; M(me).body.ragdoll = false; M(me).body.alive = true; game.lockWeapon = -1; game.meleeOnly = false; if (match.mode == G_ARSENAL) { int w = LADDER[std::clamp(M(me).rank, 0, 6)]; game.meleeOnly = w < 0; game.lockWeapon = w < 0 ? W_PISTOL : w; game.pl.weapon = game.lockWeapon; }
}
void place(int id, vec3 p, float yaw) { M(id).p = M(id).netP = p; M(id).flags |= F_ALIVE | F_SAFE; M(id).deadT = 0; M(id).revive = 0; if (id == me) enter(p, yaw); else net::send(id, Writer().u8(S_SPAWN).pos(p).ang(yaw)); }
void spawnFor(int id, bool first) {
    int best = 0; float top = -1e9f; if (first && match.info().teams) { static const int SIDE[2][5] = {{0, 9, 11, 5, 2}, {1, 4, 7, 6, 3}}; int k = 0; for (int i = 0; i < id; i++) k += M(i).used && M(i).team == M(id).team; best = SIDE[M(id).team & 1][k % 5]; }
    else if (first && match.mode != G_WAVES) { int k = 0; for (int i = 0; i < id; i++) k += M(i).used; best = (k + match.step) % 10; }
    else for (int a = 0; a < NA; a++) { float s = rng.range(0, 9); if (match.mode == G_WAVES) s -= std::fabs(len(flat(place().areas[a].p - place().centre)) - 16) * 2; for (int i = 0; i < net::MAX_PLAYERS; i++) if (i != id && M(i).used && M(i).is(F_ALIVE)) { float d = len(M(i).p - place().areas[a].p); if (hostile(i, id)) s += std::min(d, 40.f) * 1.4f - (d < 16 ? 60.f : 0.f); else s -= std::min(d, 40.f) * .5f; } for (auto& e : game.foes) if (e.alive && len(e.p - place().areas[a].p) < 15) s -= 30; if (s > top) top = s, best = a; }
    vec3 p = ground(place().areas[best].p + (first ? vec3(0) : vec3(rng.range(-1.2f, 1.2f), 0, rng.range(-1.2f, 1.2f)))); place(id, p, place().areas[best].yaw);
}
Enemy& post(EnemyKind k, vec3 at, float spread, bool aware) { vec3 best = at; float top = -1; for (int i = 0; i < 8; i++) { vec3 p = at + vec3(rng.range(-spread, spread), k == E_DRONE ? 5.f : 0.f, rng.range(-spread, spread)); if (k != E_DRONE) p = ground(p); float d = 1e9f; for (auto& m : members) if (m.used && m.is(F_ALIVE)) d = std::min(d, len(m.p - p)); if (d > 12) { best = p; break; } if (d > top) top = d, best = p; } Enemy& e = game.spawn(k, best, rng.range(-PI, PI)); if (aware) game.alert(e, rng.range(.5f, 2)); return e; }
int livingFoes() { return game.alive(); }
void squad(vec3 at, float n, bool aware, float tough) { int c = std::clamp(int(std::round(n * scale() * game.tune().count)), 1, 28 - livingFoes()); for (int i = 0; i < c; i++) { float q = rng.f(); post(q < tough * .35f ? E_DRONE : q < tough ? E_ASSALTATORE : E_CUSTODE, at, 7, aware); } }
vec3 farSpot(float minD) { vec3 best = place().sites[0]; float top = -1; for (int k = 0; k < 14; k++) { vec3 p = ground(k < NS ? place().sites[(k + rng.i(NS)) % NS] : place().areas[rng.i(NA)].p); float d = 1e9f; for (auto& m : members) if (m.used && m.is(F_ALIVE)) d = std::min(d, len(m.p - p)); if (d > minD) return p; if (d > top) top = d, best = p; } return best; }

// ---- end of a match
void finish(int winner, bool won) { if (match.phase == ENDED) return; match.phase = ENDED; match.phaseT = 0; match.winner = winner; match.won = won; net::broadcast(Writer().u8(S_END).u8(winner + 1).u8(won)); audio::play(won || winner == me ? A_CHECK : A_UIOK, .9f); }
void toLobby() { live = false; match.phase = LOBBY; match.task = T_NONE; chatOpen = false; game.toMenu(); game.page = PG_LOBBY; }
void leaders(int& id, int& best) { id = -1; best = -1; for (int i = 0; i < net::MAX_PLAYERS; i++) if (M(i).used && M(i).score > best) best = M(i).score, id = i; }
void timeUp() { if (match.info().teams) finish(match.score[0] == match.score[1] ? 9 : match.score[0] > match.score[1] ? 0 : 1, false); else { int id, b; leaders(id, b); finish(id, false); } }

// ---- missions
void startTask(int t) {
    match.task = t; match.step = 0; match.progress = 0; match.marks = 0; match.carrier[0] = match.carrier[1] = -1; taskT = 0; guardT = 6; match.boss = 0; std::array<int, NS> o; for (int k = 0; k < NS; k++) o[size_t(k)] = k; for (int k = NS - 1; k > 0; k--) std::swap(o[size_t(k)], o[size_t(rng.i(k + 1))]);
    auto far = [&](int from) { for (int k = from; k < NS; k++) { bool ok = true; for (auto& m : members) if (m.used && m.is(F_ALIVE) && len(m.p - place().sites[o[size_t(k)]]) < 14) ok = false; if (ok) { std::swap(o[size_t(from)], o[size_t(k)]); break; } } return ground(place().sites[o[size_t(from)]]); };
    if (t == T_RELAYS) { match.marks = 3; for (int k = 0; k < 3; k++) { match.mark[k] = far(k); squad(match.mark[k], 2, false, .2f); } }
    if (t == T_ZONE) { match.marks = 1; match.mark[0] = far(0); squad(match.mark[0], 3, false, .3f); }
    if (t == T_INTEL) { match.marks = 2; match.mark[0] = far(0); match.mark[1] = far(1); squad(match.mark[0], 3, false, .3f); }
    if (t == T_HUNT) { match.marks = 1; match.mark[0] = far(0); Enemy& b = post(E_ASSALTATORE, match.mark[0], 2, false); b.hp = b.maxHp = b.maxHp * (5 + 2.6f * float(count())); match.boss = b.id; squad(match.mark[0], 3, false, .4f); }
    if (t == T_DEFEND) { match.marks = 1; match.mark[0] = far(0); match.score[1] = 100; }
    if (t == T_LION) { Enemy& e = game.spawn(E_LION, place().lion.p, place().lion.yaw); e.hp = e.maxHp = e.maxHp * (1.3f + .95f * float(count() - 1)); match.boss = e.id; match.marks = 1; match.mark[0] = e.p; audio::playAt(A_ROAR, e.p + vec3(0, 2, 0), 1.6f); speak(V_LION); speak(V_LIONCORE); }
    if (t == T_EXTRACT) { match.marks = 1; match.mark[0] = place().airlift; speak(V_LIONDOWN); speak(V_EXTRACT); }
    if (t != T_EXTRACT) toast(L"MISSION " + std::to_wstring(match.stage + 1) + L" OF " + std::to_wstring(match.stages), true);
}
void nextTask() { for (auto& e : game.foes) (void)e; if (match.stage >= 0) for (int i = 0; i < net::MAX_PLAYERS; i++) if (M(i).used) { M(i).score += 5; if (!M(i).is(F_ALIVE)) spawnFor(i, false); } match.stage++; if (match.stage >= int(plan.size())) { finish(-1, true); return; } startTask(plan[size_t(match.stage)]); }
int inside(vec3 c, float r, int team = -1) { int n = 0; for (auto& m : members) n += m.used && m.is(F_ALIVE) && (team < 0 || m.team == team) && len(flat(m.p - c)) < r && std::fabs(m.p.y - c.y) < 4; return n; }
int usingAt(vec3 c, float r) { int n = 0; for (auto& m : members) n += m.used && m.is(F_ALIVE) && m.is(F_USE) && len(flat(m.p - c)) < r; return n; }
void taskUpdate(float dt) {
    taskT += dt; guardT -= dt; bool empty = livingFoes() < 2;
    switch (match.task) {
    case T_RELAYS: { bool any = false; for (int k = 0; k < 3; k++) if (!(match.step >> k & 1) && usingAt(match.mark[k], 2.3f)) { any = true; match.progress += dt / 3; if (match.progress >= 1) { match.step |= 1 << k; match.progress = 0; toast(L"RELAY OFF", true); audio::playAt(A_BREAK, match.mark[k]); squad(match.mark[k], 1.2f, true, .4f); } break; } if (!any) match.progress = std::max(0.f, match.progress - dt); if (match.step == 7) nextTask(); break; }
    case T_ZONE: { int n = inside(match.mark[0], 5); if (n) match.progress += dt / 30 * (1 + .25f * float(n - 1)); else match.progress = std::max(0.f, match.progress - dt / 60); if (n && guardT < 0) { guardT = 11; squad(farSpot(16), 2, true, .3f); } if (match.progress >= 1) nextTask(); break; }
    case T_INTEL: { if (match.carrier[0] < 0) { for (int i = 0; i < net::MAX_PLAYERS; i++) if (M(i).used && M(i).is(F_ALIVE) && len(flat(M(i).p - match.mark[0])) < 1.7f) { match.carrier[0] = i; toast(M(i).name + L" HAS THE CASE", true); squad(match.mark[1], 2, false, .3f); squad(farSpot(16), 2, true, .4f); break; } } else { Member& c = M(match.carrier[0]); if (!c.used || !c.is(F_ALIVE)) { match.mark[0] = ground(c.p); match.carrier[0] = -1; toast(L"CASE DROPPED", false); } else { match.mark[0] = c.p; if (len(flat(c.p - match.mark[1])) < 3) nextTask(); } } break; }
    case T_HUNT: { bool up = false; for (auto& e : game.foes) if (e.id == match.boss && e.alive) up = true, match.mark[0] = e.p, match.progress = sat(e.hp / e.maxHp); if (!up) nextTask(); break; }
    case T_DEFEND: { int near = 0; for (auto& e : game.foes) near += e.alive && e.kind != E_TIRATORE && len(flat(e.p - match.mark[0])) < 5.5f; hillAcc[0] += dt * float(near) * 2.2f; while (hillAcc[0] >= 1) hillAcc[0]--, match.score[1]--; if (taskT > 5) match.progress += dt / 60; if (guardT < 0 && match.progress < .9f) { guardT = 9; squad(farSpot(18), 2.2f, true, .4f); for (auto& e : game.foes) if (e.alive && !e.aware) game.alert(e, 1); } if (match.score[1] <= 0) { toast(L"GENERATOR LOST. DEFEND THE BACKUP", false); startTask(T_DEFEND); } else if (match.progress >= 1) nextTask(); break; }
    case T_LION: { bool up = false; for (auto& e : game.foes) if (e.id == match.boss && e.alive) up = true, match.mark[0] = e.p; if (!up && taskT > 1) { if (match.step == 0) match.step = 1, taskT = 0; else if (taskT > 4) nextTask(); } else if (guardT < 0 && empty) guardT = 20, squad(farSpot(18), 1.5f, true, .3f); break; }
    case T_EXTRACT: { int n = inside(match.mark[0], 5), all = alivePlayers(); if (taskT > 8 && n && n == all) match.progress += dt / 2; else match.progress = std::max(0.f, match.progress - dt); if (match.progress >= 1) finish(-1, true); break; }
    default: break; }
}
// ---- host rules, once per frame
void rules(float dt) {
    if (match.phase == COUNTDOWN) { if (!waitingFor().empty() && (waited += dt) < 45) match.phaseT = 0; if (match.phaseT > 4) { match.phase = LIVE; match.phaseT = 0; if (match.mode == G_OPERATION) { match.stage = -1; for (auto& m : members) m.score = -5; nextTask(); } if (match.mode == G_WAVES) guardT = 4; } return; }
    if (match.phase == ENDED) { if (match.phaseT > 13) { net::broadcast(Writer().u8(S_LOBBY)); toLobby(); roster(); } return; } if (match.phase != LIVE) return;
    const ModeInfo& I = match.info(); match.time += dt; if (I.minutes && match.time > float(I.minutes) * 60) { timeUp(); return; }
    for (int i = 0; i < net::MAX_PLAYERS; i++) if (M(i).used && !M(i).is(F_ALIVE)) { Member& m = M(i); m.deadT += dt; if (I.coop) { bool help = false; for (int j = 0; j < net::MAX_PLAYERS; j++) if (j != i && M(j).used && M(j).is(F_ALIVE) && M(j).is(F_USE) && len(flat(M(j).p - m.p)) < 2.2f) help = true; m.revive = std::clamp(m.revive + (help ? dt / 3 : -dt), 0.f, 1.f); if (m.revive >= 1) { m.revive = 0; m.flags |= F_ALIVE | F_SAFE; m.deadT = 0; if (i == me) { vec3 at = deathAt; float y = game.pl.yaw; enter(at, y); game.pl.hp = 60; } else net::send(i, Writer().u8(S_REVIVE)); toast(m.name + L" IS BACK UP", true); } else if (match.mode == G_OPERATION && m.deadT > 20) spawnFor(i, false); } }
    if (I.coop && match.time > 2 && alivePlayers() == 0) { finish(-1, false); return; }
    switch (match.mode) {
    case G_OPERATION: taskUpdate(dt); break;
    case G_WAVES: if (livingFoes() == 0 && game.later.empty()) { guardT -= dt; if (guardT <= 0) { match.wave++; guardT = 9; for (int i = 0; i < net::MAX_PLAYERS; i++) if (M(i).used && !M(i).is(F_ALIVE)) spawnFor(i, false); toast(L"WAVE " + std::to_wstring(match.wave), true); if (match.wave % 6 == 0) { Enemy& e = game.spawn(E_LION, place().lion.p, place().lion.yaw); e.hp = e.maxHp = e.maxHp * (1 + .4f * float(count() - 1)); } int c = std::min(26, int(std::round((2.5f + 1.1f * float(match.wave)) * scale() * game.tune().count))); for (int k = 0; k < c; k++) { float q = rng.f(), t = std::min(.6f, .12f + .05f * float(match.wave)); post(q < t * .3f ? E_DRONE : q < t ? E_ASSALTATORE : E_CUSTODE, farSpot(17), 4, true); } if (match.wave > 2 && match.wave % 3 == 0) game.alert(game.spawn(E_TIRATORE, place().perch.p, place().perch.yaw), 2); } } break;
    case G_HILL: { hillT += dt; if (hillT > 45) { hillT = 0; hillAt = (hillAt + 1) % int(hillSpots.size()); match.mark[0] = hillSpots[size_t(hillAt)]; toast(L"THE RING HAS MOVED", true); } match.progress = hillT / 45; int a = inside(match.mark[0], 5, 0), b = inside(match.mark[0], 5, 1); match.carrier[0] = a && !b ? 0 : b && !a ? 1 : a && b ? 2 : -1; if (match.carrier[0] == 0 || match.carrier[0] == 1) { int t = match.carrier[0]; hillAcc[t] += dt; if (hillAcc[t] >= 1) { hillAcc[t]--; match.score[t]++; for (auto& m : members) if (m.used && m.is(F_ALIVE) && m.team == t && len(flat(m.p - match.mark[0])) < 5) m.score++; } } break; }
    case G_FLAGS: for (int f = 0; f < 2; f++) { // flag f belongs to team f
        int& c = match.carrier[f]; if (c >= 0) { Member& m = M(c); if (!m.used || !m.is(F_ALIVE)) { match.mark[f] = ground(m.p); c = -1; flagHome[f] = 25; toast(std::wstring(TEAM_NAMES[f]) + L" FLAG DROPPED", false); continue; } match.mark[f] = m.p; if (len(flat(m.p - flagBase[1 - f])) < 2.2f) { match.score[m.team]++; m.score += 5; c = -1; match.mark[f] = flagBase[f]; toast(m.name + L" CAPTURED THE FLAG", true); audio::play(A_CHECK, .8f); } }
        else { bool home = len(match.mark[f] - flagBase[f]) < .5f; if (!home && (flagHome[f] -= dt) < 0) { match.mark[f] = flagBase[f]; home = true; toast(std::wstring(TEAM_NAMES[f]) + L" FLAG RETURNED", false); } for (int i = 0; i < net::MAX_PLAYERS; i++) if (M(i).used && M(i).is(F_ALIVE) && len(flat(M(i).p - match.mark[f])) < 1.7f) { if (M(i).team != f) { c = i; toast(M(i).name + L" TOOK THE " + std::wstring(f ? L"BLUE" : L"ORANGE") + L" FLAG", true); break; } if (!home) { match.mark[f] = flagBase[f]; M(i).score += 2; toast(std::wstring(TEAM_NAMES[f]) + L" FLAG RETURNED", false); break; } } } } break;
    case G_CROSSFIRE: if (!lionOut && match.time > float(I.minutes) * 30) { lionOut = true; Enemy& e = game.spawn(E_LION, place().lion.p, place().lion.yaw); e.hp = e.maxHp = e.maxHp * (1 + .25f * float(count() - 1)); toast(L"THE LION IS AWAKE. FIFTEEN POINTS", true); } break;
    default: break; }
    if (!I.coop) { int want = match.mode == G_CROSSFIRE ? 6 + count() : match.machines * (3 + count() / 3); if ((guardT -= dt) < 0) { guardT = 2.5f; if (livingFoes() < std::min(want, 24)) { float q = rng.f(); post(q < .16f ? E_DRONE : q < .36f ? E_ASSALTATORE : E_CUSTODE, farSpot(18), 4, false); } } }
    if (I.score) { if (I.teams) { for (int t = 0; t < 2; t++) if (match.score[t] >= I.score) { finish(t, false); return; } } else { int id, b; leaders(id, b); if (b >= I.score) finish(id, false); } }
}
void credit(int killer, int victim, bool head) { // a player went down
    if (!validId(victim) || match.phase != LIVE) return; M(victim).deaths++; M(victim).flags &= ~F_ALIVE; M(victim).deadT = 0; if (killer == victim) killer = -1; if (validId(killer) && hostile(killer, victim)) { Member& k = M(killer); k.kills++; switch (match.mode) { case G_CROSSFIRE: k.score += 3; break; case G_ARSENAL: k.score = ++k.rank; if (killer == me) { int w = LADDER[std::clamp(k.rank, 0, 6)]; game.meleeOnly = w < 0; game.lockWeapon = w < 0 ? W_PISTOL : w; } break; case G_TEAMS: k.score++; match.score[k.team]++; break; default: k.score++; } }
    feed.push_back({killer, victim, head, 0}); net::broadcast(Writer().u8(S_FEED).u8(killer + 1).u8(victim).u8(head)); if (killer == me) { game.hitKill = true; game.hitT = game.killT = 0; audio::play(A_KILL, .55f); game.toast(L"YOU TOOK DOWN " + M(victim).name, true); }
}

// ---- snapshots
void putMember(Writer& w, const Member& m) { w.u8(m.flags).u8(m.weapon).u8(m.shots).pos(m.p); for (int k = 0; k < 3; k++) w.u8(int(clampf(m.v[k], -12, 12) * 10)); w.ang(m.yaw).ang(m.pitch).u8(int(m.hp + .99f)); }
struct Moved { int flags, weapon, shots; vec3 p, v; float yaw, pitch, hp; };
Moved getMember(Reader& r) { Moved m; m.flags = r.u8(); m.weapon = std::clamp(r.u8(), 0, W_COUNT - 1); m.shots = r.u8(); m.p = r.pos(); for (int k = 0; k < 3; k++) m.v[k] = int8_t(r.u8()) * .1f; m.yaw = r.ang(); m.pitch = r.ang(); m.hp = float(r.u8()); return m; }
void apply(Member& m, const Moved& s) { m.flags = s.flags; m.weapon = s.weapon; m.shots = s.shots; m.netP = s.p; m.v = s.v; m.netYaw = s.yaw; m.netPitch = s.pitch; m.hp = s.hp; m.age = 0; if (len(m.p - s.p) > 5) m.p = s.p; }
Writer snapshot() {
    Writer w; w.u8(match.phase).u8(match.mode).u8(match.level).u16(int(match.time)).u8(int(match.phaseT * 10)).u16(match.score[0]).u16(match.score[1]).u8(match.wave).u8(match.task).u8(match.step).u8(match.stage + 1).u8(match.stages).unit(match.progress).u8(match.carrier[0] + 1).u8(match.carrier[1] + 1).u16(int(match.boss)).u8(match.marks); for (int k = 0; k < match.marks; k++) w.pos(match.mark[k]);
    w.u8(count()); for (int i = 0; i < net::MAX_PLAYERS; i++) if (M(i).used) { Member& m = M(i); w.u8(i); putMember(w, m); w.u8(m.kills).u8(m.deaths).u16(m.score).u8(m.rank).unit(m.revive).u8(std::min(250, m.ping)); }
    int n = 0; for (auto& e : game.foes) n += e.alive; n = std::min(n, 28); w.u8(n); for (auto& e : game.foes) if (e.alive && n-- > 0) { w.u16(int(e.id)).u8(int(e.kind) | (e.state & 7) << 3 | (e.aware ? 64 : 0)).pos(e.p); for (int k = 0; k < 3; k++) w.u8(int(clampf(e.v[k], -12, 12) * 10)); w.ang(e.yaw).unit(e.aim).u8(int(clampf(e.crouch, 0, 6) * 40)).pos(e.look).unit(e.laser).unit(e.hp / e.maxHp).u8(e.tgt); } return w;
}
void readSnapshot(Reader& r) {
    Match n = match; n.phase = std::min(r.u8(), int(ENDED)); n.mode = std::min(r.u8(), G_COUNT - 1); n.level = std::min(r.u8(), 2); n.time = float(r.u16()); n.phaseT = r.u8() * .1f; n.score[0] = r.i16(); n.score[1] = r.i16(); n.wave = r.u8(); n.task = std::min(r.u8(), int(T_EXTRACT)); n.step = r.u8(); n.stage = r.u8() - 1; n.stages = r.u8(); n.progress = r.unit(); n.carrier[0] = r.u8() - 1; n.carrier[1] = r.u8() - 1; n.boss = uint32_t(r.u16()); n.marks = std::min(r.u8(), 4); for (int k = 0; k < n.marks; k++) n.mark[k] = r.pos(); if (r.bad) return; if (!live) return; if (match.phase == LOBBY) return; bool newTask = n.task != match.task || n.stage != match.stage; if (n.phase != LOBBY) match = n; if (newTask) { game.obj.shown = 0; game.partT = 0; }
    int c = r.u8(); for (int k = 0; k < c && !r.bad; k++) { int id = r.u8(); Moved s = getMember(r); int ki = r.u8(), de = r.u8(), sc = r.i16(), ra = r.u8(); float re = r.unit(); int pg = r.u8(); if (r.bad || !validId(id)) continue; Member& m = M(id); if (id != me) apply(m, s); m.kills = ki; m.deaths = de; m.score = sc; m.revive = re; m.ping = pg; if (id == me && match.mode == G_ARSENAL && ra != m.rank) { int w = LADDER[std::clamp(ra, 0, 6)]; game.meleeOnly = w < 0; game.lockWeapon = w < 0 ? W_PISTOL : w; } m.rank = ra; }
    int f = r.u8(); for (int k = 0; k < f && !r.bad; k++) { uint32_t id = uint32_t(r.u16()); int bits = r.u8(); vec3 p = r.pos(), v; for (int a = 0; a < 3; a++) v[a] = int8_t(r.u8()) * .1f; float yaw = r.ang(), aim = r.unit(), cr = r.u8() / 40.f; vec3 look = r.pos(); float laser = r.unit(), hp = r.unit(); int tgt = r.u8(); int kind = bits & 7; if (r.bad || kind > E_LION) return;
        Enemy* e = nullptr; for (auto& q : game.foes) if (q.id == id) { e = &q; break; } if (!e) { Enemy q; q.kind = EnemyKind(kind); q.p = p; q.yaw = yaw; q.id = id; q.pose = restPose(); q.puppet = true; game.foes.push_back(q); e = &game.foes.back(); } if (!e->alive) continue; e->netP = p; e->netV = v; e->netYaw = yaw; e->netAge = 0; e->aim = aim; e->crouch = cr; e->look = look; e->laser = laser; e->maxHp = 100; e->hp = std::max(.5f, hp * 100); e->state = bits >> 3 & 7; e->aware = bits & 64; e->tgt = tgt; }
}

// ---- reliable events
void ghostGrenade(vec3 p, vec3 v, float fuse, bool mine) { Grenade g; g.p = p; g.v = v; g.fuse = std::clamp(fuse, .1f, 6.f); g.mine = mine; g.ghost = true; if (game.fx.grenades.size() < 40) game.fx.grenades.push_back(g); audio::playAt(A_THROW, p, .8f); }
void breakProp(int k) { if (k < 0 || k >= int(world.props.size()) || game.propDead[size_t(k)]) return; game.propDead[size_t(k)] = true; world.solids[size_t(world.props[size_t(k)].solid)].h.y = 0; game.fx.explosion(world.props[size_t(k)].p + vec3(0, .5f, 0), 5); }
void beginLocal() { live = true; game.toMenu(); game.holdout = false; game.part = 0; game.kills = game.heads = game.shots = game.hits = 0; myShots = 0; feed.clear(); chatOpen = false; game.paused = false; match.phase = COUNTDOWN; match.phaseT = 0; match.time = 0; match.wave = match.step = 0; match.task = T_NONE; match.marks = 0; match.score[0] = match.score[1] = 0; match.progress = 0; match.winner = -1; match.won = false; match.carrier[0] = match.carrier[1] = -1; match.stage = -1; for (auto& m : members) { m.kills = m.deaths = m.score = m.rank = 0; m.seenShots = -1; m.posed = false; m.revive = 0; m.flags = 0; m.hp = 100; m.body = Enemy{}; m.body.kind = E_CUSTODE; m.body.pose = restPose(); } game.titleT = 0; game.mode = M_PLAY; }
void message(int from, Reader& r) {
    int k = r.u8(); if (r.bad) return; const bool h = host();
    if (h) switch (k) { // `from` is who the packet really came from; anything else it claims is checked
        case C_HIT: { uint32_t id = uint32_t(r.u16()); float dmg = float(r.u16()) * .1f; int bone = int8_t(r.u8()); vec3 p = r.pos(), d = r.dir(); bool bl = r.u8(); if (r.bad || !live || dmg > 420) return; for (auto& e : game.foes) if (e.id == id && e.alive) { attacker = from; game.damage(e, dmg, std::clamp(bone, -1, 13), p, d, bl); attacker = -1; break; } return; }
        case C_PVP: { int to = r.u8(); float dmg = float(r.u16()) * .1f; bool hd = r.u8(); vec3 at = r.pos(); if (r.bad || !live || !validId(to) || dmg > 420 || !hostile(from, to)) return; hurt(to, dmg, at, from, hd); return; }
        case C_DIED: { int by = r.u8() - 1; bool hd = r.u8(); if (!r.bad && live && M(from).is(F_ALIVE)) credit(by, from, hd); return; }
        case C_GRENADE: { vec3 p = r.pos(), v = r.pos(); float f = r.u8() * .05f; if (r.bad || !live) return; ghostGrenade(p, v, f, true); net::broadcast(Writer().u8(S_GRENADE).pos(p).pos(v).u8(int(f * 20)).u8(1), from); return; }
        case C_PROP: { int i = r.u8(); if (r.bad || !live) return; breakProp(i); net::broadcast(Writer().u8(S_PROP).u8(i), from); return; }
        case C_CHAT: { std::wstring s = r.str(80); if (r.bad || s.empty()) return; chat.push_back({from, s, 0}); net::broadcast(Writer().u8(S_CHAT).u8(from).str(s)); return; }
        case C_TEAM: if (!live) { M(from).team ^= 1; roster(); } return;
        case C_RESPAWN: if (live && match.phase == LIVE && !M(from).is(F_ALIVE) && !coop() && M(from).deadT > 2.5f) spawnFor(from, false); return;
        default: return; }
    switch (k) {
    case S_ROSTER: { std::wstring n = r.str(28); int mo = std::min(r.u8(), G_COUNT - 1), mp = std::min(r.u8(), MAP_COUNT - 1), lv = std::min(r.u8(), 2), ma = r.u8(), c = r.u8(); std::array<bool, net::MAX_PLAYERS> on{}; for (int i = 0; i < c && !r.bad; i++) { int id = r.u8(), t = r.u8() & 1; std::wstring nm = r.str(16); if (r.bad || id >= net::MAX_PLAYERS) return; on[size_t(id)] = true; if (!M(id).used) M(id) = Member{}, M(id).body.pose = restPose(); M(id).used = true; M(id).team = t; M(id).name = nm; } if (r.bad) return; roomName = n; if (!live) match.mode = mo, match.map = mp, match.level = lv; match.machines = ma; for (int i = 0; i < net::MAX_PLAYERS; i++) if (!on[size_t(i)]) M(i).used = false; return; }
    case S_BEGIN: { match.mode = std::min(r.u8(), G_COUNT - 1); match.map = std::min(r.u8(), MAP_COUNT - 1); match.level = std::min(r.u8(), 2); int gone = r.u8(); beginLocal(); for (int i = 0; i < gone; i++) { int p = r.u8(); if (r.bad) return; if (p < int(world.props.size())) game.propDead[size_t(p)] = true, world.solids[size_t(world.props[size_t(p)].solid)].h.y = 0; } return; }
    case S_SPAWN: { vec3 p = r.pos(); float y = r.ang(); if (!r.bad && live) enter(p, y); return; }
    case S_REVIVE: if (live) { float y = game.pl.yaw; enter(deathAt, y); game.pl.hp = 60; } return;
    case S_HURT: { float d = float(r.u16()) * .1f; vec3 p = r.pos(); int by = r.u8() - 1; bool hd = r.u8(); if (r.bad || !live) return; killedBy = hd ? by + 100 : by; game.hurtPlayer(d, p, by); return; }
    case S_DIE: { uint32_t id = uint32_t(r.u16()); int bone = int8_t(r.u8()); vec3 p = r.pos(), d = r.dir(); int bits = r.u8(), by = r.u8() - 1; if (r.bad || !live) return; for (auto& e : game.foes) if (e.id == id && e.alive) { game.die(e, bone, p, d, bits & 1, bits & 2); if (by == me) game.reward(e, bits & 2); break; } return; }
    case S_SHOT: { vec3 a = r.pos(), d = r.dir(); float t = r.u8() * .5f; int s = r.u8(); if (r.bad || !live || s >= A_COUNT) return; d = norm(d); game.fx.muzzle(a, d, .16f); audio::playAt(Sfx(s), a, .8f, rng.range(.92f, 1.08f)); game.fx.tracer(a, a + d * t, {1, .45f, .25f}); Hit h = world.bvh.trace(a, d, t + .5f); if (h.ok()) game.fx.impact(h, d); float along = dot(game.pl.view() - a, d); if (along > 0 && along < t && len(a + d * along - game.pl.view()) < 1.4f) audio::play(A_WHIZ, .35f, rng.range(.85f, 1.2f)); return; }
    case S_STOMP: { vec3 p = r.pos(); if (r.bad || !live) return; stomp(p); return; }
    case S_GRENADE: { vec3 p = r.pos(), v = r.pos(); float f = r.u8() * .05f; bool m = r.u8(); if (!r.bad && live) ghostGrenade(p, v, f, m); return; }
    case S_PROP: { int i = r.u8(); if (!r.bad && live) breakProp(i); return; }
    case S_CHAT: { int id = r.u8(); std::wstring s = r.str(80); if (!r.bad && validId(id)) { chat.push_back({id, s, 0}); audio::play(A_UI, .5f); } return; }
    case S_FEED: { int a = r.u8() - 1, b = r.u8(); bool hd = r.u8(); if (r.bad || !validId(b)) return; feed.push_back({a, b, hd, 0}); if (a == me) { game.hitKill = true; game.hitT = game.killT = 0; audio::play(A_KILL, .55f); game.toast(L"YOU TOOK DOWN " + M(b).name, true); } return; }
    case S_SAY: { int l = r.u8(); if (!r.bad && live && l < V_COUNT) game.say(l); return; }
    case S_TOAST: { bool g = r.u8(); std::wstring s = r.str(80); if (!r.bad && live) game.toast(s, g); return; }
    case S_END: { int w = r.u8() - 1; bool won = r.u8(); if (r.bad || !live) return; match.phase = ENDED; match.phaseT = 0; match.winner = w; match.won = won; audio::play(A_CHECK, .9f); return; }
    case S_LOBBY: if (live) toLobby(); return;
    default: return; }
}
void resetMembers() { for (auto& m : members) m = Member{}; chat.clear(); feed.clear(); match = Match{}; live = false; chatOpen = false; }
void welcomeTo(int id) { // someone arrives while a match is running
    std::vector<int> gone; for (size_t k = 0; k < game.propDead.size(); k++) if (game.propDead[k]) gone.push_back(int(k)); Writer w; w.u8(S_BEGIN).u8(match.mode).u8(match.map).u8(match.level).u8(int(gone.size())); for (int k : gone) w.u8(k); net::send(id, w); spawnFor(id, false);
}
}

// ---- room
bool inRoom() { return net::role() == net::Role::Host || net::role() == net::Role::Client; }
bool host() { return net::role() == net::Role::Host; }
bool client() { return live && net::role() == net::Role::Client; }
bool playing() { return live; }
bool coop() { return match.info().coop; }
bool hostile(int a, int b) { if (a == b || !validId(a) || !validId(b) || coop()) return false; return !match.info().teams || M(a).team != M(b).team; }
vec3 colorOf(int id) { return !validId(id) ? vec3(.8f) : match.info().teams ? COLORS[M(id).team & 1] : COLORS[size_t(id)]; }
int count() { int n = 0; for (auto& m : members) n += m.used; return n; }
int alivePlayers() { int n = 0; for (auto& m : members) n += m.used && m.is(F_ALIVE); return n; }

void init() {
    net::on.describe = [](net::Room& r) { r.name = roomName; r.host = M(0).name; r.mode = match.mode; r.map = match.map; r.players = count(); r.phase = match.phase; };
    net::on.joined = [](const std::wstring& name) { int id = -1; for (int i = 1; i < net::MAX_PLAYERS && id < 0; i++) if (!M(i).used) id = i; if (id < 0) return -1; Member m; m.used = true; m.name = name.empty() ? L"Player " + std::to_wstring(id + 1) : name; m.body.pose = restPose(); int n[2] = {0, 0}; for (auto& o : members) if (o.used) n[o.team & 1]++; m.team = n[0] <= n[1] ? 0 : 1; m.fresh = true; M(id) = m; notice = m.name + L" joined"; audio::play(A_UIOK, .6f); if (live) game.toast(m.name + L" JOINED", false); return id; };
    net::on.left = [](int id) { if (!validId(id)) return; notice = M(id).name + L" left"; if (live) toast(M(id).name + L" LEFT", false); M(id).used = false; M(id).flags = 0; roster(); };
    net::on.welcomed = [](int id) { resetMembers(); me = std::clamp(id, 0, net::MAX_PLAYERS - 1); game.page = PG_LOBBY; notice.clear(); audio::play(A_UIOK, .7f); };
    net::on.closed = [](net::Refusal why) { if (holding) { closedLater = [why] { net::on.closed(why); }; return; } static const wchar_t* T[] = {L"", L"That code does not match. Check it with whoever opened the room.", L"That room is full.", L"That room runs a different version of the game.", L"The room was closed.", L"No answer. The room's PC may be blocking the game in Windows Firewall.", L"Too many wrong codes. Wait twenty seconds."}; bool was = live, member = me != 0 || why == net::Refusal::Closed; (void)member; resetMembers(); me = 0; notice = T[int(why)]; if (was) game.toMenu(); game.page = why == net::Refusal::WrongCode ? PG_CODE : PG_LAN; audio::play(A_DRY, .6f); };
    net::on.message = [](int from, Reader& r) { if (holding || (!host() && r.n && *r.p == S_BEGIN)) { holding = true; held.push_back({from, std::vector<uint8_t>(r.p, r.p + r.n)}); } else message(from, r); };
    net::on.state = [](int from, Reader& r) { if (holding) return; if (host()) { Moved s = getMember(r); if (r.bad || !validId(from) || !live) return; Member& m = M(from); bool was = m.is(F_ALIVE); int old = m.shots; if (!was && m.deadT < .6f && (s.flags & F_ALIVE)) s.flags &= ~F_ALIVE; if (was && !(s.flags & F_ALIVE)) s.flags |= F_ALIVE; if (!was) s.flags &= ~F_ALIVE; apply(m, s); if (m.shots != old) for (auto& e : game.foes) if (e.alive && !e.aware && len(e.p - m.p) < 24) game.alert(e, rng.range(.4f, 1.4f)); } else readSnapshot(r); };
}
bool openRoom() { resetMembers(); if (!net::host()) { notice = L"Could not open a room. Another copy may be hosting on this PC."; return false; } me = 0; Member m; m.used = true; m.name = game.set.name; m.body.pose = restPose(); M(0) = m; match.level = game.set.level; roomName = game.set.name + L"'s room"; notice.clear(); return true; }
void quit() { net::leave(); resetMembers(); me = 0; }
void setMode(int m) { if (!host() || live) return; match.mode = (m + G_COUNT) % G_COUNT; if (match.info().teams) balance(); roster(); }
void switchTeam() { if (live) return; if (host()) { M(0).team ^= 1; roster(); } else net::send(0, Writer().u8(C_TEAM)); }
void say(const std::wstring& s) { if (s.empty()) return; if (host()) { chat.push_back({me, s, 0}); net::broadcast(Writer().u8(S_CHAT).u8(me).str(s)); } else net::send(0, Writer().u8(C_CHAT).str(s)); }
// Everyone loads the map at the same time. Until this PC is done, messages wait in line and the room is only kept alive.
void load(int map) { holding = true; game.useMap(map); holding = false; waited = 0; if (closedLater) { auto f = std::move(closedLater); closedLater = nullptr; held.clear(); f(); return; } auto q = std::move(held); held.clear(); for (auto& [from, b] : q) { Reader r(b.data(), b.size()); message(from, r); } }
void setMap(int m) { if (!host() || live) return; match.map = (m + MAP_COUNT) % MAP_COUNT; roster(); }
std::wstring waitingFor() { std::wstring s; for (int i = 0; i < net::MAX_PLAYERS; i++) if (i != me && M(i).used && !M(i).is(F_LOADED)) s += (s.empty() ? L"" : L", ") + M(i).name; return s; }
void begin() {
    if (!host() || live) return; for (auto& m : members) m.fresh = false; roster(); net::broadcast(Writer().u8(S_BEGIN).u8(match.mode).u8(match.map).u8(match.level).u8(0)); load(match.map); if (!host()) return; beginLocal(); rng = Rng(uint32_t(game.time * 1000) + 17); match.step = rng.i(10); lionOut = false; hillT = 0; hillAcc[0] = hillAcc[1] = 0; guardT = 1;
    for (int i = 0; i < net::MAX_PLAYERS; i++) if (M(i).used) spawnFor(i, true); match.step = 0;
    if (match.mode == G_OPERATION) { plan = {T_RELAYS, T_ZONE, T_INTEL, T_HUNT, T_DEFEND}; for (size_t k = plan.size() - 1; k > 0; k--) std::swap(plan[k], plan[size_t(rng.i(int(k) + 1))]);  plan.push_back(T_LION); plan.push_back(T_EXTRACT); match.stages = int(plan.size()); }
    if (match.mode == G_HILL) { hillSpots.clear(); for (vec3 p : place().rings) hillSpots.push_back(ground(p)); hillAt = 0; match.marks = 1; match.mark[0] = hillSpots[0]; }
    if (match.mode == G_FLAGS) { for (int k = 0; k < 2; k++) flagBase[k] = ground(place().flags[k]); match.marks = 2; match.mark[0] = flagBase[0]; match.mark[1] = flagBase[1]; }
}

// ---- hooks from the simulation
void fillTargets(std::vector<Target>& out) { for (int i = 0; i < net::MAX_PLAYERS; i++) { const Member& m = M(i); if (!m.used) continue; if (i == me) out.push_back({me, game.pl.p, game.pl.eye, game.pl.alive && game.mode == M_PLAY && game.safe <= 0, game.pl.crouch}); else out.push_back({i, m.p, m.is(F_CROUCH) ? 1.08f : 1.65f, m.is(F_ALIVE) && !m.is(F_SAFE), m.is(F_CROUCH)}); } }
vec3 eyeOf(int id) { return id == me || !validId(id) ? game.pl.view() : M(id).p + vec3(0, M(id).is(F_CROUCH) ? 1.08f : 1.65f, 0); }
void sendHit(const Enemy& e, float dmg, int bone, vec3 p, vec3 dir, bool blast) { net::send(0, Writer().u8(C_HIT).u16(int(e.id)).u16(int(dmg * 10)).u8(bone).pos(p).dir(dir).u8(blast)); }
void foeDied(const Enemy& e, int bone, vec3 p, vec3 dir, bool blast, bool head) {
    int by = attacker < 0 ? me : attacker; net::broadcast(Writer().u8(S_DIE).u16(int(e.id)).u8(bone).pos(p).dir(dir).u8(blast | head << 1).u8(by + 1)); if (!validId(by)) return; static const int PTS[] = {1, 2, 2, 1, 15}; if (match.mode == G_CROSSFIRE || coop()) M(by).score += PTS[e.kind]; if (coop()) M(by).kills++;
}
void foeShot(vec3 from, vec3 dir, float dist, Sfx s) { if (live && host()) net::broadcast(Writer().u8(S_SHOT).pos(from).dir(dir).u8(int(std::min(dist, 127.f) * 2)).u8(s)); }
void stomp(vec3 p) { if (live && host()) net::broadcast(Writer().u8(S_STOMP).pos(p)); else if (client()) { game.fx.shake = std::max(game.fx.shake, sat(1.2f - len(p - game.pl.p) / 30)); audio::playAt(A_STOMP, p, 1.5f); game.fx.dust(p + vec3(0, .3f, 0), 26, 2.2f, {.50f, .42f, .32f}); vec3 d = flat(game.pl.p - p); if (len(d) < 4.6f && game.pl.alive && game.pl.p.y < .7f) { game.pl.v += norm(d) * 8 + vec3(0, 3, 0); game.pl.ground = false; } } }
void threw(const Grenade& g) { if (!live) return; if (host()) net::broadcast(Writer().u8(S_GRENADE).pos(g.p).pos(g.v).u8(int(g.fuse * 20)).u8(g.mine)); else net::send(0, Writer().u8(C_GRENADE).pos(g.p).pos(g.v).u8(int(g.fuse * 20))); }
void propGone(int k) { if (!live) return; if (host()) net::broadcast(Writer().u8(S_PROP).u8(k)); else net::send(0, Writer().u8(C_PROP).u8(k)); }
void hurt(int id, float dmg, vec3 from, int by, bool head) { if (!live || !validId(id)) return; if (id == me) { killedBy = head ? by + 100 : by; game.hurtPlayer(dmg, from, by); } else if (host()) net::send(id, Writer().u8(S_HURT).u16(int(std::min(dmg, 6000.f) * 10)).pos(from).u8(by + 1).u8(head)); }
void strike(int id, float dmg, bool head) { game.hitT = 0; game.hitKill = false; audio::play(A_HIT, .45f, head ? 1.35f : 1); M(id).hitFlash = 1; if (host()) hurt(id, dmg, game.pl.view(), me, head); else net::send(0, Writer().u8(C_PVP).u8(id).u16(int(dmg * 10)).u8(head).pos(game.pl.view())); }
void hitPlayer(int id, float dmg, int bone, vec3 p, vec3 dir) { bool head = bone == RB_HEAD; game.fx.sparks(p, -dir, 3, 3); game.fx.dust(p, 2, .16f, {.45f, .10f, .07f}); strike(id, dmg * .8f * (head ? 2 : 1), head); }
void blast(vec3 p, float r, float dmg, bool mine) { // the thrower's PC, or the host for machines, decides who an explosion reached
    if (!live) return; for (int i = 0; i < net::MAX_PLAYERS; i++) { if (i == me || !validId(i) || !M(i).is(F_ALIVE) || M(i).is(F_SAFE) || (mine && !hostile(me, i))) continue; vec3 c = M(i).p + vec3(0, 1, 0); float d = len(c - p); if (d > r * 1.2f || world.bvh.occluded(p, norm(c - p), std::max(.1f, d - .4f))) continue; float k = dmg * sat(1.2f - d / r); if (mine) strike(i, k * .8f, false); else if (host()) hurt(i, k, p, -1, false); }
}
void melee(vec3 eye, vec3 dir) { for (int i = 0; i < net::MAX_PLAYERS; i++) if (hostile(me, i) && M(i).is(F_ALIVE) && !M(i).is(F_SAFE)) { vec3 d = M(i).p + vec3(0, 1.1f, 0) - eye; if (len(d) < 2.5f && dot(norm(d), dir) > .5f) { strike(i, 80, false); game.fx.shake = .3f; audio::play(A_FLESH, .9f); return; } } }
int rayPlayers(vec3 o, vec3 d, float maxT, float& t, int& bone) { int best = -1; t = maxT; for (int i = 0; i < net::MAX_PLAYERS; i++) { if (!hostile(me, i) || !M(i).is(F_ALIVE) || M(i).is(F_SAFE) || !M(i).posed) continue; int b = 0; float h = rayActor(M(i).body, o, d, t, b); if (h > 0) t = h, best = i, bone = b; } return best; }
void localDied(int killer, vec3 from) {
    deathAt = game.pl.p; killerAt = from; bool head = killedBy >= 100; respawnIn = coop() ? 20.f : 4.f; Member& m = M(me); m.body.p = game.pl.p; m.body.yaw = game.pl.yaw; m.body.v = game.pl.v; m.body.look = game.pl.view() + dirFromAngles(game.pl.yaw, 0) * 5; m.body.alive = true; m.body.ragdoll = false; m.body.crouch = 0; m.body.aim = 1; animateActor(m.body, .01f); vec3 d = norm(game.pl.view() - from); startRagdoll(m.body, game.pl.view(), d, false); m.body.alive = false; if (host()) credit(killer, me, head); else { m.flags &= ~F_ALIVE; net::send(0, Writer().u8(C_DIED).u8(killer + 1).u8(head)); }
}

Input gate(const Input& in) { // what the player may do right now
    bool frozen = match.phase == COUNTDOWN || match.phase == ENDED; if (!game.paused && !chatOpen && !frozen) return in; Input o; o.cx = in.cx; o.cy = in.cy; o.escape = in.escape; if (frozen && !game.paused && !chatOpen) { o.mx = in.mx; o.my = in.my; o.help = in.help; } return o;
}

std::wstring taskTitle() { static const wchar_t* T[] = {L"", L"Switch off the relays", L"Hold the ring", L"Bring back the case", L"Kill the commander", L"Defend the generator", L"Kill the lion", L"Get to the helicopter"}; return T[match.task]; }
std::wstring taskText() {
    switch (match.task) { case T_RELAYS: { int n = 0; for (int k = 0; k < 3; k++) n += match.step >> k & 1; return std::to_wstring(3 - n) + L" left. Hold " + keyName(game.set.key[K_USE]) + L" beside one"; } case T_ZONE: return L"Stay inside. More players, faster"; case T_INTEL: return match.carrier[0] < 0 ? L"Pick it up. It is guarded" : match.carrier[0] == me ? L"You have it. Carry it to the drop" : L"Cover " + (validId(match.carrier[0]) ? M(match.carrier[0]).name : L"the carrier"); case T_HUNT: return L"Marked in red, with an escort"; case T_DEFEND: return L"Keep machines away. " + std::to_wstring(std::max(0, match.score[1])) + L"% intact"; case T_LION: return L"Shoot the core in its chest"; case T_EXTRACT: return L"Everyone to the green marker"; default: return L""; }
}

void update(float dt, const Input& in) { // while a match is on, on every PC
    Member& self = M(me); self.p = game.pl.p; self.v = game.pl.v; self.yaw = game.pl.yaw; self.pitch = game.pl.pitch; self.weapon = game.pl.weapon; self.hp = std::max(0.f, game.pl.hp); self.shots = myShots & 255; bool up = game.pl.alive && game.mode == M_PLAY; self.flags = (up ? F_ALIVE : 0) | (game.pl.crouch ? F_CROUCH : 0) | (game.pl.ads > .5f ? F_AIM : 0) | (game.pl.sprint > .5f ? F_SPRINT : 0) | (in.use ? F_USE : 0) | (game.safe > 0 ? F_SAFE : 0) | (game.pl.reload > 0 ? F_RELOAD : 0) | F_LOADED;
    if (match.phase == ENDED) game.safe = 1; // the result stands: nobody is hurt after the whistle
    match.phaseT += dt; game.restock(in); game.obj.shown += 0; for (auto& f : feed) f.t += dt; std::erase_if(feed, [](auto& f) { return f.t > 6; }); if (host()) { for (int i = 1; i < net::MAX_PLAYERS; i++) if (M(i).used) M(i).ping = net::ping(i); rules(dt); if (!live) return; }
    if (!game.pl.alive) { if (respawnIn > 0) respawnIn -= dt; if (!coop() && respawnIn <= 0 && match.phase == LIVE) { respawnIn = .5f; if (host()) spawnFor(me, false); else net::send(0, Writer().u8(C_RESPAWN)); } if (self.body.ragdoll) for (self.ragAcc += dt; self.ragAcc > 1 / 60.f; self.ragAcc -= 1 / 60.f) ragdollStep(self.body); }
    for (int i = 0; i < net::MAX_PLAYERS; i++) { if (i == me || !M(i).used) continue; Member& m = M(i); m.age += dt; m.hitFlash = damp(m.hitFlash, 0, 8, dt); vec3 want = m.netP + m.v * std::min(m.age, .12f); m.p = mix(want, m.p, std::exp(-18 * dt)); m.yaw = wrapAngle(m.yaw + wrapAngle(m.netYaw - m.yaw) * (1 - std::exp(-20 * dt))); m.pitch = damp(m.pitch, m.netPitch, 20, dt); Enemy& b = m.body;
        if (!m.is(F_ALIVE)) { if (m.posed && !b.ragdoll) { b.v = m.v; startRagdoll(b, m.p + vec3(0, 1.2f, 0), norm(vec3(rng.range(-1, 1), .2f, rng.range(-1, 1))), false); b.alive = false; } if (b.ragdoll) for (m.ragAcc += dt; m.ragAcc > 1 / 60.f; m.ragAcc -= 1 / 60.f) ragdollStep(b); m.seenShots = m.shots; continue; }
        if (b.ragdoll) { b = Enemy{}; b.pose = restPose(); m.p = m.netP; } b.kind = E_CUSTODE; b.alive = true; b.p = m.p; b.v = m.v; b.yaw = m.yaw; b.crouch = damp(b.crouch, m.is(F_CROUCH) ? 1.f : 0.f, 10, dt); b.aim = damp(b.aim, m.is(F_SPRINT) || m.is(F_RELOAD) ? .15f : 1.f, 9, dt); vec3 eye = m.p + vec3(0, 1.6f - .5f * b.crouch, 0), dir = dirFromAngles(m.yaw, m.pitch); b.look = eye + dir * 12; int o = int(b.phase / PI); animateActor(b, dt); m.posed = true; if (int(b.phase / PI) != o && !m.is(F_CROUCH)) audio::playAt(A_STEP, m.p, m.is(F_SPRINT) ? .55f : .32f, rng.range(.9f, 1.1f));
        if (m.seenShots < 0) m.seenShots = m.shots; int n = (m.shots - m.seenShots) & 255; m.seenShots = m.shots; for (int k = 0; k < std::min(n, 3); k++) { vec3 mz = b.pose.gun.point({0, .036f, m.weapon == W_PISTOL ? -.26f : -.70f}); vec3 d = norm(dir + rng.unit() * .012f); game.fx.muzzle(mz, d, m.weapon == W_SHOTGUN ? .30f : .18f); audio::playAt(weaponSfx(m.weapon), mz, 1, rng.range(.96f, 1.04f)); Hit h = world.bvh.trace(eye, d, 120); vec3 end = h.ok() ? h.p : eye + d * 90; game.fx.tracer(mz, end, {1, .8f, .5f}); if (h.ok()) game.fx.impact(h, d); b.flash = 1; float al = dot(game.pl.view() - eye, d); if (hostile(me, i) && al > 1 && al < len(end - eye) && len(eye + d * al - game.pl.view()) < 1.2f) audio::play(A_WHIZ, .4f); } }
    // the shared objective, phrased for this player
    Objective& O = game.obj; O.marker = false; if (match.phase == COUNTDOWN) O.shown = 0; if (match.mode == G_OPERATION) { O.title = taskTitle(); O.sub = taskText(); } else { O.title = match.info().name; O.sub = match.mode == G_WAVES ? match.wave ? L"Wave " + std::to_wstring(match.wave) : L"Get ready" : match.mode == G_FLAGS ? match.carrier[1 - self.team] == me ? L"Take it home" : L"Bring their flag to yours" : match.mode == G_HILL ? L"Hold the ring" : L"First to " + std::to_wstring(match.info().score); }
    if (match.task == T_EXTRACT || (match.mode == G_OPERATION && match.phase == ENDED && match.won)) { if (!game.shipOn) game.partT = 0; game.shipOn = true; game.part = 7; game.partT += dt; } else game.shipOn = false, game.part = match.task == T_LION ? 6 : 0;
    if (match.phase == LIVE && up) { if (match.task == T_RELAYS) for (int k = 0; k < 3; k++) if (!(match.step >> k & 1) && len(flat(match.mark[k] - self.p)) < 2.3f) game.prompt = L"Hold to switch off the relay", game.promptHold = in.use ? match.progress : 0; if (coop()) for (int i = 0; i < net::MAX_PLAYERS; i++) if (i != me && validId(i) && !M(i).is(F_ALIVE) && len(flat(M(i).p - self.p)) < 2.2f) game.prompt = L"Hold to revive " + M(i).name, game.promptHold = M(i).revive; }
}
void poll(float dt) {
    net::poll(dt); if (holding) load(held.front().second.size() > 2 ? std::min(int(held.front().second[2]), MAP_COUNT - 1) : world.map); /* the host has started a match */ for (auto& c : chat) c.t += dt; if (chat.size() > 60) chat.erase(chat.begin()); if (!inRoom()) return; if ((sendT += dt) < 1 / 30.f) return; sendT = std::fmod(sendT, 1 / 30.f);
    if (host()) { static float every = 0; every += 1 / 30.f; bool arrivals = false; for (auto& m : members) arrivals |= m.used && m.fresh; if (arrivals || every > 1) { every = 0; roster(); } if (arrivals) for (int i = 1; i < net::MAX_PLAYERS; i++) if (M(i).used && M(i).fresh) { M(i).fresh = false; if (live && match.phase != ENDED) welcomeTo(i); } if (live) { Writer w = snapshot(); for (int i = 1; i < net::MAX_PLAYERS; i++) if (M(i).used) net::setState(i, w); } }
    else if (live) { Writer w; putMember(w, M(me)); net::setState(0, w); }
}

// ---- presentation
void deathCam(RenderScene& s) { float a = game.time * .25f; vec3 c = M(me).body.pose.j[J_PELVIS]; vec3 want = c + vec3(std::sin(a) * 3.4f, 2.3f, std::cos(a) * 3.4f), d = norm(want - c); Hit h = world.bvh.trace(c + vec3(0, .4f, 0), d, len(want - c)); if (h.ok()) want = c + d * std::max(.8f, h.t - .3f); s.cam = lookAlong(want, norm(c + vec3(0, .3f, 0) - want)); s.fade = 0; s.desat = .5f; }
void draw(RenderScene& s) {
    static std::map<int, int> ops; static int marker[4][3]; static bool built = false; auto key = [](vec3 c) { return int(c.x * 99) << 14 | int(c.y * 99) << 7 | int(c.z * 99); }; auto oper = [&](vec3 c) { auto it = ops.find(key(c)); return it != ops.end() ? it->second : ops[key(c)] = render::upload(buildOperator(c)); }; if (!built) { built = true; for (int k = 0; k < 4; k++) for (int t = 0; t < 3; t++) marker[k][t] = render::upload(buildMarker(k, t < 2 ? COLORS[t] : vec3(.95f, .75f, .25f))); }
    for (int i = 0; i < net::MAX_PLAYERS; i++) { Member& m = M(i); if (!m.used || (i == me && game.pl.alive) || (i != me && !m.posed)) continue; mat4 b[RB_COUNT]; robotBones(m.body.pose, b); int base = int(s.bones.size()); for (int k = 0; k < RB_GUN; k++) s.bones.push_back(b[k]); for (int w = 0; w < W_COUNT; w++) s.bones.push_back(w == m.weapon ? b[RB_GUN] : T(0, -50, 0)); s.world.push_back({oper(colorOf(i)), base, 0, 1, m.body.pose.j[J_PELVIS], 1.9f}); }
    auto put = [&](int kind, int tint, vec3 p, float yaw) { s.world.push_back({marker[kind][tint], s.bone(T(p) * RY(yaw)), 0, 1, p, 3.5f}); }; auto glow = [&](vec3 p, float size, vec3 c, float gain) { PartGpu g{p, size, c, 1, P_GLOW, 0, 0, gain, {0, 0, 0}, 0}; s.parts.push_back(g); };
    auto ring = [&](vec3 c, float r, vec3 col) { for (int k = 0; k < 28; k++) { float a = 2 * PI * float(k) / 28 + game.time * .15f; vec3 p = c + vec3(std::cos(a) * r, .45f + .1f * std::sin(game.time * 2 + float(k)), std::sin(a) * r); PartGpu g{p, .035f, col, .55f, P_STREAK, 0, 0, 3.2f, {0, 1, 0}, .5f}; s.parts.push_back(g); } }; auto beam = [&](vec3 p, vec3 col) { PartGpu g{p + vec3(0, 7, 0), .07f, col, .22f, P_STREAK, 0, 0, 3, {0, 1, 0}, 7}; s.parts.push_back(g); };
    const vec3 gold(1, .72f, .30f); if (match.phase == LOBBY || match.phase == COUNTDOWN) return;
    if (match.task == T_RELAYS) for (int k = 0; k < std::min(match.marks, 3); k++) { put(1, 2, match.mark[k], float(k)); if (!(match.step >> k & 1)) { glow(match.mark[k] + vec3(0, 1.95f, 0), .14f + .05f * std::sin(game.time * 6), {1, .25f, .12f}, 7); beam(match.mark[k], gold); } else if (int(game.time * 8 + float(k)) % 3 == 0) game.fx.sparks(match.mark[k] + vec3(0, 1.5f, 0), {0, 1, 0}, 1, 3); }
    if (match.task == T_ZONE) ring(match.mark[0], 5, gold); if (match.task == T_INTEL) { if (match.carrier[0] < 0) { put(2, 2, match.mark[0], game.time); beam(match.mark[0], gold); } else if (match.carrier[0] != me && validId(match.carrier[0])) put(2, 2, M(match.carrier[0]).p + vec3(0, 1.0f, 0) - dirFromAngles(M(match.carrier[0]).yaw, 0) * .28f, -M(match.carrier[0]).yaw); ring(match.mark[1], 3, {.35f, .9f, .45f}); beam(match.mark[1], {.35f, .9f, .45f}); }
    if (match.task == T_DEFEND) { put(3, 2, match.mark[0], .4f); ring(match.mark[0], 5.5f, match.score[1] > 40 ? gold : vec3(1, .25f, .12f)); } if (match.task == T_EXTRACT) ring(match.mark[0], 5, {.35f, .9f, .45f});
    if (match.mode == G_HILL) ring(match.mark[0], 5, match.carrier[0] == 0 || match.carrier[0] == 1 ? COLORS[match.carrier[0]] : match.carrier[0] == 2 ? vec3(1, .2f, .15f) : vec3(.9f, .9f, .85f));
    if (match.mode == G_FLAGS) for (int f = 0; f < 2; f++) { if (match.carrier[f] < 0) { put(0, f, match.mark[f], .3f); beam(match.mark[f], COLORS[f]); } else if (match.carrier[f] != me && validId(match.carrier[f])) { const Member& m = M(match.carrier[f]); put(0, f, m.p + vec3(0, .7f, 0) - dirFromAngles(m.yaw, 0) * .25f, -m.yaw); } }
}
}
