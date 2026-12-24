#pragma once
// Read-only GLB 2.0 mesh reader for the editor's 3D model viewport.
// Core (CharacterModelImport) validates and registers the file; this only
// decodes triangles and skin attributes for preview. Every offset, count and stride is
// checked against the file, so a damaged or hostile file is rejected rather
// than read out of bounds.
#include <QByteArray>
#include <QString>
#include <QVector3D>
#include <vector>
#include <array>
#include <cstdint>

namespace mtb::editor {

struct GlbNode {
 QString name;
 QVector3D pivot;
 int parent=-1;
};

struct GlbWeights {
 // Indices address the scene nodes, never the skin-local glTF palette.
 std::array<std::uint16_t,4> nodes{};
 std::array<float,4> weights{};
};

struct GlbMesh {
 std::vector<GlbNode> nodes;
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
