// Immediate-mode 2D: glyphs are rasterised from the system's Bahnschrift at the exact pixel size needed.
#pragma once
#include "render.h"
struct Col { float r, g, b, a = 1; Col fade(float k) const { return {r, g, b, a * k}; } };
enum Face { F_REG, F_SEMI, F_BOLD };
struct Ui {
    std::vector<UiVert> v; int w = 0, h = 0; float s = 1; // s = pixels per design unit (595 units tall)
    float W() const { return w / s; }
    void begin(int w, int h);
    void quad(vec2 a, vec2 b, vec2 c, vec2 d, Col ca, Col cb, Col cc, Col cd);
    void rect(float x, float y, float w, float h, Col c) { quad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, c, c, c, c); }
    void line(vec2 a, vec2 b, float t, Col c);
    void arc(vec2 c, float r, float t, float a0, float a1, Col col);
    float width(const std::wstring& t, float size, Face f, float track = 0);
    // align: 0 left, .5 centre, 1 right; y is the vertical middle of the capitals
    void text(const std::wstring& t, float x, float y, float size, Face f, Col c, float align = 0, float track = 0, bool shadow = true);
    void warm(int w, int h); // prepares every letter the game uses at this window size, so none has to be made in the middle of a fight
    void flush();
};
