// Painted signs, posters and engravings, drawn once with GDI into one RGBA atlas.
#include "gl.h"
#include "world.h"

static const int R4[S_COUNT][4] = {{0, 0, 1024, 512}, {0, 512, 1024, 400}, {1024, 0, 512, 700}, {1536, 0, 400, 720}, {0, 920, 1024, 512}, {1024, 720, 512, 256}, {1024, 1000, 512, 512}, {1536, 1000, 512, 512}, {0, 1440, 1024, 256}, {0, 1700, 512, 128}, {1024, 1530, 1024, 320}, {1024, 1860, 1024, 180}, {0, 1840, 512, 200}};
UvRect signUv(Sign s) { const int* r = R4[s]; float k = 1.f / SIGN_ATLAS; return {r[0] * k, r[1] * k, (r[0] + r[2]) * k, (r[1] + r[3]) * k}; }

namespace {
struct Canvas { // coverage-only GDI surface composited into the colour atlas
    std::vector<uint32_t>& px; HDC dc; HBITMAP bmp; uint32_t* bits;
    Canvas(std::vector<uint32_t>& p) : px(p) {
        dc = CreateCompatibleDC(nullptr); BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), SIGN_ATLAS, -SIGN_ATLAS, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0); SelectObject(dc, bmp); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, 0xffffff); SelectObject(dc, GetStockObject(DC_BRUSH)); SelectObject(dc, GetStockObject(DC_PEN)); clear();
    }
    ~Canvas() { DeleteDC(dc); DeleteObject(bmp); }
    void clear() { GdiFlush(); std::memset(bits, 0, size_t(SIGN_ATLAS) * SIGN_ATLAS * 4); }
    void flush(int r, int g, int b, float opacity = 1, bool erase = false) {
        GdiFlush();
        for (size_t i = 0; i < px.size(); i++) {
            float a = (bits[i] & 255) / 255.f * opacity; if (a <= 0) continue; uint32_t o = px[i]; float oa = (o >> 24) / 255.f;
            if (erase) { px[i] = (o & 0xffffff) | uint32_t(oa * (1 - a) * 255) << 24; continue; }
            auto m = [&](int s, int c) { return uint32_t(mix(float(o >> s & 255), float(c), oa > 0 ? a : 1)); }; px[i] = m(0, r) | m(8, g) << 8 | m(16, b) << 16 | uint32_t(std::max(oa, a) * 255) << 24;
        }
        clear();
    }
    void text(const wchar_t* s, int cx, int cy, int h, const wchar_t* face, int weight, int spacing = 0, double angle = 0, int width = 0) {
        HFONT f = CreateFontW(-h, width, int(angle * 10), int(angle * 10), weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, face); HGDIOBJ old = SelectObject(dc, f);
        SetTextCharacterExtra(dc, spacing); SetTextAlign(dc, TA_CENTER | TA_BASELINE); TextOutW(dc, cx + spacing / 2, cy + int(h * .35), s, int(wcslen(s))); SelectObject(dc, old); DeleteObject(f);
    }
    void rect(int x, int y, int w, int h, int v = 255) { RECT r{x, y, x + w, y + h}; SetDCBrushColor(dc, RGB(v, v, v)); FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH)); }
    void disc(int cx, int cy, int r, int v = 255) { SetDCBrushColor(dc, RGB(v, v, v)); SetDCPenColor(dc, RGB(v, v, v)); Ellipse(dc, cx - r, cy - r, cx + r, cy + r); }
    void line(float x0, float y0, float x1, float y1, int w) { HPEN p = CreatePen(PS_SOLID, w, 0xffffff); HGDIOBJ o = SelectObject(dc, p); MoveToEx(dc, int(x0), int(y0), nullptr); LineTo(dc, int(x1), int(y1)); SelectObject(dc, o); DeleteObject(p); }
};
}

std::vector<uint32_t> renderSignAtlas() {
    std::vector<uint32_t> px(size_t(SIGN_ATLAS) * SIGN_ATLAS, 0); Canvas c(px); Rng r(3);
    auto org = [&](Sign s) { return std::pair{R4[s][0], R4[s][1]}; };
    { auto [x, y] = org(S_GRAFFITI); c.text(L"NON SONO", x + 512, y + 130, 152, L"Arial Black", 900, 8); c.text(L"I NOSTRI", x + 512, y + 330, 158, L"Arial Black", 900, 8); for (int k = 0; k < 13; k++) c.rect(x + 80 + r.i(860), y + 385, 5 + r.i(6), 20 + r.i(90)); c.flush(205, 22, 14); }
    { auto [x, y] = org(S_AURORA); c.rect(x, y, 1024, 400); c.flush(82, 62, 26); c.text(L"ALBERGO", x + 512, y + 92, 104, L"Georgia", 700, 14); c.text(L"AURORA", x + 512, y + 262, 214, L"Georgia", 700, 12); c.flush(250, 240, 214); }
    { auto [x, y] = org(S_AVVISO); c.rect(x, y, 512, 700); c.flush(232, 224, 204); c.rect(x, y, 512, 170); c.flush(24, 62, 128); c.text(L"AVVISO", x + 256, y + 86, 112, L"Arial", 800, 2); c.flush(246, 244, 234); c.text(L"COPRIFUOCO", x + 256, y + 232, 78, L"Arial", 800, -2); c.flush(204, 32, 30); c.text(L"DALLE 18:00", x + 256, y + 322, 66, L"Arial", 700, -1); c.flush(48, 46, 52); c.text(L"I Custodi vegliano", x + 256, y + 442, 40, L"Arial", 400); c.text(L"su di voi.", x + 256, y + 496, 40, L"Arial", 400); c.text(L"Restate in casa.", x + 256, y + 550, 40, L"Arial", 400); c.flush(84, 82, 86); }
    { auto [x, y] = org(S_ORO); c.rect(x, y, 400, 720); c.flush(206, 62, 40); c.text(L"ORO", x + 200, y + 96, 128, L"Georgia", 700, 2); c.disc(x + 200, y + 370, 134); for (int k = 0; k < 6; k++) c.rect(x + 40, y + 395 + k * 20, 320, 5 + k, 0); c.text(L"FESTIVAL DEL MARE", x + 200, y + 612, 34, L"Georgia", 700); c.flush(244, 214, 168); }
    { auto [x, y] = org(S_DAL); SetDCBrushColor(c.dc, 0xffffff); SetDCPenColor(c.dc, 0xffffff); Ellipse(c.dc, x + 2, y + 2, x + 1022, y + 1022); c.rect(x, y + 512, 1024, 520, 0); c.flush(22, 58, 38); c.rect(x + 0, y + 440, 1024, 28); c.flush(214, 150, 40); c.text(L"DAL 1921", x + 512, y + 300, 170, L"Georgia", 400, 6); c.flush(222, 164, 62); }
    { auto [x, y] = org(S_VIA); c.rect(x, y, 512, 256); c.flush(226, 220, 204); c.rect(x + 12, y + 12, 488, 232); c.rect(x + 18, y + 18, 476, 220, 0); c.text(L"VIA DEI FARI", x + 256, y + 100, 72, L"Georgia", 700); c.text(L"SESTIERE DEL PORTO", x + 256, y + 184, 32, L"Georgia", 400); c.flush(52, 66, 92); }
    { auto [x, y] = org(S_CLOCK); c.disc(x + 256, y + 256, 250); c.flush(214, 204, 180); const wchar_t* n[] = {L"XII", L"I", L"II", L"III", L"IIII", L"V", L"VI", L"VII", L"VIII", L"IX", L"X", L"XI"}; for (int k = 0; k < 12; k++) { double a = k * PI / 6; c.text(n[k], x + 256 + int(196 * std::sin(a)), y + 256 - int(196 * std::cos(a)), 52, L"Georgia", 700); } auto hand = [&](float a, float l, int w) { c.line(x + 256 - 30 * std::sin(a), y + 256 + 30 * std::cos(a), x + 256 + l * std::sin(a), y + 256 - l * std::cos(a), w); }; hand(2 * PI * 42 / 60, 176, 11); hand(2 * PI * 7.7f / 12, 118, 17); c.disc(x + 256, y + 256, 17); c.flush(38, 34, 32); }
    { auto [x, y] = org(S_ROSE); c.disc(x + 256, y + 256, 254); c.flush(112, 92, 68); static const int col[6][3] = {{168, 58, 40}, {196, 134, 44}, {52, 82, 120}, {78, 112, 72}, {150, 78, 92}, {206, 168, 92}}; for (int k = 0; k < 12; k++) { double a = k * PI / 6; POINT p[4] = {{x + 256 + int(70 * std::cos(a - .18)), y + 256 + int(70 * std::sin(a - .18))}, {x + 256 + int(222 * std::cos(a - .20)), y + 256 + int(222 * std::sin(a - .20))}, {x + 256 + int(222 * std::cos(a + .20)), y + 256 + int(222 * std::sin(a + .20))}, {x + 256 + int(70 * std::cos(a + .18)), y + 256 + int(70 * std::sin(a + .18))}}; SetDCBrushColor(c.dc, 0xffffff); Polygon(c.dc, p, 4); c.flush(col[k % 6][0], col[k % 6][1], col[k % 6][2]); } c.disc(x + 256, y + 256, 48); c.flush(200, 120, 50); }
    { auto [x, y] = org(S_GUN); c.text(L"MK-7 \"VESPER\"", x + 360, y + 60, 84, L"Arial", 800); c.text(L"5.7\u00d728   SAFE   SEMI   AUTO", x + 360, y + 140, 48, L"Arial", 700); c.text(L"N\u00b0 004417", x + 360, y + 204, 46, L"Arial", 700); c.flush(236, 234, 226); }
    { auto [x, y] = org(S_PISTOL); c.text(L"SCIROCCO 9", x + 256, y + 40, 60, L"Arial", 800); c.text(L"CAL. 9\u00d719   N\u00b0 1187", x + 256, y + 98, 34, L"Arial", 700); c.flush(220, 218, 210); }
    { auto [x, y] = org(S_DOCK); c.rect(x, y, 1024, 320); c.flush(30, 66, 92); c.rect(x + 14, y + 14, 996, 292); c.rect(x + 24, y + 24, 976, 272, 0); c.text(L"MOLO 7", x + 512, y + 160, 210, L"Arial Black", 900, 10); c.flush(238, 230, 208); }
    { auto [x, y] = org(S_STATION); c.rect(x, y, 1024, 180); c.flush(24, 52, 88); c.text(L"PORTO SOLENNE", x + 512, y + 90, 108, L"Arial", 800, 6); c.flush(244, 240, 228); }
    { auto [x, y] = org(S_TRACK); c.rect(x, y, 512, 200); c.flush(24, 52, 88); c.text(L"BINARIO 2", x + 256, y + 100, 84, L"Arial", 800, 1); c.flush(244, 240, 228); }
    // Weathering: chip flecks out of painted signs so they sit on the wall.
    for (int s : {S_GRAFFITI, S_AURORA}) for (int j = 0; j < R4[s][3]; j++) for (int i = 0; i < R4[s][2]; i++) { float n = noise3({i * .028f, j * .028f, s * 7.f}) * .6f + noise3({i * .11f, j * .11f, 3}) * .4f; if (n > (s == S_AURORA ? .70f : .73f)) { uint32_t& p = px[size_t(R4[s][1] + j) * SIGN_ATLAS + R4[s][0] + i]; p &= 0xffffff; } }
    return px;
}
