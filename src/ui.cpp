#include "ui.h"
#include "gl.h"
#include <map>
namespace {
struct Glyph { float x0, y0, x1, y1; float ox, oy, w, h, adv; };
constexpr int A = 2048; std::vector<uint8_t> atlas(size_t(A)* A); int penX = 1, penY = 1, rowH = 0, new0 = 0, new1 = A; // rows changed since the last upload
std::map<uint64_t, Glyph> glyphs; std::map<uint32_t, HFONT> fonts; HDC dc;
const Glyph& glyph(wchar_t ch, int px, Face f) {
    uint64_t key = uint64_t(px) << 32 | uint64_t(f) << 24 | ch; auto it = glyphs.find(key); if (it != glyphs.end()) return it->second;
    if (!dc) dc = CreateCompatibleDC(nullptr); uint32_t fk = uint32_t(px) << 4 | f; static const wchar_t* names[] = {L"Bahnschrift", L"Bahnschrift SemiBold", L"Bahnschrift"}; static const int wt[] = {400, 600, 700};
    if (!fonts[fk]) fonts[fk] = CreateFontW(-px, 0, 0, 0, wt[f], 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, 0, ANTIALIASED_QUALITY, 0, names[f]); SelectObject(dc, fonts[fk]);
    GLYPHMETRICS gm{}; MAT2 id{{0, 1}, {0, 0}, {0, 0}, {0, 1}}; DWORD n = GetGlyphOutlineW(dc, ch, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &id); std::vector<uint8_t> b(n == GDI_ERROR ? 0 : n); if (!b.empty()) GetGlyphOutlineW(dc, ch, GGO_GRAY8_BITMAP, &gm, n, b.data(), &id);
    int gw = b.empty() ? 0 : int(gm.gmBlackBoxX), gh = b.empty() ? 0 : int(gm.gmBlackBoxY), pitch = (gw + 3) & ~3; if (penX + gw + 2 > A) { penX = 1; penY += rowH + 2; rowH = 0; } if (penY + gh + 2 > A) { std::fill(atlas.begin(), atlas.end(), 0); penX = penY = 1; rowH = 0; glyphs.clear(); new0 = 0; new1 = A; }
    for (int y = 0; y < gh; y++) for (int x = 0; x < gw; x++) atlas[size_t(penY + y) * A + penX + x] = uint8_t(std::min(255, b[size_t(y) * pitch + x] * 255 / 64));
    Glyph g{float(penX) / A, float(penY) / A, float(penX + gw) / A, float(penY + gh) / A, float(gm.gmptGlyphOrigin.x), float(gm.gmptGlyphOrigin.y), float(gw), float(gh), float(gm.gmCellIncX)}; if (gh) { new0 = std::min(new0, penY); new1 = std::max(new1, penY + gh); } penX += gw + 2; rowH = std::max(rowH, gh); return glyphs[key] = g;
}
}
static UiVert mk(vec2 p, float u, float v, Col c) { auto b = [](float x) { return uint8_t(sat(x) * 255 + .5f); }; return {p.x, p.y, u, v, {b(c.r), b(c.g), b(c.b), b(c.a)}}; }
void Ui::begin(int W, int H) { v.clear(); w = W; h = H; s = std::min(H / 595.f, W / 1050.f); }
void Ui::quad(vec2 a, vec2 b, vec2 c, vec2 d, Col ca, Col cb, Col cc, Col cd) { UiVert q[4] = {mk(a * s, -1, 0, ca), mk(b * s, -1, 0, cb), mk(c * s, -1, 0, cc), mk(d * s, -1, 0, cd)}; for (int i : {0, 1, 2, 0, 2, 3}) v.push_back(q[i]); }
void Ui::line(vec2 a, vec2 b, float t, Col c) { vec2 d = b - a; float l = len(d); if (l < 1e-5f) return; vec2 n = {-d.y / l * t / 2, d.x / l * t / 2}; quad(a - n, b - n, b + n, a + n, c, c, c, c); }
void Ui::arc(vec2 c, float r, float t, float a0, float a1, Col col) { int n = std::max(12, int((a1 - a0) * r * s / 5)); for (int k = 0; k < n; k++) { float a = mix(a0, a1, float(k) / n), b = mix(a0, a1, float(k + 1) / n); auto P = [&](float an, float R) { return vec2{c.x + std::cos(an) * R, c.y + std::sin(an) * R}; }; quad(P(a, r - t / 2), P(b, r - t / 2), P(b, r + t / 2), P(a, r + t / 2), col, col, col, col); } }
float Ui::width(const std::wstring& t, float size, Face f, float tr) { float x = 0; int px = std::max(6, int(size * s + .5f)); for (wchar_t c : t) x += glyph(c, px, f).adv + tr * s; return x / s - tr; }
void Ui::text(const std::wstring& t, float x, float y, float size, Face f, Col c, float al, float tr, bool shadow) {
    if (c.a <= .004f) return; int px = std::max(6, int(size * s + .5f)); float cx = std::round((x - width(t, size, f, tr) * al) * s), base = std::round(y * s + px * .355f);
    for (wchar_t ch : t) { Glyph g = glyph(ch, px, f); float X = std::round(cx + g.ox), Y = base - g.oy; auto put = [&](float dx, float dy, Col k) { UiVert q[4] = {mk({X + dx, Y + dy}, g.x0, g.y0, k), mk({X + dx + g.w, Y + dy}, g.x1, g.y0, k), mk({X + dx + g.w, Y + dy + g.h}, g.x1, g.y1, k), mk({X + dx, Y + dy + g.h}, g.x0, g.y1, k)}; for (int i : {0, 1, 2, 0, 2, 3}) v.push_back(q[i]); }; if (g.w > 0) { if (shadow) { put(0, std::max(1.f, s), {0, 0, 0, c.a * .42f}); put(s * .7f, s * .7f, {0, 0, 0, c.a * .22f}); } put(0, 0, c); } cx += g.adv + tr * s; }
}
void Ui::warm(int W, int H) {
    begin(W, H); static const std::vector<float> SIZES[3] = {{10.5f, 10.6f, 11, 11.5f, 11.8f, 12, 12.5f, 13, 14, 14.5f, 15, 16.6f, 17}, {9.5f, 9.8f, 10, 10.2f, 10.6f, 11, 11.2f, 11.5f, 12, 12.5f, 13, 14, 16, 16.6f, 19.4f, 19.5f, 20}, {11, 12, 14}};
    auto make = [&](float size, int f, wchar_t a, wchar_t b) { for (wchar_t c = a; c <= b && penY < A * 3 / 4; c++) glyph(c, std::max(6, int(size * s + .5f)), Face(f)); }; for (int f = 0; f < 3; f++) for (float size : SIZES[f]) make(size, f, L' ', L'~'); for (float size : {42.f, 44.f, 60.f}) make(size, F_SEMI, L'0', L'9');
}
void Ui::flush() { if (new1 > new0) { render::uiTexture(A, A, atlas.data(), new0, new1); new0 = A; new1 = 0; } render::drawUi(v, w, h); }
