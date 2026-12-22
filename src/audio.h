// Software mixer over waveOut. Every effect and the score are synthesised at load; radio voices are embedded WAVs.
#pragma once
#include "core.h"
enum Sfx { A_RIFLE, A_PISTOL, A_SHOTGUN, A_ENEMY, A_SNIPER, A_LASER, A_BOOM, A_IMPACT, A_METAL, A_FLESH, A_KILL, A_HIT, A_RELOAD_OUT, A_RELOAD_IN, A_BOLT, A_DRY, A_STEP, A_LAND, A_SLIDE, A_CASING, A_HURT, A_UI, A_UIOK, A_WHIZ, A_ROAR, A_STOMP, A_THROW, A_PIN, A_PUMP, A_AMMO, A_CHECK, A_BREAK, A_COUNT };
namespace audio {
void init();                        // starts the mixer thread
void play(Sfx s, float gain = 1, float pitch = 1);
void playAt(Sfx s, vec3 p, float gain = 1, float pitch = 1);
float voice(int line);              // returns its duration in seconds; cuts off the current one
void stopVoice();
void listener(vec3 pos, vec3 right);
void music(float intensity);        // 0 calm pads .. 1 full percussion
void ambience(float fire, float rotor);
void muffle(float amount);          // low-pass when nearly dead
extern std::atomic<float> master, musicVol;
void shutdown();
}
