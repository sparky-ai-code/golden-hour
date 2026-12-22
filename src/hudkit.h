// Shared 2D building blocks for the HUD and the multiplayer screens.
#pragma once
#include "game.h"
inline const Col WHITE{1, .97f, .91f}, GOLD{1, .76f, .40f}, HOT{1, .43f, .27f}, DIM{.78f, .75f, .70f}, GOOD{.45f, .85f, .45f};
void diamond(Ui& u, vec2 c, float r, float t, Col k); void fillDiamond(Ui& u, vec2 c, float r, Col k); void title(Ui& u, const std::wstring& t, float x, float y, float size, float track, float a, float al);
bool project(const Ui& u, vec3 p, vec2& out);
float keycap(Ui& u, const wchar_t* k, float x, float y, float a);
bool item(Ui& u, const Input& in, float x, float y, float w, const std::wstring& label, const std::wstring& sub, int id);
std::vector<std::wstring> wrap(Ui& u, const std::wstring& text, float size, Face f, float width);
