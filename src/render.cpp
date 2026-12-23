#include "vis.h"
#include "render.h"
#include "gl.h"
#include "shaders.h"
#include "world.h"
#include <future>
#include <map>

[[noreturn]] void fatal(const std::string& msg);
void note(const std::string& msg);
Quality quality;
namespace render {
vec3 sunDir;
Stats stats; int failChecks = 0;
bool still = false;
namespace {
constexpr int SHADOW = 4096, DYN = 1024, CUBE = 128, PROBES = 4;
Prog pTex, pNoise, pSky, pGeo, pGeoSign, pDepth, pDepthSolid, pAO, pAOBlur, pVol, pLight, pGlass, pPart, pDecal, pTaa, pBlur, pDown, pUp, pExpo, pFinal, pUi;
GLuint emptyVao, texA, texB, texNoise, texSky, texSign, texSun, texDyn, texGi[3], texCube, texExpo[2], fboSun, fboDyn, fboExpo[2], ubo, boneBuf, partBuf, uiVao, uiBuf, uiTex, texBones;
int layer = 1024; // material texture size; halved on graphics cards that cannot hold the full set
int expoCur = 0; uint32_t frameNo = 0; mat4 sunVP, prevVP; bool havePrev = false;
struct GpuMesh { GLuint vao; int count; GLuint buf[2]; };
std::vector<GpuMesh> meshes;
struct Chunk { vec3 lo, hi; int first, count; float range; bool sign, wall; int part; }; // range = distance beyond which the chunk's triangles are sub-pixel
std::vector<Chunk> chunks, panes; int worldMesh = -1, glassMesh = -1;

struct FrameUbo { mat4 VP, invVP, prevVP, vmVP, invVmVP, sunVP, dynVP, view; float cam[4], sun[4], sunCol[4], res[4], jit[4], giLo[4], giSize[4]; float lp[24][4], lc[24][4], probe[4][4], misc[4]; };
struct Tex { GLuint id = 0, fbo = 0; int w = 0, h = 0; };
Tex target(int w, int h, GLenum fmt, bool linear = true) {
    Tex t; t.w = w; t.h = h; glCreateTextures(GL_TEXTURE_2D, 1, &t.id); glTextureStorage2D(t.id, 1, fmt, w, h); GLint f = linear ? GL_LINEAR : GL_NEAREST;
    glTextureParameteri(t.id, GL_TEXTURE_MIN_FILTER, f); glTextureParameteri(t.id, GL_TEXTURE_MAG_FILTER, f); glTextureParameteri(t.id, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTextureParameteri(t.id, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (fmt != GL_DEPTH_COMPONENT32F) { glCreateFramebuffers(1, &t.fbo); glNamedFramebufferTexture(t.fbo, GL_COLOR_ATTACHMENT0, t.id, 0); }
    return t;
}
void drop(Tex& t) { if (t.id) glDeleteTextures(1, &t.id); if (t.fbo) glDeleteFramebuffers(1, &t.fbo); t = {}; }
struct Targets { int w = 0, h = 0; Tex depth, alb, nrm, lit, ao, aoB, vol, volB, hist[2], blur, bloom[6]; GLuint gbuf = 0, over = 0; int cur = 0; } mainT, cubeT;
void resize(Targets& t, int w, int h) {
    if (t.w == w && t.h == h) return;
    for (Tex* x : {&t.depth, &t.alb, &t.nrm, &t.lit, &t.ao, &t.aoB, &t.vol, &t.volB, &t.hist[0], &t.hist[1], &t.blur}) drop(*x); for (auto& x : t.bloom) drop(x); if (t.gbuf) { glDeleteFramebuffers(1, &t.gbuf); glDeleteFramebuffers(1, &t.over); }
    t.w = w; t.h = h; int hw = (w + 1) / 2, hh = (h + 1) / 2; t.depth = target(w, h, GL_DEPTH_COMPONENT32F, false); t.alb = target(w, h, GL_RGBA8); t.nrm = target(w, h, GL_RGBA16, false); constexpr GLenum F = GL_R11F_G11F_B10F; /* half the memory traffic of RGBA16F, which is what limits built-in graphics */ t.lit = target(w, h, F); t.ao = target(hw, hh, GL_R8); t.aoB = target(hw, hh, GL_R8); t.vol = target(hw, hh, GL_RGBA16F); t.volB = target(hw, hh, GL_RGBA16F); t.hist[0] = target(w, h, F); t.hist[1] = target(w, h, F); t.blur = target(w, h, F);
    for (int k = 0; k < 6; k++) t.bloom[k] = target(std::max(1, w >> (k + 1)), std::max(1, h >> (k + 1)), GL_R11F_G11F_B10F);
    glCreateFramebuffers(1, &t.gbuf); glNamedFramebufferTexture(t.gbuf, GL_COLOR_ATTACHMENT0, t.alb.id, 0); glNamedFramebufferTexture(t.gbuf, GL_COLOR_ATTACHMENT1, t.nrm.id, 0); glNamedFramebufferTexture(t.gbuf, GL_DEPTH_ATTACHMENT, t.depth.id, 0); GLenum b[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1}; glNamedFramebufferDrawBuffers(t.gbuf, 2, b);
    glCreateFramebuffers(1, &t.over); glNamedFramebufferTexture(t.over, GL_COLOR_ATTACHMENT0, t.lit.id, 0); glNamedFramebufferTexture(t.over, GL_DEPTH_ATTACHMENT, t.depth.id, 0);
}
Prog prog(const char* n, const char* vs, const std::string& fs) { return {buildProgram(n, std::string(COMMON) + vs, fs.empty() ? "" : std::string(COMMON) + fs)}; }
void full(GLuint fbo, int w, int h) { glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h); glBindVertexArray(emptyVao); glDrawArrays(GL_TRIANGLES, 0, 3); }
GpuMesh vertexArray(const Mesh& m) {
    GLuint b[2], a; glCreateBuffers(2, b); glNamedBufferData(b[0], GLsizeiptr(std::max<size_t>(1, m.v.size()) * sizeof(Vertex)), m.v.empty() ? nullptr : m.v.data(), GL_STATIC_DRAW); glNamedBufferData(b[1], GLsizeiptr(std::max<size_t>(1, m.i.size()) * 4), m.i.empty() ? nullptr : m.i.data(), GL_STATIC_DRAW);
    glCreateVertexArrays(1, &a); glVertexArrayVertexBuffer(a, 0, b[0], 0, sizeof(Vertex)); glVertexArrayElementBuffer(a, b[1]);
    for (int k = 0; k < 5; k++) { glEnableVertexArrayAttrib(a, k); glVertexArrayAttribBinding(a, k, 0); }
    glVertexArrayAttribFormat(a, 0, 3, GL_FLOAT, 0, 0); glVertexArrayAttribFormat(a, 1, 4, GL_INT_2_10_10_10_REV, 1, 12); glVertexArrayAttribFormat(a, 2, 2, GL_FLOAT, 0, 16); glVertexArrayAttribFormat(a, 3, 4, GL_UNSIGNED_BYTE, 1, 24); glVertexArrayAttribFormat(a, 4, 4, GL_UNSIGNED_BYTE, 0, 28); return {a, int(m.i.size()), {b[0], b[1]}};
}
void uploadBones(const std::vector<mat4>& b) { glNamedBufferData(boneBuf, GLsizeiptr(b.size() * sizeof(mat4)), b.data(), GL_STREAM_DRAW); glTextureBuffer(texBones, GL_RGBA32F, boneBuf); glBindTextureUnit(13, texBones); }
// Group world triangles into small squares so off-screen parts of town are skipped.
void uploadWorld() {
    const Mesh& m = world.mesh; std::map<std::array<int, 2>, std::vector<uint32_t>> cells; static const float RANGE[4] = {1e9f, 62, 26, 1e9f};
    for (size_t t = 0; t < m.i.size(); t += 3) { vec3 c = (m.v[m.i[t]].p + m.v[m.i[t + 1]].p + m.v[m.i[t + 2]].p) / 3; int col = vis::column(c); bool far_ = col < 0 || col >= vis::NEAR_SIDE * vis::NEAR_SIDE; const Vertex &p = m.v[m.i[t]], &q = m.v[m.i[t + 1]], &r = m.v[m.i[t + 2]]; float edge = std::max(len(p.p - q.p), std::max(len(q.p - r.p), len(r.p - p.p))); int lod = p.mat == M_SIGN ? 3 : far_ || edge > vis::SMALL || p.mat == M_EMISSIVE ? 0 : edge > .085f || p.mat == M_LEAF || p.mat == M_CARPAINT ? 1 : 2; auto& v = cells[{lod, col}]; v.insert(v.end(), {m.i[t], m.i[t + 1], m.i[t + 2]}); }
    Mesh out; out.v = m.v; chunks.clear();
    for (auto& [k, v] : cells) { Chunk c{vec3(1e9f), vec3(-1e9f), int(out.i.size()), int(v.size()), RANGE[k[0]], k[0] == 3, k[0] == 0, vis::part(k[1], k[0])}; for (uint32_t i : v) { c.lo = vmin(c.lo, m.v[i].p); c.hi = vmax(c.hi, m.v[i].p); } chunks.push_back(c); out.i.insert(out.i.end(), v.begin(), v.end()); }
    auto put = [](int& slot, const Mesh& mesh) { if (slot < 0) { slot = upload(mesh); return; } GpuMesh& old = meshes[size_t(slot)]; glDeleteVertexArrays(1, &old.vao); glDeleteBuffers(2, old.buf); old = vertexArray(mesh); }; put(worldMesh, out);
    const Mesh& g = world.glass; std::map<int, std::vector<uint32_t>> squares; for (size_t t = 0; t < g.i.size(); t += 3) { auto& v = squares[vis::column((g.v[g.i[t]].p + g.v[g.i[t + 1]].p + g.v[g.i[t + 2]].p) / 3)]; v.insert(v.end(), {g.i[t], g.i[t + 1], g.i[t + 2]}); } Mesh gl; gl.v = g.v; panes.clear();
    for (auto& [k, v] : squares) { Chunk c{vec3(1e9f), vec3(-1e9f), int(gl.i.size()), int(v.size()), 1e9f, false, false, -1}; for (uint32_t i : v) { c.lo = vmin(c.lo, g.v[i].p); c.hi = vmax(c.hi, g.v[i].p); } panes.push_back(c); gl.i.insert(gl.i.end(), v.begin(), v.end()); } put(glassMesh, gl);
    fprintf(stderr, "world: %zu triangles, %zu chunks, %zu solids\n", out.i.size() / 3, chunks.size(), world.solids.size());
}
float drawReach = 1; // small details are dropped nearer when the picture is too coarse to show them
const vis::Seen* seen = nullptr; // what the walls leave visible from here
vec3 drawEye; // chunks draw near to far so early depth rejects hidden walls
void drawWorld(const mat4* vp, int signs = -1) { // signs: -1 everything, 0 opaque only, 1 alpha-tested only
    const float reach = vp ? drawReach : 1; std::vector<GLsizei> n; std::vector<const void*> off; if (vp) { vec3 eye = drawEye; std::sort(chunks.begin(), chunks.end(), [&](const Chunk& a, const Chunk& b) { auto d = [&](const Chunk& c) { return len(vmax(vmax(c.lo - eye, eye - c.hi), vec3(0))); }; return d(a) < d(b); }); } vec3 row[4]; float w[4]; if (vp) for (int r = 0; r < 4; r++) { row[r] = {vp->m[r], vp->m[4 + r], vp->m[8 + r]}; w[r] = vp->m[12 + r]; }
    for (auto& c : chunks) {
        if (signs >= 0 && c.sign != (signs == 1)) continue; if (vp && seen && c.part >= 0 && !seen->town[size_t(c.part)]) continue;
        if (vp) { if (len(vmax(vmax(c.lo - drawEye, drawEye - c.hi), vec3(0))) > c.range * reach) continue; bool out = false; for (int p = 0; p < 4 && !out; p++) { float s = p & 1 ? -1.f : 1.f; vec3 pn = row[3] + row[p >> 1] * s; float d = w[3] + w[p >> 1] * s; vec3 q(pn.x > 0 ? c.hi.x : c.lo.x, pn.y > 0 ? c.hi.y : c.lo.y, pn.z > 0 ? c.hi.z : c.lo.z); out = dot(pn, q) + d < 0; } if (out) continue; stats.tris += c.count / 3; }
        if (!n.empty() && (const char*)off.back() + n.back() * 4 == (const char*)(intptr_t)(c.first * 4)) n.back() += c.count; else { n.push_back(c.count); off.push_back((const void*)(intptr_t)(size_t(c.first) * 4)); }
    }
    glBindVertexArray(meshes[worldMesh].vao); for (size_t k = 0; k < n.size(); k++) glDrawElements(GL_TRIANGLES, n[k], GL_UNSIGNED_INT, off[k]);
}
bool outside(const mat4& vp, vec3 lo, vec3 hi) { for (int p = 0; p < 4; p++) { float s = p & 1 ? -1.f : 1.f; int r = p >> 1; vec3 pn = vec3(vp.m[3], vp.m[7], vp.m[11]) + vec3(vp.m[r], vp.m[4 + r], vp.m[8 + r]) * s; float d = vp.m[15] + vp.m[12 + r] * s; vec3 q(pn.x > 0 ? hi.x : lo.x, pn.y > 0 ? hi.y : lo.y, pn.z > 0 ? hi.z : lo.z); if (dot(pn, q) + d < 0) return true; } return false; }
void drawList(const Prog& p, const std::vector<Draw>& list) { for (auto& d : list) { if (d.count < 1) continue; p.i("uBase", d.bone); p.i("uStride", d.stride); glBindVertexArray(meshes[d.mesh].vao); glDrawElementsInstanced(GL_TRIANGLES, meshes[d.mesh].count, GL_UNSIGNED_INT, nullptr, d.count); } }
// Leaves out what is off screen or, for the picture itself, hidden behind walls.
std::vector<Draw> inSight(const std::vector<Draw>& list, const std::vector<mat4>& bones, const mat4& vp, const vis::Seen* s) {
    std::vector<Draw> o; auto see = [&](vec3 c, float r) { return !outside(vp, c - vec3(r), c + vec3(r)) && vis::actor(s, c, r); };
    for (auto& d : list) { if (d.r <= 0 || d.count < 1) o.push_back(d); else if (!d.stride) { if (see(d.c, d.r)) o.push_back(d); } else for (int k = 0, run = 0; k < d.count; k++) { bool ok = see(bones[size_t(d.bone + k)].col(3), d.r); if (ok && run) o.back().count++; else if (ok) { Draw n = d; n.bone += k; n.count = 1; o.push_back(n); } run = ok; } }
    return o;
}
GLuint shadowTex(int n) { GLuint t; glCreateTextures(GL_TEXTURE_2D, 1, &t); glTextureStorage2D(t, 1, GL_DEPTH_COMPONENT32F, n, n); glTextureParameteri(t, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTextureParameteri(t, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTextureParameteri(t, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE); glTextureParameteri(t, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL); return t; }
mat4 sunView(vec3 c) { return rigidInverse(lookAlong(c + sunDir * 110, -sunDir)); }
void put(float* d, vec3 v, float w) { d[0] = v.x; d[1] = v.y; d[2] = v.z; d[3] = w; }
void bindLighting() { glBindTextureUnit(5, texSun); glBindTextureUnit(6, texDyn); for (int k = 0; k < 3; k++) glBindTextureUnit(7 + k, texGi[k]); glBindTextureUnit(10, texSky); glBindTextureUnit(12, texCube); }
void bindMaterials() { glBindTextureUnit(0, texA); glBindTextureUnit(1, texB); glBindTextureUnit(2, texNoise); glBindTextureUnit(4, texSign); }
GiVolume giInfo;
void mark(const char* name) { // with profiling on, attributes GPU time since the previous mark to `name`
    if (!stats.profile) return; static LARGE_INTEGER last, f; LARGE_INTEGER t; glFinish(); QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); if (name) { double ms = double(t.QuadPart - last.QuadPart) * 1e3 / double(f.QuadPart); bool hit = false; for (auto& p : stats.passes) if (!strcmp(p.first, name)) p.second.push_back(ms), hit = true; if (!hit) stats.passes.push_back({name, {ms}}); } last = t;
}

void scene(Targets& t, const RenderScene& s, const mat4& view, mat4 proj, mat4 projVm, bool capture) {
    int w = t.w, h = t.h; FrameUbo u; vec2 jit{0, 0};
    if (!capture && !still) { auto hal = [](int i, int b) { float f = 1, r = 0; while (i) { f /= b; r += f * (i % b); i /= b; } return r; }; int k = int(frameNo % 8) + 1; jit = {(hal(k, 2) - .5f) * 2 / w, (hal(k, 3) - .5f) * 2 / h}; }
    mat4 clean = proj * view; for (mat4* p : {&proj, &projVm}) { p->m[8] -= jit.x; p->m[9] -= jit.y; }
    mat4 jm = T(jit.x, jit.y, 0); // re-applies this frame's jitter to last frame's clean matrix
    mat4 pv = havePrev && !capture ? prevVP : clean; { mat4 j; j.m[0] = 1; for (int c = 0; c < 4; c++) { pv.m[c * 4] += jm.m[12] * pv.m[c * 4 + 3]; pv.m[c * 4 + 1] += jm.m[13] * pv.m[c * 4 + 3]; } }
    u.VP = proj * view; u.invVP = inverse(u.VP); u.prevVP = pv; u.vmVP = projVm * view; u.invVmVP = inverse(u.vmVP); u.sunVP = sunVP; u.view = view; vec3 eye = drawEye = rigidInverse(view).col(3); seen = capture ? nullptr : vis::from(eye); drawReach = capture ? 1 : clampf(float(h) / 640, .4f, 1) * (quality.light ? .75f : 1);
    vec3 dc = eye + rigidInverse(view).dir({0, 0, -1}) * 12; mat4 dv = sunView(dc); { float tx = 44.f / DYN; dv.m[12] = std::floor(dv.m[12] / tx) * tx; dv.m[13] = std::floor(dv.m[13] / tx) * tx; } u.dynVP = ortho(44, 44, 40, 180) * dv;
    put(u.cam, eye, s.time); put(u.sun, sunDir, float(still ? 0 : frameNo & 1023)); put(u.sunCol, world.info().sky.sun, world.info().sky.haze); u.res[0] = float(w); u.res[1] = float(h); u.res[2] = 1.f / w; u.res[3] = 1.f / h; put(u.jit, {jit.x, jit.y, 0}, 0); put(u.giLo, giInfo.lo, 0); put(u.giSize, giInfo.size, 0);
    std::vector<PointLight> L = s.lights; { std::vector<PointLight> st; for (auto& l : world.lamps) { float fl = l.fire ? 1 + .25f * std::sin(s.time * 13 + l.p.x) + .2f * std::sin(s.time * 29) : 1; st.push_back({l.p, l.r, l.col * fl}); } std::sort(st.begin(), st.end(), [&](auto& a, auto& b) { return len(a.p - eye) - a.r < len(b.p - eye) - b.r; }); std::erase_if(st, [&](auto& l) { return outside(clean, l.p - vec3(l.r), l.p + vec3(l.r)); }); for (auto& l : st) if (L.size() < 24) L.push_back(l); }
    int nl = int(std::min<size_t>(24, L.size())); for (int k = 0; k < nl; k++) { put(u.lp[k], L[k].p, L[k].r); put(u.lc[k], L[k].c, 0); } for (int k = 0; k < PROBES; k++) put(u.probe[k], world.info().probe[k], 0);
    u.misc[0] = float(nl); u.misc[1] = quality.blur; u.misc[2] = quality.light && !capture; u.misc[3] = 0; glNamedBufferSubData(ubo, 0, sizeof u, &u); glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);
    uploadBones(s.bones);

    glEnable(GL_DEPTH_TEST); glDepthMask(1); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    if (!capture) { // moving things cast onto the static sun map through a small camera-centred map
        float one = 1; glClearNamedFramebufferfv(fboDyn, GL_DEPTH, 0, &one); glBindFramebuffer(GL_FRAMEBUFFER, fboDyn); glViewport(0, 0, DYN, DYN); glDepthFunc(GL_LESS); pDepthSolid.use(); pDepthSolid.m("uMVP", u.dynVP.m); drawList(pDepthSolid, inSight(s.world, s.bones, u.dynVP, nullptr));
    }
    mark("dynamic shadows"); float zero = 0, zc[4] = {0, 0, 0, 0}; glClearNamedFramebufferfv(t.gbuf, GL_DEPTH, 0, &zero); glClearNamedFramebufferfv(t.gbuf, GL_COLOR, 0, zc); glClearNamedFramebufferfv(t.gbuf, GL_COLOR, 1, zc);
    glBindFramebuffer(GL_FRAMEBUFFER, t.gbuf); glViewport(0, 0, w, h); glDepthFunc(GL_GREATER); bindMaterials();
    if (!s.view.empty() && !capture) { glDepthRange(.5, 1); pGeoSign.use(); pGeoSign.m("uMVP", u.vmVP.m); drawList(pGeoSign, s.view); }
    glDepthRange(0, .5); pGeo.use(); pGeo.m("uMVP", u.VP.m); if (!capture) drawList(pGeo, inSight(s.world, s.bones, clean, seen)); mark("g-buffer actors"); pGeo.i("uBase", 0); pGeo.i("uStride", 0); drawWorld(&u.VP, 0); pGeoSign.use(); pGeoSign.m("uMVP", u.VP.m); pGeoSign.i("uBase", 0); pGeoSign.i("uStride", 0); drawWorld(&u.VP, 1); mark("g-buffer town");
    if (!s.decals.empty() && !capture) {
        glDepthMask(0); glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); glNamedBufferData(partBuf, GLsizeiptr(s.decals.size() * sizeof(DecalGpu)), s.decals.data(), GL_STREAM_DRAW); glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, partBuf);
        pDecal.use(); glBindVertexArray(emptyVao); glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(s.decals.size())); glDisable(GL_BLEND); glDepthMask(1);
    }
    glDepthRange(0, 1); glDisable(GL_DEPTH_TEST); bindLighting();
    glBindTextureUnit(0, t.depth.id); glBindTextureUnit(1, t.nrm.id); glBindTextureUnit(2, texNoise);
    if (!capture) {
        pAO.use(); full(t.ao.fbo, t.ao.w, t.ao.h); pAOBlur.use(); glBindTextureUnit(0, t.ao.id); glBindTextureUnit(1, t.depth.id); full(t.aoB.fbo, t.ao.w, t.ao.h); mark("ambient occlusion");
        glBindTextureUnit(0, t.depth.id); pVol.use(); full(t.vol.fbo, t.vol.w, t.vol.h); pUp.use(); glBindTextureUnit(0, t.vol.id); full(t.volB.fbo, t.vol.w, t.vol.h); mark("volumetrics");
    }
    glBindTextureUnit(0, t.depth.id); glBindTextureUnit(1, t.alb.id); glBindTextureUnit(2, t.nrm.id); glBindTextureUnit(3, t.aoB.id); glBindTextureUnit(4, t.volB.id); glBindTextureUnit(11, t.hist[t.cur].id);
    pLight.use(); pLight.i("uCapture", capture); full(t.lit.fbo, w, h); mark("lighting");
    if (!capture) {
        glBindFramebuffer(GL_FRAMEBUFFER, t.over); glEnable(GL_DEPTH_TEST); glDepthMask(0); glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE); glDepthRange(0, .5);
        pGlass.use(); pGlass.m("uMVP", u.VP.m); pGlass.i("uBase", 0); pGlass.i("uStride", 0); glBindVertexArray(meshes[size_t(glassMesh)].vao); for (auto& c : panes) if (!outside(u.VP, c.lo, c.hi)) glDrawElements(GL_TRIANGLES, c.count, GL_UNSIGNED_INT, (const void*)(intptr_t)(size_t(c.first) * 4)); glDepthRange(0, 1);
        if (!s.parts.empty()) { glDisable(GL_DEPTH_TEST); glBindFramebuffer(GL_FRAMEBUFFER, t.lit.fbo); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glNamedBufferData(partBuf, GLsizeiptr(s.parts.size() * sizeof(PartGpu)), s.parts.data(), GL_STREAM_DRAW); glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, partBuf); glBindTextureUnit(0, t.depth.id); glBindTextureUnit(2, texNoise); pPart.use(); glBindVertexArray(emptyVao); glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(s.parts.size())); }
        glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); prevVP = clean; havePrev = true; mark("glass and particles");
    }
}
bool materials() { // paints every surface texture at the current size; false if the graphics card ran out of memory
    while (glGetError() != GL_NO_ERROR) {} if (texA) { glDeleteTextures(1, &texA); glDeleteTextures(1, &texB); } int levels = 1; while (layer >> levels) levels++; auto arr = [&](GLuint& t) { glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &t); glTextureStorage3D(t, levels, GL_RGBA8, layer, layer, M_TEXTURED_LAYERS); glTextureParameteri(t, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTextureParameterf(t, GL_TEXTURE_MAX_ANISOTROPY, 4); }; arr(texA); arr(texB);
    struct MP { float tile, amp, metal, rough, normal; }; // normal amplitude in metres per tile
    static const MP mp[M_COUNT] = {{3.0f, .030f, 0, 1, 1}, {2.6f, .030f, 0, 1, 1}, {1.35f, .050f, 0, 1, 1.15f}, {4.4f, .014f, 0, 1, 1}, {2, .010f, 0, 1, 1}, {1, .008f, 0, 1, 1}, {1, .008f, 0, 1, 1}, {1.6f, .05f, 0, 1, 1}, {1.5f, .003f, 0, 1, 1}, {.42f, .0006f, .40f, 1, 1}, {.050f, .0014f, 0, 1, 1}, {.07f, .0009f, 0, 1, 1}, {1.0f, .022f, 0, 1, 1}, {1.44f, .003f, 0, 1, 1}, {1.6f, .09f, 0, 1, 1}, {.62f, .022f, 0, 1, 1}, {8, .5f, 0, 1, 1}, {.45f, .003f, 0, 1, 1}, {1, .01f, 0, 1, 1}, {.42f, .0025f, .15f, 1, 1}, {1, .001f, 0, 1, 1}, {2.4f, .010f, .25f, 1, 1}};
    GLuint fbo; glCreateFramebuffers(1, &fbo); GLenum b2[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1}; glNamedFramebufferDrawBuffers(fbo, 2, b2); glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo); pTex.use();
    for (int k = 0; k < M_TEXTURED_LAYERS; k++) { glNamedFramebufferTextureLayer(fbo, GL_COLOR_ATTACHMENT0, texA, 0, k); glNamedFramebufferTextureLayer(fbo, GL_COLOR_ATTACHMENT1, texB, 0, k); pTex.i("uLayer", k); pTex.f("uTile", mp[k].tile); pTex.f("uAmp", mp[k].amp); full(fbo, layer, layer); glFlush(); }
    glGenerateTextureMipmap(texA); glGenerateTextureMipmap(texB); float P[32][4] = {}; for (int k = 0; k < M_COUNT; k++) { P[k][0] = mp[k].tile > 0 ? 1 / mp[k].tile : 1; P[k][1] = mp[k].metal; P[k][2] = mp[k].rough; P[k][3] = mp[k].normal; } for (const Prog& g : {pGeo, pGeoSign}) { g.use(); glUniform4fv(g.loc("uMatP"), 32, &P[0][0]); } glDeleteFramebuffers(1, &fbo); glFinish(); GLenum e = glGetError(); if (e) note("material textures at " + std::to_string(layer) + ": OpenGL error " + std::to_string(e)); return !e;
}
bool lighter() { if (layer <= 128) return false; layer /= 2; note("using lighter textures: " + std::to_string(layer)); return true; }
// Old drivers can drop the town's draw calls without reporting anything, which leaves only sky. The depth buffer tells: sky is exactly 0.
bool townDrawn(const Targets& t) {
    std::vector<float> d(size_t(t.w) * size_t(t.h)); glBindFramebuffer(GL_FRAMEBUFFER, t.gbuf); glPixelStorei(GL_PACK_ALIGNMENT, 4); glReadPixels(0, 0, t.w, t.h, GL_DEPTH_COMPONENT, GL_FLOAT, d.data()); size_t n = 0; for (float x : d) n += x > 0 && x <= .5f;
    bool ok = n > d.size() / 50; if (failChecks > 0) { failChecks--; ok = false; } if (!ok) note("the town did not draw: " + std::to_string(n) + " of " + std::to_string(d.size()) + " pixels, OpenGL error " + std::to_string(glGetError())); return ok;
}
} // namespace

void initCore() {
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE); glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS); glCreateVertexArrays(1, &emptyVao); glCreateBuffers(1, &ubo); glNamedBufferData(ubo, sizeof(FrameUbo), nullptr, GL_DYNAMIC_DRAW); glCreateBuffers(1, &boneBuf); glCreateTextures(GL_TEXTURE_BUFFER, 1, &texBones); glCreateBuffers(1, &partBuf);
    pUi = prog("ui", UI_VS, UI_FS); glCreateBuffers(1, &uiBuf); glCreateVertexArrays(1, &uiVao); glVertexArrayVertexBuffer(uiVao, 0, uiBuf, 0, sizeof(UiVert)); for (int k = 0; k < 3; k++) { glEnableVertexArrayAttrib(uiVao, k); glVertexArrayAttribBinding(uiVao, k, 0); } glVertexArrayAttribFormat(uiVao, 0, 2, GL_FLOAT, 0, 0); glVertexArrayAttribFormat(uiVao, 1, 2, GL_FLOAT, 0, 8); glVertexArrayAttribFormat(uiVao, 2, 4, GL_UNSIGNED_BYTE, 1, 16);
}
void initMaterials() {
    std::string L = LIGHT_LIB; pTex = prog("tex", FULL_VS, TEX_FS); pNoise = prog("noise", FULL_VS, NOISE_FS); pSky = prog("sky", FULL_VS, SKY_FS); pGeo = prog("geo", GEO_VS, GBUF_FS); pGeoSign = prog("geosign", GEO_VS, std::string("#define ALPHA_TEST\n") + GBUF_FS); pDepth = prog("depth", GEO_VS, DEPTH_FS); pDepthSolid = prog("depthsolid", GEO_VS, "void main(){}"); pAO = prog("ao", FULL_VS, AO_FS); pAOBlur = prog("aoblur", FULL_VS, AOBLUR_FS); pVol = prog("vol", FULL_VS, L + VOL_FS); pLight = prog("light", FULL_VS, L + LIGHT_FS); pGlass = prog("glass", GEO_VS, L + GLASS_FS); pPart = prog("part", (L + PART_VS).c_str(), PART_FS); pDecal = prog("decal", DECAL_VS, DECAL_FS); pTaa = prog("taa", FULL_VS, TAA_FS); pBlur = prog("blur", FULL_VS, BLUR_FS); pDown = prog("down", FULL_VS, DOWN_FS); pUp = prog("up", FULL_VS, UP_FS); pExpo = prog("expo", FULL_VS, EXPO_FS); pFinal = prog("final", FULL_VS, FINAL_FS);
    if (GLint kb = 0; glGetIntegerv(0x9047, &kb), glGetError() == GL_NO_ERROR && kb > 0) { note("graphics memory: " + std::to_string(kb / 1024) + " MB"); if (kb < 1200000) layer = 512; } // NVIDIA reports dedicated memory; other makers have no equal, so for them the checks below decide
    while (!materials() && lighter()) {}
    glCreateTextures(GL_TEXTURE_2D, 1, &texNoise); glTextureStorage2D(texNoise, 11, GL_RGBA8, 1024, 1024); glTextureParameteri(texNoise, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); GLuint f1; glCreateFramebuffers(1, &f1); glNamedFramebufferTexture(f1, GL_COLOR_ATTACHMENT0, texNoise, 0); pNoise.use(); full(f1, 1024, 1024); glGenerateTextureMipmap(texNoise);
    glCreateTextures(GL_TEXTURE_2D, 1, &texSky); glTextureStorage2D(texSky, 11, GL_RGBA16F, 2048, 1024); glTextureParameteri(texSky, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTextureParameteri(texSky, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); glDeleteFramebuffers(1, &f1);
    auto px = renderSignAtlas(); glCreateTextures(GL_TEXTURE_2D, 1, &texSign); glTextureStorage2D(texSign, 8, GL_RGBA8, SIGN_ATLAS, SIGN_ATLAS); glTextureSubImage2D(texSign, 0, 0, 0, SIGN_ATLAS, SIGN_ATLAS, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); glTextureParameteri(texSign, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTextureParameterf(texSign, GL_TEXTURE_MAX_ANISOTROPY, 8); glGenerateTextureMipmap(texSign);
    texSun = shadowTex(SHADOW); texDyn = shadowTex(DYN); glCreateFramebuffers(1, &fboSun); glNamedFramebufferTexture(fboSun, GL_DEPTH_ATTACHMENT, texSun, 0); glCreateFramebuffers(1, &fboDyn); glNamedFramebufferTexture(fboDyn, GL_DEPTH_ATTACHMENT, texDyn, 0); GLenum none = GL_NONE; glNamedFramebufferDrawBuffers(fboSun, 1, &none); glNamedFramebufferDrawBuffers(fboDyn, 1, &none);
    for (int k = 0; k < 2; k++) { glCreateTextures(GL_TEXTURE_2D, 1, &texExpo[k]); glTextureStorage2D(texExpo[k], 1, GL_R32F, 1, 1); glCreateFramebuffers(1, &fboExpo[k]); glNamedFramebufferTexture(fboExpo[k], GL_COLOR_ATTACHMENT0, texExpo[k], 0); }
    glCreateTextures(GL_TEXTURE_CUBE_MAP_ARRAY, 1, &texCube); glTextureStorage3D(texCube, 8, GL_RGBA16F, CUBE, CUBE, 6 * PROBES); glTextureParameteri(texCube, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
}
void initWorld(const std::function<void()>& waiting) {
    const Sky& k = world.info().sky; sunDir = k.sunDir; { GLuint f; glCreateFramebuffers(1, &f); glNamedFramebufferTexture(f, GL_COLOR_ATTACHMENT0, texSky, 0); FrameUbo u{}; put(u.sun, sunDir, 0); put(u.sunCol, k.sun, 1); glNamedBufferSubData(ubo, 0, sizeof u, &u); glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo); glBindTextureUnit(0, texNoise); glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); pSky.use(); pSky.f4("uZen", k.zenith.x, k.zenith.y, k.zenith.z, k.cloud); pSky.f4("uHor", k.horizon.x, k.horizon.y, k.horizon.z, 0); full(f, 2048, 1024); glGenerateTextureMipmap(texSky); glDeleteFramebuffers(1, &f); }
    uploadWorld();
    vec3 lo(1e9f), hi(-1e9f); mat4 v = sunView({0, 0, -46}); for (int k = 0; k < 8; k++) { vec3 p = v.point({k & 1 ? 38.f : -38.f, k & 2 ? 20.f : -3.f, k & 4 ? 14.f : -106.f}); lo = vmin(lo, p); hi = vmax(hi, p); }
    v = T(-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, 0) * v; sunVP = ortho(hi.x - lo.x, hi.y - lo.y, -hi.z - 60, -lo.z + 5) * v;
    uploadBones({mat4()}); float one = 1; glClearNamedFramebufferfv(fboSun, GL_DEPTH, 0, &one); glBindFramebuffer(GL_FRAMEBUFFER, fboSun); glViewport(0, 0, SHADOW, SHADOW); glEnable(GL_DEPTH_TEST); glDepthMask(1); glDepthFunc(GL_LESS); glDisable(GL_CULL_FACE); pDepth.use(); pDepth.m("uMVP", sunVP.m); pDepth.i("uBase", 0); pDepth.i("uStride", 0); glBindTextureUnit(4, texSign); drawWorld(nullptr);
    const int lod = 5, sw = 2048 >> lod, sh = 1024 >> lod; std::vector<vec3> sky(size_t(sw) * sh); std::vector<float> raw(sky.size() * 4); glBindTexture(GL_TEXTURE_2D, texSky); glGetTexImage(GL_TEXTURE_2D, lod, GL_RGBA, GL_FLOAT, raw.data()); for (size_t k = 0; k < sky.size(); k++) sky[k] = {raw[k * 4], raw[k * 4 + 1], raw[k * 4 + 2]};
    auto light = std::async(std::launch::async, [&] { return bakeGi(sunDir, world.info().sky.sun, sky, sw, sh); }); while (light.wait_for(std::chrono::milliseconds(16)) != std::future_status::ready) if (waiting) waiting(); giInfo = light.get(); if (texGi[0]) glDeleteTextures(3, texGi);
    for (int c = 0; c < 3; c++) { glCreateTextures(GL_TEXTURE_3D, 1, &texGi[c]); glTextureStorage3D(texGi[c], 1, GL_RGBA16F, giInfo.nx, giInfo.ny, giInfo.nz); glTextureSubImage3D(texGi[c], 0, 0, 0, 0, giInfo.nx, giInfo.ny, giInfo.nz, GL_RGBA, GL_FLOAT, giInfo.sh[c].data()); for (GLenum e : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTextureParameteri(texGi[c], e, GL_CLAMP_TO_EDGE); glTextureParameteri(texGi[c], GL_TEXTURE_MIN_FILTER, GL_LINEAR); giInfo.sh[c].clear(); }
}
void bakeProbes() {
    resize(cubeT, CUBE, CUBE); RenderScene s; GLuint rd; glCreateFramebuffers(1, &rd); GLuint dst; glCreateFramebuffers(1, &dst);
    static const vec3 F[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}, U[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};
    for (;;) { mat4 proj = perspective(PI / 2, 1, .05f); scene(cubeT, s, rigidInverse(lookAlong(world.info().probe[0], F[5], U[5])), proj, proj, true); if (townDrawn(cubeT)) break; if (!lighter()) fatal("This PC's graphics card could not draw the town.\n\nUpdating the graphics driver may fix it. Details are in GoldenHour-log.txt, next to the game."); materials(); }
    note("town check passed, textures " + std::to_string(layer));
    for (int p = 0; p < PROBES; p++) for (int f = 0; f < 6; f++) { mat4 proj = perspective(PI / 2, 1, .05f); scene(cubeT, s, rigidInverse(lookAlong(world.info().probe[p], F[f], U[f])), proj, proj, true); glNamedFramebufferTextureLayer(dst, GL_COLOR_ATTACHMENT0, texCube, 0, p * 6 + f); glBlitNamedFramebuffer(cubeT.lit.fbo, dst, 0, 0, CUBE, CUBE, 0, 0, CUBE, CUBE, GL_COLOR_BUFFER_BIT, GL_NEAREST); }
    glGenerateTextureMipmap(texCube); havePrev = false;
}
void lookAround(const std::vector<vec3>& eyes, int boxes, int boxCount, std::vector<uint32_t>& hit) {
    constexpr int N = 640; static Prog wall, mark_; static GLuint fbo, buf; static std::vector<Chunk> own; if (!buf) { own = chunks; wall = prog("wall", GEO_VS, "in vec4 vC;void main(){if(vC.a>0.)discard;}"); mark_ = prog("mark", GEO_VS, "layout(early_fragment_tests) in;layout(std430,binding=3) buffer S{uint seen[];};uniform int uMark;void main(){seen[uMark]=1u;}"); Tex d = target(N, N, GL_DEPTH_COMPONENT32F, false); glCreateFramebuffers(1, &fbo); glNamedFramebufferTexture(fbo, GL_DEPTH_ATTACHMENT, d.id, 0); GLenum none = GL_NONE; glNamedFramebufferDrawBuffers(fbo, 1, &none); glCreateBuffers(1, &buf); }
    hit.assign(size_t(vis::PARTS + boxCount), 0); glNamedBufferData(buf, GLsizeiptr(hit.size() * 4), hit.data(), GL_DYNAMIC_COPY); glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, buf); uploadBones({mat4()}); glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, N, N); glEnable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glPolygonOffset(4, 64);
    static const vec3 F[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}, U[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
    for (vec3 eye : eyes) for (int f = 0; f < 6; f++) {
        mat4 vp = perspective(PI / 2, 1, .05f) * rigidInverse(lookAlong(eye, F[f], U[f])); float zero = 0; glDepthMask(1); glClearNamedFramebufferfv(fbo, GL_DEPTH, 0, &zero); auto draw = [&](const Chunk& c) { glDrawElements(GL_TRIANGLES, c.count, GL_UNSIGNED_INT, (const void*)(intptr_t)(size_t(c.first) * 4)); };
        glDepthFunc(GL_GEQUAL); wall.use(); wall.m("uMVP", vp.m); wall.i("uBase", 0); wall.i("uStride", 0); glBindVertexArray(meshes[size_t(worldMesh)].vao); for (auto& c : own) if (c.wall && !outside(vp, c.lo, c.hi)) draw(c); // only the big surfaces hide things: details are left out far away
        glDepthMask(0); glEnable(GL_POLYGON_OFFSET_FILL); mark_.use(); mark_.m("uMVP", vp.m); mark_.i("uBase", 0); mark_.i("uStride", 0); GLint at = mark_.loc("uMark"); for (auto& c : own) if (c.part >= 0 && !outside(vp, c.lo, c.hi) && len(vmax(vmax(c.lo - eye, eye - c.hi), vec3(0))) < c.range) { glUniform1i(at, c.part); draw(c); }
        glBindVertexArray(meshes[size_t(boxes)].vao); for (int k = 0; k < boxCount; k++) { glUniform1i(at, vis::PARTS + k); glDrawElements(GL_TRIANGLES, 36, GL_UNSIGNED_INT, (const void*)(intptr_t)(k * 144)); } glDisable(GL_POLYGON_OFFSET_FILL);
    }
    glMemoryBarrier(0x200); /* GL_BUFFER_UPDATE_BARRIER_BIT */ glGetNamedBufferSubData(buf, 0, GLsizeiptr(hit.size() * 4), hit.data()); glPolygonOffset(0, 0); glDepthMask(1);
}
void readDepth(std::vector<float>& d) { d.resize(size_t(mainT.w) * size_t(mainT.h)); glBindFramebuffer(GL_FRAMEBUFFER, mainT.gbuf); glPixelStorei(GL_PACK_ALIGNMENT, 4); glReadPixels(0, 0, mainT.w, mainT.h, GL_DEPTH_COMPONENT, GL_FLOAT, d.data()); }
int upload(const Mesh& m) { meshes.push_back(vertexArray(m)); return int(meshes.size()) - 1; }

void frame(const RenderScene& s, int W, int H, unsigned out) {
    static GLuint q[2][4]; static int qi = 0; static bool started = false; if (!started) { glGenQueries(4, q[0]); glGenQueries(4, q[1]); started = true; } else if (frameNo > 3) { GLuint64 a = 0, b = 0; glGetQueryObjectui64v(q[0][(qi + 1) % 4], GL_QUERY_RESULT, &a); glGetQueryObjectui64v(q[1][(qi + 1) % 4], GL_QUERY_RESULT, &b); if (b > a) stats.gpuMs = float(b - a) * 1e-6f; }
    glQueryCounter(q[0][qi], GL_TIMESTAMP); stats.tris = 0; frameNo++;
    int w = std::max(64, int(W * quality.scale)), h = std::max(64, int(H * quality.scale)); bool reset = s.cut || mainT.w != w || mainT.h != h; resize(mainT, w, h); Targets& t = mainT; if (reset) havePrev = false;
    float asp = float(w) / h; mark(nullptr); scene(t, s, rigidInverse(s.cam), perspective(s.fov, asp, .05f), perspective(s.vmFov, asp, .02f), false);
    if ((frameNo == 5 || frameNo == 90) && !townDrawn(t) && lighter()) materials(); // again once the full-size screen buffers have taken their share of memory
    int prev = t.cur; t.cur ^= 1; glBindTextureUnit(0, t.lit.id); glBindTextureUnit(1, t.hist[prev].id); glBindTextureUnit(2, t.depth.id); pTaa.use(); pTaa.i("uReset", reset); full(t.hist[t.cur].fbo, w, h); mark("taa");
    glBindTextureUnit(0, t.hist[t.cur].id); glBindTextureUnit(1, t.depth.id); const bool smear = quality.blur > 0 && !quality.light; GLuint sharp = smear ? t.blur.id : t.hist[t.cur].id; if (smear) { pBlur.use(); full(t.blur.fbo, w, h); }
    pDown.use(); for (int k = 0; k < 6; k++) { glBindTextureUnit(0, k ? t.bloom[k - 1].id : sharp); pDown.i("uFirst", k == 0); full(t.bloom[k].fbo, t.bloom[k].w, t.bloom[k].h); }
    pExpo.use(); glBindTextureUnit(0, t.bloom[5].id); glBindTextureUnit(1, texExpo[expoCur]); pExpo.f("uDt", reset ? -1.f : s.dt); expoCur ^= 1; full(fboExpo[expoCur], 1, 1);
    pUp.use(); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE); for (int k = 5; k > 0; k--) { glBindTextureUnit(0, t.bloom[k].id); full(t.bloom[k - 1].fbo, t.bloom[k - 1].w, t.bloom[k - 1].h); } glDisable(GL_BLEND);
    glBindTextureUnit(0, sharp); glBindTextureUnit(1, t.bloom[0].id); glBindTextureUnit(2, texExpo[expoCur]); glBindTextureUnit(3, t.depth.id); pFinal.use(); pFinal.f4("uGrade", s.hurt, s.desat, s.fade, s.ads); pFinal.f4("uView2", s.letterbox, s.menu, float(W), float(H)); pFinal.f("uSharp", .55f); full(out, W, H);
    glQueryCounter(q[1][qi], GL_TIMESTAMP); qi = (qi + 1) % 4; mark("post");
}
void beginUi(int w, int h, bool clear, unsigned out) { glBindFramebuffer(GL_FRAMEBUFFER, out); glViewport(0, 0, w, h); glDisable(GL_DEPTH_TEST); if (clear) { glClearColor(.022f, .020f, .016f, 1); glClear(GL_COLOR_BUFFER_BIT); } }
void uiTexture(int w, int h, const uint8_t* a, int y0, int y1) { static int tw = 0, th = 0; if (!uiTex || tw != w || th != h) { if (uiTex) glDeleteTextures(1, &uiTex); glCreateTextures(GL_TEXTURE_2D, 1, &uiTex); glTextureStorage2D(uiTex, 1, GL_R8, w, h); glTextureParameteri(uiTex, GL_TEXTURE_MIN_FILTER, GL_LINEAR); tw = w; th = h; y0 = 0; y1 = h; } glPixelStorei(GL_UNPACK_ALIGNMENT, 1); if (y1 > y0) glTextureSubImage2D(uiTex, 0, 0, y0, w, y1 - y0, GL_RED, GL_UNSIGNED_BYTE, a + size_t(y0) * size_t(w)); }
void drawUi(const std::vector<UiVert>& v, int w, int h) { if (v.empty()) return; glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glNamedBufferData(uiBuf, GLsizeiptr(v.size() * sizeof(UiVert)), v.data(), GL_STREAM_DRAW); pUi.use(); pUi.f2("uS", float(w), float(h)); glBindTextureUnit(0, uiTex); glBindVertexArray(uiVao); glDrawArrays(GL_TRIANGLES, 0, GLsizei(v.size())); glDisable(GL_BLEND); }
}
