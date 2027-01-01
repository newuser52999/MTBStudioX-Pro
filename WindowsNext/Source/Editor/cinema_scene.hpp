#pragma once
#include "../Core/character_model.hpp"
#include <QJsonObject>
#include <QMatrix4x4>
#include <QVector2D>
#include <QVector4D>
#include <QSize>
#include <QStringList>
#include <array>
#include <vector>

namespace mtb::editor::cinema {
constexpr int fps=24;
inline const QStringList moves{"wide","portrait","track","reveal"};
inline const QStringList palettes{"ember","polar","lagoon","studio"};
inline const QStringList gaits{"idle","walk","run","journey"};
inline const QStringList qualities{"draft","hd","full","qhd","uhd","8k"};
struct Shot { int move,start,count; };
struct Recipe {
 character::CharacterModel model;
 QJsonObject appearance;
 bool studio()const{return palette==3;}
 QString name,shots="wide:72,portrait:48,reveal:96";
 int palette=0,gait=3,quality=1;
 double height=1.8,build=1,legs=.51,speed=.85;
 bool portrait=false,hair=true;
 float faceWidth=1,faceHeight=1,jaw=0;
 QVector3D hairTint{.18f,.08f,.035f};
 int frames=0;
 std::vector<Shot> cuts;
 QSize size()const;
 bool validate();
 QJsonObject settings()const;
 static Recipe from(const character::CharacterModel& model,const QJsonObject& settings);
};
struct Vertex {
 QVector3D position,normal,color;
 float joint,material,roughness;
 float secondary=0,blend=0;
 // Studio outfit for the renderer: unit direction around the bone (x, z),
 // v, garment (0 none, 1 top, 2 bottoms). The shader derives u per fragment.
 QVector4D cloth{};
};
struct Joint {
 QString name;
 int parent;
 QVector3D bind;
};
struct Transform {
 QVector3D position;
 QQuaternion rotation;
};
using Pose=std::array<Transform,52>;
struct Scene;
void fit_character(Scene& scene);
// Cylindrical outfit mapping around `bone`: x = turn fraction in [0,1),
// y = -4 * height in metres. Shared by the GLB exporter and the renderer.
QVector2D outfit_uv(const Scene& scene,quint32 vertex,int bone);
struct Scene {
 Recipe recipe;
 std::vector<Vertex> vertices;
 std::vector<quint32> indices;
 // Sparse in the scene. Only the contiguous skin block can blink.
 std::size_t skinStart=0;
 std::vector<QVector3D> blinkOffsets;
 float blink(int frame)const;
 std::vector<Joint> joints;
 std::vector<Pose> poses;
 // Studio characters only: 1 = top, 2 = bottoms, 0 = elsewhere, for the
 // patterned outfit. Empty when the pattern is "none".
 std::vector<quint8> outfit;
 float scale=1,armClearance=0;
 bool build(Recipe input);
 QByteArray glb()const;
 QMatrix4x4 camera(int frame,QVector3D& eye)const;
};
}
