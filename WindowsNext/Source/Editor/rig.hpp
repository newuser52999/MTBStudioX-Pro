#pragma once
// Humanoid rig for the editor's character. Bones are Core's
// mtb::characters::Bone and every rig or pose is accepted only if Core's
// Skeleton::assign / apply_local_pose accepts it (names unique, parents
// before children, finite transforms, non-degenerate rotations).
#include "../Core/character_model.hpp"
#include "../Core/character_skeleton.hpp"
#include <QJsonArray>
#include <QQuaternion>
#include <QVector3D>
#include <vector>

namespace mtb::editor {
using Bones=std::vector<characters::Bone>;

// Builds a 19-bone humanoid sized from the character's body parameters.
Bones humanoid_rig(const character::CharacterModel& model);
// World-space joint positions (rest translations + local rotations).
std::vector<QVector3D> joint_positions(const Bones& bones);
// Euler degrees (X, Y, Z) <-> bone rotation.
characters::Quaternion rotation_from_degrees(float x,float y,float z);
QVector3D degrees_from_rotation(const characters::Quaternion& q);
QJsonArray rig_to_json(const Bones& bones);
bool rig_from_json(const QJsonArray& array,Bones& bones);
}
