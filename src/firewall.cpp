#include "firewall.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <netfw.h>
#include <shellapi.h>
#include <atomic>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>

namespace firewall {
namespace {
std::atomic<State> now{State::Checking}; std::atomic<bool> prompt{false}, refused{false};
constexpr long ANY_PROTOCOL = 256, PROFILES[] = {NET_FW_PROFILE2_DOMAIN, NET_FW_PROFILE2_PRIVATE, NET_FW_PROFILE2_PUBLIC};
template <class T> struct Com { T* p = nullptr; Com() = default; Com(const Com&) = delete; Com& operator=(const Com&) = delete; ~Com() { if (p) p->Release(); } T* operator->() const { return p; } void** out() { return reinterpret_cast<void**>(&p); } };
struct Str { BSTR b = nullptr; Str() = default; explicit Str(const wchar_t* s) : b(SysAllocString(s)) {} Str(const Str&) = delete; Str& operator=(const Str&) = delete; ~Str() { SysFreeString(b); } };
struct Apartment { HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); ~Apartment() { if (SUCCEEDED(hr)) CoUninitialize(); } };

std::wstring self() { wchar_t b[1024]; DWORD n = GetModuleFileNameW(nullptr, b, 1024); return {b, n}; }
bool policy(Com<INetFwPolicy2>& p) { return SUCCEEDED(CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER, __uuidof(INetFwPolicy2), p.out())); }
// Every enabled inbound rule that names exactly this exe and covers UDP.
bool eachRule(INetFwRules* rules, const std::function<void(INetFwRule*, long profiles, bool allows)>& f) {
    const std::wstring me = self(); Com<IUnknown> u; Com<IEnumVARIANT> e; if (FAILED(rules->get__NewEnum(&u.p)) || FAILED(u->QueryInterface(__uuidof(IEnumVARIANT), e.out()))) return false;
    for (;;) {
        VARIANT v; VariantInit(&v); ULONG got = 0; if (e->Next(1, &v, &got) != S_OK || !got) return true;
        Com<INetFwRule> r; if (v.vt == VT_DISPATCH && v.pdispVal) v.pdispVal->QueryInterface(__uuidof(INetFwRule), r.out()); VariantClear(&v); if (!r.p) continue;
        Str app; if (FAILED(r->get_ApplicationName(&app.b)) || !app.b) continue; wchar_t path[1024]; if (!ExpandEnvironmentStringsW(app.b, path, 1024) || _wcsicmp(path, me.c_str())) continue;
        NET_FW_RULE_DIRECTION d; VARIANT_BOOL on = VARIANT_FALSE; long proto = 0, prof = 0; NET_FW_ACTION a; if (FAILED(r->get_Direction(&d)) || FAILED(r->get_Enabled(&on)) || FAILED(r->get_Protocol(&proto)) || FAILED(r->get_Profiles(&prof)) || FAILED(r->get_Action(&a))) continue;
        if (d == NET_FW_RULE_DIR_IN && on && (proto == NET_FW_IP_PROTOCOL_UDP || proto == ANY_PROTOCOL)) f(r.p, prof, a == NET_FW_ACTION_ALLOW);
    }
}
State look() { // when the firewall cannot be read at all, assume the best and let the game try
    Apartment com; Com<INetFwPolicy2> p; if (!policy(p)) return State::Open; long active = 0; if (FAILED(p->get_CurrentProfileTypes(&active))) return State::Open;
    long guarded = 0; for (long k : PROFILES) { VARIANT_BOOL on = VARIANT_FALSE; if ((active & k) && SUCCEEDED(p->get_FirewallEnabled(NET_FW_PROFILE_TYPE2(k), &on)) && on) guarded |= k; } if (!guarded) return State::Open;
    Com<INetFwRules> rules; if (FAILED(p->get_Rules(&rules.p))) return State::Open; long allowed = 0, blocked = 0; if (!eachRule(rules.p, [&](INetFwRule*, long prof, bool allows) { (allows ? allowed : blocked) |= prof; })) return State::Open;
    return (guarded & ~allowed) || (guarded & blocked) ? State::Blocked : State::Open; // a block always beats an allow
}
}

void check() { now = State::Checking; std::thread([] { now = look(); }).detach(); }
State state() { return now; }
bool asking() { return prompt; }
bool declined() { return refused; }
void ask() {
    HWND window = GetActiveWindow();
    if (prompt.exchange(true)) return; refused = false;
    std::thread([window] {
        Apartment com; std::wstring exe = self(); SHELLEXECUTEINFOW s{}; s.cbSize = sizeof s; s.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC; s.hwnd = window; s.lpVerb = L"runas"; s.lpFile = exe.c_str(); s.lpParameters = L"--allow-network"; s.nShow = SW_HIDE;
        if (ShellExecuteExW(&s) && s.hProcess) { WaitForSingleObject(s.hProcess, 20000); CloseHandle(s.hProcess); } State r = look(); refused = r != State::Open; now = r; prompt = false;
    }).detach();
}
int allow() { // only ever touches rules that name this exe; other PCs must be on the same local network
    Apartment com; Com<INetFwPolicy2> p; Com<INetFwRules> rules; if (!policy(p) || FAILED(p->get_Rules(&rules.p))) return 1; long allowed = 0; bool failed = false;
    if (!eachRule(rules.p, [&](INetFwRule* r, long prof, bool allows) { if (allows) allowed |= prof; else if (FAILED(r->put_Enabled(VARIANT_FALSE))) failed = true; }) || failed) return 2;
    if ((allowed & 7) == 7) return 0; Com<INetFwRule> r; if (FAILED(CoCreateInstance(__uuidof(NetFwRule), nullptr, CLSCTX_INPROC_SERVER, __uuidof(INetFwRule), r.out()))) return 3;
    Str name(L"Golden Hour (play on your network)"), about(L"Lets PCs on the same local network find and join Golden Hour rooms."), app(self().c_str()), from(L"LocalSubnet");
    if (FAILED(r->put_Name(name.b)) || FAILED(r->put_Description(about.b)) || FAILED(r->put_ApplicationName(app.b)) || FAILED(r->put_Protocol(NET_FW_IP_PROTOCOL_UDP)) || FAILED(r->put_RemoteAddresses(from.b)) || FAILED(r->put_Direction(NET_FW_RULE_DIR_IN)) || FAILED(r->put_Profiles(7)) || FAILED(r->put_Action(NET_FW_ACTION_ALLOW)) || FAILED(r->put_Enabled(VARIANT_TRUE))) return 4;
    return FAILED(rules->Add(r.p)) ? 5 : 0;
}
int report() { State s = look(); fprintf(stderr, "firewall: %s\n", s == State::Open ? "open" : "blocked"); return s == State::Open ? 0 : 1; }
}
