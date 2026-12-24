#pragma once
// Read-only GLB 2.0 mesh reader for the editor's 3D model viewport.
// Core (CharacterModelImport) validates and registers the file; this only
// decodes triangle positions and opaque material factors for preview. Every offset, count and stride is
// checked against the file, so a damaged or hostile file is rejected rather
// than read out of bounds.
#include "../Core/model_surface.hpp"
#include <QByteArray>
#include <QString>
#include <QMap>
#include <QVector3D>
#include <QVector2D>
#include <vector>

namespace mtb::editor {

struct GlbMesh {
 std::vector<QVector3D> positions;            // world space (node transforms applied)
 std::vector<QVector2D> uv;
 std::vector<QVector3D> normals;
 std::vector<model::Texture> textures;
 std::vector<unsigned> indices;               // triangle list into positions
 struct MaterialRange {std::size_t end_index;model::Surface surface;};
 std::vector<MaterialRange> materials;
 QMap<unsigned,QString> materialNames;
 QVector3D min,max;
 int meshes=0,primitives=0,skipped_primitives=0;
 bool empty()const{return indices.empty();}
 std::size_t triangles()const{return indices.size()/3;}
};

// Limits keep a preview responsive and memory bounded.
struct GlbLimits { std::size_t max_bytes=128u*1024u*1024u; std::size_t max_triangles=4'000'000; int max_nodes=10'000; };

bool read_glb_mesh(const QByteArray& bytes,GlbMesh& out,QString* error=nullptr,const GlbLimits& limits={});
bool read_glb_mesh_file(const QString& path,GlbMesh& out,QString* error=nullptr,const GlbLimits& limits={});

// Writes a small valid GLB (a unit cube, or a box with the given size) for
// tests and as an example model.
QByteArray make_box_glb(float sx=1,float sy=1,float sz=1,const model::Surface* surface=nullptr,bool textured=false);
}
