// Weapons, gloved arms, androids, drone, lion and small debris. Joint-driven skeletons shared by animation and ragdolls.
#pragma once
#include "mesh.h"

// First-person rigs: camera space, -Z forward, origin at the pistol grip.
enum VmBone { VB_GUN, VB_RIGHT, VB_LEFT, VB_MAG, VB_BOLT, VB_COUNT };
enum WeaponId { W_RIFLE, W_PISTOL, W_SHOTGUN, W_COUNT };
Mesh buildWeapon(WeaponId w);

enum Joint { J_PELVIS, J_NECK, J_HEAD, J_SHL, J_ELL, J_HAL, J_SHR, J_ELR, J_HAR, J_HIL, J_KNL, J_ANL, J_HIR, J_KNR, J_ANR, J_COUNT };
enum RobotBone { RB_PELVIS, RB_TORSO, RB_HEAD, RB_UAL, RB_FAL, RB_UAR, RB_FAR, RB_THL, RB_SHL, RB_FTL, RB_THR, RB_SHR, RB_FTR, RB_GUN, RB_COUNT };
enum RobotKind { R_CUSTODE, R_ASSALTATORE, R_TIRATORE, R_KINDS };
struct Pose { vec3 j[J_COUNT]; vec3 fwd{0, 0, -1}; mat4 gun; };
Pose restPose();                                                    // feet at the origin, facing -Z
void robotBones(const Pose& p, mat4 out[RB_COUNT]);
Mesh buildRobot(RobotKind k);

enum LionBone { L_BODY, L_HEAD, L_JAW, L_UPPER0, L_LOWER0 = L_UPPER0 + 4, L_COUNT = L_LOWER0 + 4 };
Mesh buildLion();
Mesh buildDrone();                                                  // bone 0 body, 1 rotors
Mesh buildCasing(bool shotgun);
Mesh buildGrenade();
Mesh buildChunk();
Mesh buildMag(WeaponId w);
