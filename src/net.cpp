#include "net.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <deque>
#include <random>

namespace net {
Callbacks on; bool loopbackOnly = false; bool skipLoopback = false; bool hearBroadcast = true; float simulateLoss = 0;
namespace {
constexpr uint32_t MAGIC = 0x314C4847; constexpr int PORT = 47010, PORTS = 5; constexpr size_t MTU = 1200, REL_BUDGET = 620; constexpr float TICK = 1 / 30.f, TIMEOUT = 8;
enum Kind : uint8_t { DISCOVER = 1, ROOM, JOIN, WELCOME, REFUSE, DATA, BYE };
struct Peer {
    int id = -1; Addr at; uint32_t token = 0; float silent = 0; std::deque<std::vector<uint8_t>> out; uint16_t outFirst = 0, inNext = 0; uint32_t stateSeq = 0, stateSeen = 0; std::vector<uint8_t> state; bool ackDue = false; size_t lastSentUpTo = 0;
    uint16_t echo = 0; float rtt = 0; float age = 0;
};
SOCKET sock = INVALID_SOCKET; Role now = Role::Off; std::map<int, Peer> peers; std::vector<Room> found; std::wstring secret; Totals tot; float tick = 0, ask = 0, clock_ = 0;
struct Net4 { uint32_t ip, mask; }; std::vector<Net4> nets; float netsAge = 99; Room target; std::wstring tryCode, tryName; float trying = 0, retry = 0; uint32_t joinNonce = 0;
struct Strikes { int n = 0; float until = 0; }; std::map<uint32_t, Strikes> strikes; std::map<uint32_t, std::pair<uint32_t, int>> admitted; // per address: join nonce -> player id, so a repeated request is not a second player
std::mt19937 rng{std::random_device{}()};

bool wsa() { static bool ok = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d) == 0; }(); return ok; }
void refreshNets() { // every local IPv4 link: Wi-Fi, cable, hotspot, or a direct cable with self-assigned addresses
    netsAge = 0; nets.clear(); nets.push_back({0x7F000001, 0xFF000000}); if (loopbackOnly) return; INTERFACE_INFO i[32]; DWORD n = 0; SOCKET s = sock != INVALID_SOCKET ? sock : socket(AF_INET, SOCK_DGRAM, 0);
    if (WSAIoctl(s, SIO_GET_INTERFACE_LIST, nullptr, 0, i, sizeof i, &n, nullptr, nullptr) == 0) for (DWORD k = 0; k < n / sizeof(INTERFACE_INFO); k++) { if (!(i[k].iiFlags & IFF_UP) || (i[k].iiFlags & IFF_LOOPBACK)) continue; uint32_t ip = ntohl(i[k].iiAddress.AddressIn.sin_addr.s_addr), m = ntohl(i[k].iiNetmask.AddressIn.sin_addr.s_addr); if (ip && m) nets.push_back({ip, m}); } if (s != sock) closesocket(s);
}
bool onLink(uint32_t ip) { for (auto& n : nets) if ((ip & n.mask) == (n.ip & n.mask)) return true; return false; }
void raw(Addr a, const std::vector<uint8_t>& b) { sockaddr_in s{}; s.sin_family = AF_INET; s.sin_port = htons(a.port); s.sin_addr.s_addr = htonl(a.ip); sendto(sock, reinterpret_cast<const char*>(b.data()), int(b.size()), 0, reinterpret_cast<sockaddr*>(&s), sizeof s); tot.sent++; }
Writer head(Kind k) { Writer w; w.u32(MAGIC).u8(k); return w; }
bool open(bool listen) {
    if (!wsa()) return false; if (sock != INVALID_SOCKET) closesocket(sock); sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (sock == INVALID_SOCKET) return false;
    u_long nb = 1; ioctlsocket(sock, FIONBIO, &nb); BOOL yes = 1, no = 0; DWORD n = 0; setsockopt(sock, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<char*>(&yes), sizeof yes); if (listen) setsockopt(sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<char*>(&yes), sizeof yes); WSAIoctl(sock, SIO_UDP_CONNRESET, &no, sizeof no, nullptr, 0, &n, nullptr, nullptr); int buf = 1 << 19; setsockopt(sock, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<char*>(&buf), sizeof buf);
    for (int k = 0; k < (listen ? PORTS : 1); k++) { sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(loopbackOnly ? INADDR_LOOPBACK : INADDR_ANY); a.sin_port = htons(uint16_t(listen ? PORT + k : 0)); if (bind(sock, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0) { refreshNets(); return true; } } closesocket(sock); sock = INVALID_SOCKET; return false;
}
void shout() { auto b = head(DISCOVER).u8(PROTOCOL).b; for (auto& n : nets) for (int k = 0; k < PORTS; k++) { bool lo = n.ip >> 24 == 127; if (lo && skipLoopback) continue; raw({lo ? n.ip : n.ip | ~n.mask, uint16_t(PORT + k)}, b); } if (!loopbackOnly) for (int k = 0; k < PORTS; k++) raw({0xFFFFFFFF, uint16_t(PORT + k)}, b); }
// Some routers and hotspots swallow broadcasts between Wi-Fi devices, so also knock on each address of the local /24, a few at a time.
void sweep(float dt) {
    if (loopbackOnly) return; constexpr float RATE = 170, REST = 5; static float due = 0, rest = 0; static size_t net = 0; static uint32_t last = 0; if ((rest -= dt) > 0) return; auto b = head(DISCOVER).u8(PROTOCOL).b;
    for (due = std::min(due + dt * RATE, 24.f); due >= 1; due--) { while (net < nets.size() && (nets[net].ip >> 24 == 127 || nets[net].ip >> 16 == 0xA9FE)) net++; if (net >= nets.size()) { net = 0; last = 0; rest = REST; due = 0; return; } uint32_t ip = (nets[net].ip & ~255u) | ++last; if (onLink(ip)) raw({ip, uint16_t(PORT)}, b); if (last >= 254) { net++; last = 0; } }
}
void flush(Peer& p) {
    Writer w = head(DATA); w.u32(p.token).u16(p.inNext).u16(p.outFirst).u16(int(clock_ * 1000) & 65535).u16(p.echo); size_t at = w.b.size(), used = 0; w.u8(0); int n = 0; for (auto& m : p.out) { if (n && used + m.size() > REL_BUDGET) break; if (n == 255) break; w.u16(int(m.size())).raw(m.data(), m.size()); used += m.size() + 2; n++; } w.b[at] = uint8_t(n); if (size_t(n) <= p.lastSentUpTo) tot.resent += size_t(n); p.lastSentUpTo = size_t(n);
    if (!p.state.empty() && w.b.size() + p.state.size() + 4 > MTU) { raw(p.at, w.u32(0).b); w = head(DATA); w.u32(p.token).u16(p.inNext).u16(p.outFirst).u16(int(clock_ * 1000) & 65535).u16(p.echo).u8(0); }
    if (p.state.empty()) w.u32(0); else { w.u32(++p.stateSeq).raw(p.state.data(), p.state.size()); p.state.clear(); } raw(p.at, w.b);
}
void drop(int id, bool tell) { auto it = peers.find(id); if (it == peers.end()) return; if (tell) for (int k = 0; k < 3; k++) raw(it->second.at, head(BYE).u32(it->second.token).b); peers.erase(it); for (auto a = admitted.begin(); a != admitted.end();) a = a->second.second == id ? admitted.erase(a) : std::next(a); }
void data(Peer& p, Reader& r) {
    p.silent = 0; int ack = r.u16(), first = r.u16(); int stamp = r.u16(), back = r.u16(); p.echo = uint16_t(stamp); if (back) { int ms = (int(clock_ * 1000) - back) & 65535; if (ms < 5000) p.rtt = p.rtt > 0 ? mix(p.rtt, float(ms), .1f) : float(ms); }
    int done = int16_t(uint16_t(ack - p.outFirst)); while (done-- > 0 && !p.out.empty()) { p.out.pop_front(); p.outFirst++; if (p.lastSentUpTo) p.lastSentUpTo--; }
    int n = r.u8(); int id = p.id; for (int k = 0; k < n && !r.bad; k++) { size_t len = size_t(r.u16()); if (len > r.n) { r.bad = true; break; } Reader m(r.p, len); r.p += len; r.n -= len; if (uint16_t(first + k) != p.inNext) continue; p.inNext++; p.ackDue = true; if (on.message) on.message(id, m); if (!peers.count(id)) return; }
    uint32_t seq = r.u32(); if (r.bad || !seq || seq <= p.stateSeen) return; p.stateSeen = seq; if (on.state) on.state(id, r);
}
bool sameCode(std::wstring a) { std::wstring c; for (wchar_t ch : a) if (iswalnum(ch)) c += wchar_t(towupper(ch)); return c == secret; }
void hostPacket(Addr from, Kind k, Reader& r) {
    if (k == DISCOVER) { Room me; if (on.describe) on.describe(me); raw(from, head(ROOM).u8(PROTOCOL).str(me.name).str(me.host).u8(me.mode).u8(me.map).u8(me.players).u8(me.phase).b); return; }
    if (k == JOIN) { int ver = r.u8(); uint32_t nonce = r.u32(); std::wstring c = r.str(16), name = r.str(16); if (r.bad) return; auto refuse = [&](Refusal why) { raw(from, head(REFUSE).u32(nonce).u8(int(why)).b); }; uint32_t key = from.ip ^ uint32_t(from.port) * 65537u;
        if (auto it = admitted.find(key); it != admitted.end() && it->second.first == nonce && peers.count(it->second.second)) { auto& p = peers[it->second.second]; raw(from, head(WELCOME).u32(nonce).u32(p.token).u8(p.id).b); return; }
        if (ver != PROTOCOL) return refuse(Refusal::Version); auto& st = strikes[from.ip]; if (st.until > clock_) return refuse(Refusal::Blocked); if (!sameCode(c)) { if (++st.n >= 6) st = {0, clock_ + 20}; return refuse(Refusal::WrongCode); } st = {};
        for (auto& [id, p] : peers) if (p.at == from) { int old = id; drop(old, false); if (on.left) on.left(old); break; } int id = on.joined ? on.joined(name) : -1; if (id < 0) return refuse(Refusal::Full); Peer p; p.id = id; p.at = from; p.token = rng() | 1; peers[id] = p; admitted[key] = {nonce, id}; raw(from, head(WELCOME).u32(nonce).u32(p.token).u8(id).b); return; }
    uint32_t t = r.u32(); for (auto& [id, p] : peers) if (p.at == from && p.token == t) { if (k == BYE) { int gone = id; drop(gone, false); if (on.left) on.left(gone); } else if (k == DATA) data(p, r); return; }
}
void close(Refusal why) { peers.clear(); now = Role::Browsing; found.clear(); ask = 0; if (on.closed) on.closed(why); }
void clientPacket(Addr from, Kind k, Reader& r) {
    if (k == ROOM) { Room m; m.at = from; m.compatible = r.u8() == PROTOCOL; m.name = r.str(28); m.host = r.str(16); m.mode = r.u8(); m.map = r.u8(); m.players = r.u8(); m.phase = r.u8(); if (r.bad) return; for (auto& f : found) if (f.at.port == from.port && (f.at == from || (f.name == m.name && f.host == m.host && f.players == m.players && f.mode == m.mode && f.at.ip != from.ip && (from.ip >> 24 == 127 || f.at.ip >> 24 == 127 || f.age < .9f)))) { Addr keep = f.at; f = m; f.at = keep; return; } if (found.size() < 24) found.push_back(m); return; }
    if (now == Role::Joining && from == target.at) { uint32_t n = r.u32(); if (n != joinNonce) return; if (k == REFUSE) { int w = r.u8(); close(r.bad ? Refusal::Closed : Refusal(std::min(w, int(Refusal::Blocked)))); return; } if (k == WELCOME) { Peer p; p.id = 0; p.at = from; p.token = r.u32(); int me = r.u8(); if (r.bad) return; peers.clear(); peers[0] = p; now = Role::Client; if (on.welcomed) on.welcomed(me); } return; }
    if (now == Role::Client) { auto it = peers.find(0); if (it == peers.end() || !(it->second.at == from) || r.u32() != it->second.token) return; if (k == BYE) close(Refusal::Closed); else if (k == DATA) data(it->second, r); }
}
}

bool host() { leave(); if (!open(true)) return false; static const wchar_t A[] = L"ABCDEFGHJKMNPQRSTUVWXYZ23456789"; secret.clear(); for (int k = 0; k < 5; k++) secret += A[rng() % 31]; now = Role::Host; strikes.clear(); return true; }
bool browse() { leave(); if (!open(false)) return false; now = Role::Browsing; ask = 0; return true; }
void join(const Room& r, const std::wstring& c, const std::wstring& name) { if (now != Role::Browsing) return; target = r; tryCode = c; tryName = name; trying = 0; retry = 0; joinNonce = rng(); now = Role::Joining; }
void leave() { std::vector<int> ids; for (auto& [id, p] : peers) ids.push_back(id); for (int id : ids) { for (auto& [i, p] : peers) if (i == id && !p.out.empty()) flush(p); drop(id, true); } if (sock != INVALID_SOCKET) { closesocket(sock); sock = INVALID_SOCKET; } now = Role::Off; found.clear(); admitted.clear(); secret.clear(); tick = 0; }
void poll(float dt) {
    clock_ += dt; if (sock == INVALID_SOCKET) return; if ((netsAge += dt) > 4) refreshNets(); static thread_local uint8_t buf[2048]; static std::uniform_real_distribution<float> u01(0, 1);
    for (int k = 0; k < 4000 && sock != INVALID_SOCKET; k++) { sockaddr_in a{}; int al = sizeof a; int n = recvfrom(sock, reinterpret_cast<char*>(buf), sizeof buf, 0, reinterpret_cast<sockaddr*>(&a), &al); if (n < 0) { if (WSAGetLastError() == WSAEMSGSIZE) continue; break; } Addr from{ntohl(a.sin_addr.s_addr), ntohs(a.sin_port)}; tot.received++; if (simulateLoss > 0 && u01(rng) < simulateLoss) { tot.dropped++; continue; } if (!onLink(from.ip)) { tot.dropped++; continue; } Reader r(buf, size_t(n)); if (r.u32() != MAGIC) continue; Kind kind = Kind(r.u8()); if (r.bad) continue; if (now == Role::Host) hostPacket(from, kind, r); else clientPacket(from, kind, r); }
    if (sock == INVALID_SOCKET) return;
    if (now == Role::Browsing) { for (auto& f : found) f.age += dt; std::erase_if(found, [](auto& f) { return f.age > 3.5f; }); if ((ask -= dt) <= 0) { ask = .8f; if (hearBroadcast) shout(); auto b = head(DISCOVER).u8(PROTOCOL).b; for (auto& f : found) raw(f.at, b); } sweep(dt); }
    if (now == Role::Joining) { trying += dt; if ((retry -= dt) <= 0) { retry = .3f; raw(target.at, head(JOIN).u8(PROTOCOL).u32(joinNonce).str(tryCode).str(tryName).b); } if (trying > 4) close(Refusal::NoAnswer); }
    std::vector<int> dead; for (auto& [id, p] : peers) { p.silent += dt; if (p.silent > TIMEOUT) dead.push_back(id); } for (int id : dead) { if (now == Role::Client) { close(Refusal::Closed); return; } drop(id, true); if (on.left) on.left(id); }
    if ((tick += dt) >= TICK) { tick = std::fmod(tick, TICK); for (auto& [id, p] : peers) flush(p); }
}
Role role() { return now; }
const std::wstring& code() { return secret; }
const std::vector<Room>& rooms() { return found; }
void send(int to, const Writer& w) { auto it = peers.find(now == Role::Client ? 0 : to); if (it != peers.end() && it->second.out.size() < 4000) it->second.out.push_back(w.b); }
void broadcast(const Writer& w, int except) { for (auto& [id, p] : peers) if (id != except) send(id, w); }
void setState(int to, Writer w) { auto it = peers.find(now == Role::Client ? 0 : to); if (it != peers.end()) it->second.state = std::move(w.b); }
int ping(int id) { auto it = peers.find(now == Role::Client ? 0 : id); return it == peers.end() ? 0 : int(it->second.rtt); }
std::wstring adapterHint() { std::wstring s; for (auto& n : nets) if (n.ip >> 24 != 127) { if (!s.empty()) s += L",  "; s += std::to_wstring(n.ip >> 24) + L"." + std::to_wstring(n.ip >> 16 & 255) + L"." + std::to_wstring(n.ip >> 8 & 255) + L".x"; } return s; }
Totals totals() { return tot; }
}
