// LAN transport: room discovery by local broadcast, invitation codes, and reliable + latest-state delivery over UDP.
// Packets are only accepted from machines on one of this computer's own subnets, so a room never faces the internet.
#pragma once
#include "core.h"
#include <map>

namespace net {
constexpr int MAX_PLAYERS = 10, PROTOCOL = 2;

struct Writer {
    std::vector<uint8_t> b;
    Writer& raw(const void* p, size_t n) { auto* q = static_cast<const uint8_t*>(p); b.insert(b.end(), q, q + n); return *this; }
    Writer& u8(int v) { b.push_back(uint8_t(v)); return *this; }
    Writer& u16(int v) { return u8(v & 255).u8(v >> 8 & 255); }
    Writer& u32(uint32_t v) { return u16(int(v & 65535)).u16(int(v >> 16)); }
    Writer& pos(vec3 p) { for (int k = 0; k < 3; k++) u16(int(std::lround(clampf(p[k], -320, 320) * 100))); return *this; }       // centimetres
    Writer& dir(vec3 d) { for (int k = 0; k < 3; k++) u8(int(std::lround(clampf(d[k], -1, 1) * 127))); return *this; }
    Writer& ang(float a) { return u16(int(std::lround(wrapAngle(a) / PI * 32767))); }
    Writer& unit(float v) { return u8(int(std::lround(sat(v) * 255))); }
    Writer& str(const std::wstring& s) { size_t n = std::min<size_t>(s.size(), 120); u8(int(n)); for (size_t k = 0; k < n; k++) u16(s[k]); return *this; }
};
struct Reader { // never reads past the end; `bad` latches so a malformed packet can be dropped as a whole
    const uint8_t* p; size_t n; bool bad = false;
    Reader(const uint8_t* d, size_t c) : p(d), n(c) {}
    int u8() { if (n < 1) { bad = true; return 0; } n--; return *p++; }
    int u16() { int a = u8(); return a | u8() << 8; }
    int i16() { return int16_t(u16()); }
    uint32_t u32() { uint32_t a = uint32_t(u16()); return a | uint32_t(u16()) << 16; }
    vec3 pos() { float x = i16() * .01f, y = i16() * .01f; return {x, y, i16() * .01f}; }
    vec3 dir() { float x = int8_t(u8()) / 127.f, y = int8_t(u8()) / 127.f; return {x, y, int8_t(u8()) / 127.f}; }
    float ang() { return i16() / 32767.f * PI; }
    float unit() { return u8() / 255.f; }
    std::wstring str(size_t maxLen) { size_t c = size_t(u8()); std::wstring s; for (size_t k = 0; k < c && !bad; k++) { int ch = u16(); if (s.size() < maxLen && ch >= 32 && ch != 127 && !(ch >= 0xD800 && ch < 0xE000) && ch != 0x202E) s += wchar_t(ch); } return s; }
};

struct Addr { uint32_t ip = 0; uint16_t port = 0; bool operator==(const Addr&) const = default; auto operator<=>(const Addr&) const = default; }; // host byte order
struct Room { Addr at; std::wstring name, host; int mode = 0, map = 0, players = 0, phase = 0; bool compatible = true; float age = 0; };
enum class Role { Off, Browsing, Joining, Client, Host };
enum class Refusal { None, WrongCode, Full, Version, Closed, NoAnswer, Blocked };

struct Callbacks { // the session layer above fills these in
    std::function<int(const std::wstring& name)> joined;             // host: returns the new player's id, or -1 if full
    std::function<void(int id)> left;                                // host
    std::function<void(int id)> welcomed;                            // client: our id
    std::function<void(Refusal)> closed;                             // client: join failed or room went away
    std::function<void(int from, Reader&)> message, state;           // reliable in order / latest only
    std::function<void(Room&)> describe;                             // host: fill in name, mode, players, phase
};
extern Callbacks on;
extern bool loopbackOnly;                                            // tests stay on 127.0.0.1

bool host();                                                         // opens a room and invents its code
bool browse();
void join(const Room& r, const std::wstring& code, const std::wstring& name);
void leave();
void poll(float dt);
Role role();
const std::wstring& code();
const std::vector<Room>& rooms();
void send(int to, const Writer& w);                                  // reliable; client ignores `to`
void broadcast(const Writer& w, int except = -1);                    // host, reliable
void setState(int to, Writer w);                                     // replaced every tick; the newest one wins
int ping(int id);                                                    // milliseconds
std::wstring adapterHint();                                          // e.g. "192.168.1.x", shown so people can compare networks
struct Totals { size_t sent = 0, received = 0, resent = 0, dropped = 0; };
Totals totals();
extern bool hearBroadcast;                                           // tests: false stands in for a router that swallows broadcasts
extern bool skipLoopback;                                            // tests: prove that real broadcast finds rooms
extern float simulateLoss;                                           // tests: fraction of incoming packets to discard
}
