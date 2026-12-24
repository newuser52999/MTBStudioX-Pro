#pragma once
// Read-only GLB 2.0 mesh reader for the editor's 3D model viewport.
// Core (CharacterModelImport) validates and registers the file; this only
// decodes triangles and skin attributes for preview. Every offset, count and stride is
// checked against the file, so a damaged or hostile file is rejected rather
// than read out of bounds.
#include <QByteArray>
#include <QString>
#include <QVector3D>
#include <QImage>
#include <QVector2D>
#include <QMatrix4x4>
#include <QQuaternion>
#include <vector>
#include <array>
#include <cstdint>

namespace mtb::editor {

struct GlbTexture {
 QImage image;
 int wrap_s=10497,wrap_t=10497;
 bool nearest=false;
 QRgb sample(double u,double v)const;
};

struct GlbMorph {
 struct Delta {unsigned vertex;QVector3D displacement;};
 QString name;
 float weight=0;
 std::vector<Delta> deltas;
};

enum class GlbPath {Translation,Rotation,Scale,Weights};
enum class GlbInterpolation {Step,Linear,Cubic};

struct GlbChannel {
 std::size_t node=0,width=0;
 GlbPath path{};
 GlbInterpolation interpolation{};
 std::vector<float> times,values;
 // GLB stores quaternion keys in x,y,z,w order.
 std::vector<float> sample(double seconds)const;
};
struct GlbClip {
 QString name;
 double duration=0;
 std::vector<GlbChannel> channels;
};

struct GlbNode {
 QString name;
 QVector3D pivot;
 int parent=-1;
 QVector3D translation,scale{1,1,1};
 QQuaternion rotation;
 QMatrix4x4 world;
 std::size_t first_morph=0,morph_count=0;
};

struct GlbWeights {
 // Indices address the scene nodes, never the skin-local glTF palette.
 std::array<std::uint16_t,4> nodes{};
 std::array<float,4> weights{};
};

enum class GlbAlpha { Opaque, Mask, Blend };
enum class GlbMotion { Fixed, Hair, Cloth };
struct GlbPart {
 GlbMotion motion=GlbMotion::Fixed;
 unsigned first=0,count=0;
 std::array<float,4> base{1,1,1,1};
 std::array<float,3> emission{};
 float metallic=1,roughness=1,normal_scale=1,occlusion=1,cutoff=.5f;
 GlbAlpha alpha=GlbAlpha::Opaque;
 bool two_sided=false;
 // Base color, metallic-roughness, normal, occlusion, emissive.
 std::array<int,5> maps{-1,-1,-1,-1,-1};
};

struct GlbMesh {
 std::vector<GlbPart> parts;
 std::array<std::vector<QVector2D>,4> extra_uv;
 std::vector<GlbNode> nodes;
 std::vector<GlbMorph> morphs;
 std::vector<GlbClip> clips;
 std::vector<GlbTexture> textures;
 std::vector<int> texture_ids;  // per triangle, -1 for solid color
 std::vector<QVector2D> uv;
 std::vector<GlbWeights> skin; // zero influences denote a static primitive
 std::vector<unsigned> colors; // diffuse RGB per triangle
 std::vector<QVector3D> positions;            // world space (node transforms applied)
 std::vector<unsigned> indices;               // triangle list into positions
 QVector3D min,max;
 int meshes=0,primitives=0,skipped_primitives=0;
 bool empty()const{return indices.empty();}
 std::size_t triangles()const{return indices.size()/3;}
};

// Limits keep a preview responsive and memory bounded.
struct GlbLimits { std::size_t max_bytes=128u*1024u*1024u; std::size_t max_triangles=4'000'000; int max_nodes=10'000; std::size_t max_vertices=2'000'000; };

bool read_glb_mesh(const QByteArray& bytes,GlbMesh& out,QString* error=nullptr,const GlbLimits& limits={});
bool read_glb_mesh_file(const QString& path,GlbMesh& out,QString* error=nullptr,const GlbLimits& limits={});

// Writes a small valid GLB (a unit cube, or a box with the given size) for
// tests and as an example model.
QByteArray make_box_glb(float sx=1,float sy=1,float sz=1);
}
