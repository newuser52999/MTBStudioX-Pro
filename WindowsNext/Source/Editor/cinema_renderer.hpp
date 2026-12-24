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
};
struct RenderInfo {
 QString driver,codec,fallback;
 bool hardware()const;
};
bool test_encoder_recovery(QString& report);
QString encode_movie(QOffscreenSurface& surface,const Scene& scene,const QString& output,
                     RenderInfo& info,const std::function<void(int,const QString&)>& progress);
}
