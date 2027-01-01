#pragma once
#include "cinema_scene.hpp"
#include <QImage>
#include <QOffscreenSurface>
#include <functional>
#include <memory>

namespace mtb::editor::cinema {
QSurfaceFormat format();
QString media_tool(const QString& name);
// The surface is created/destroyed by the GUI. Each renderer and context
// lives on the one thread which uses it.
class Renderer {
 struct Data;
 std::unique_ptr<Data> d;
public:
 Renderer();
 ~Renderer();
 QString init(QOffscreenSurface& surface,const Scene& scene,QSize size);
 QString driver()const;
 QImage frame(const Scene& scene,int index);
 // Transparent side view for a 2D player sprite: orthographic, no ground or
 // sky, character feet at `feet` (fraction of height from the top) and its
 // height filling `fill` of the image. Faces screen-right. Needs init() with
 // the sprite size. Format_ARGB32_Premultiplied.
 QImage sprite(const Scene& scene,int index,float fill=.94f,float feet=.98f);
private:
 QImage render(const Scene& scene,int index,const QMatrix4x4* camera,const QVector3D* eye);
};
struct RenderInfo {
 QString driver,codec,fallback;
 // Frame rate as a ratio (24/1 for films; 24000/1001, 30000/1001 ... for
 // other exports) and an optional WAV muxed as AAC.
 int rate_num=24,rate_den=1;
 QString audio;
 bool hardware()const;
};
// Encodes RGB888 frames from `frame` (index -> image of `size`) to H.264 MP4
// through the same encoder, fallback and decode check as films.
QString encode_frames(const QString& output,QSize size,int frames,const std::function<QImage(int)>& frame,
                      RenderInfo& info,const std::function<void(int,const QString&)>& progress);
bool test_encoder_recovery(QString& report);
QString encode_movie(QOffscreenSurface& surface,const Scene& scene,const QString& output,
                     RenderInfo& info,const std::function<void(int,const QString&)>& progress);
}
