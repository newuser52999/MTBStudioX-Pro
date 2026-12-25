#include "editor_views.hpp"
#include "glb_mesh.hpp"
#include "../AppShell/stage_object_editor.hpp"
#include "../Core/stage_play.hpp"
#include <QApplication>
#include <QFile>
#include <QFileDialog>
#include <QMenu>
#include <QInputDialog>
#include <QMessageBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <QMatrix4x4>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QFileInfo>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef _WIN32
#include "../Core/dx12_character_preview.hpp"
#include "../Core/dx12_model.hpp"
#include "../Core/dx12_device.hpp"
#include "../Core/dx12_viewport.hpp"
#include <map>
#endif

namespace mtb::editor {
using character::Body;using character::Face;

// ---------------------------------------------------------------- Character
CharacterView::CharacterView(QWidget* parent):QWidget(parent){
 setMinimumSize(240,320);
 setAttribute(Qt::WA_OpaquePaintEvent);
}

void CharacterView::paintEvent(QPaintEvent*){
 QPainter p(this);
 p.setRenderHint(QPainter::Antialiasing);
 QLinearGradient bg(0,0,0,height());bg.setColorAt(0,QColor(30,34,44));bg.setColorAt(1,QColor(16,18,24));
 p.fillRect(rect(),bg);
 p.setPen(QColor(255,255,255,18));
 for(int y=height()-40;y>0;y-=32)p.drawLine(0,y,width(),y);
 const auto b=[&](Body f){return model_.body(f);};
 const auto f=[&](Face x){return model_.face(x);};
 // Height in metres scales the figure against a fixed 2.4 m frame.
 const double floor_y=height()-40;
 const double px_per_m=(height()-80)/2.4;
 const double total=b(Body::Height)*px_per_m*(0.9+0.2*b(Body::OverallSize));
 const double cx=width()/2.0;
 const double head_h=total*0.13*(0.85+0.3*f(Face::Height));
 const double head_w=head_h*(0.65+0.3*f(Face::Width));
 const double top=floor_y-total;
 const double neck=top+head_h;
 const double shoulder_y=neck+total*0.04;
 const double hip_y=top+total*0.52;
 const double bulk=0.85+0.25*b(Body::Mass)+0.15*b(Body::Fat);
 const double shoulders=total*0.13*(0.75+0.5*b(Body::Shoulders))*bulk*(0.9+0.2*b(Body::Muscle));
 const double chest=total*0.11*(0.75+0.5*b(Body::Chest))*bulk;
 const double waist=total*0.085*(0.7+0.6*b(Body::Waist))*(0.9+0.3*b(Body::Fat));
 const double hips=total*0.1*(0.75+0.5*b(Body::Hips))*bulk;
 const double arm=total*0.028*(0.7+0.6*b(Body::Arms))*(0.9+0.3*b(Body::Muscle));
 const double thigh=total*0.045*(0.7+0.6*b(Body::Thighs))*(0.9+0.2*b(Body::Legs));
 const double calf=total*0.03*(0.7+0.6*b(Body::Calves));
 const QColor skin(214,170,140),cloth(70,110,170),outline(10,12,16);
 p.setPen(QPen(outline,1.5));
 // Legs
 p.setBrush(cloth.darker(115));
 for(int side:{-1,1}){
  QPainterPath leg;
  const double hx=cx+side*hips*0.45;
  leg.moveTo(hx-thigh,hip_y);leg.lineTo(hx+thigh,hip_y);
  leg.lineTo(hx+side*2+calf,floor_y-6);leg.lineTo(hx+side*2-calf,floor_y-6);leg.closeSubpath();
  p.drawPath(leg);
  p.setBrush(QColor(40,40,46));p.drawRoundedRect(QRectF(hx-calf*1.4,floor_y-10,calf*2.8,10),3,3);p.setBrush(cloth.darker(115));
 }
 // Arms
 p.setBrush(skin);
 for(int side:{-1,1}){
  QPainterPath a;
  const double sx=cx+side*shoulders;
  a.moveTo(sx-arm,shoulder_y);a.lineTo(sx+arm,shoulder_y);
  a.lineTo(sx+side*total*0.03+arm*0.7,hip_y+total*0.08);a.lineTo(sx+side*total*0.03-arm*0.7,hip_y+total*0.08);a.closeSubpath();
  p.drawPath(a);
 }
 // Torso
 QPainterPath torso;
 torso.moveTo(cx-shoulders,shoulder_y);
 torso.cubicTo(cx-chest,shoulder_y+total*0.1,cx-waist,hip_y-total*0.12,cx-hips,hip_y);
 torso.lineTo(cx+hips,hip_y);
 torso.cubicTo(cx+waist,hip_y-total*0.12,cx+chest,shoulder_y+total*0.1,cx+shoulders,shoulder_y);
 torso.closeSubpath();
 p.setBrush(cloth);p.drawPath(torso);
 // Neck and head
 p.setBrush(skin);
 p.drawRect(QRectF(cx-head_w*0.22,neck-2,head_w*0.44,shoulder_y-neck+4));
 QPainterPath head;
 const double jaw=head_w*(0.55+0.4*f(Face::Jawline));
 const double chin=head_h*(0.08+0.12*f(Face::Chin));
 head.moveTo(cx-head_w/2,top+head_h*0.45);
 head.cubicTo(cx-head_w/2,top-head_h*0.05,cx+head_w/2,top-head_h*0.05,cx+head_w/2,top+head_h*0.45);
 head.cubicTo(cx+jaw/2,top+head_h*0.85,cx+jaw/4,neck+chin*0.2,cx,neck+chin*0.3);
 head.cubicTo(cx-jaw/4,neck+chin*0.2,cx-jaw/2,top+head_h*0.85,cx-head_w/2,top+head_h*0.45);
 p.drawPath(head);
 if(f(Face::Cheekbones)>0.5){
  p.setPen(QPen(skin.darker(125),1));
  for(int side:{-1,1})p.drawArc(QRectF(cx+side*head_w*0.28-head_w*0.12,top+head_h*0.5,head_w*0.24,head_h*0.12),0,side*180*16);
 }
 // Eyes, nose, mouth
 const double eye=head_w*0.06*(0.6+0.8*f(Face::EyeSize));
 const double spacing=head_w*(0.14+0.14*f(Face::EyeSpacing));
 p.setPen(Qt::NoPen);p.setBrush(QColor(250,250,250));
 for(int side:{-1,1})p.drawEllipse(QPointF(cx+side*spacing,top+head_h*0.45),eye*1.4,eye);
 p.setBrush(QColor(40,60,90));
 for(int side:{-1,1})p.drawEllipse(QPointF(cx+side*spacing,top+head_h*0.45),eye*0.6,eye*0.6);
 p.setPen(QPen(skin.darker(140),1.4));
 const double nose=head_h*(0.1+0.12*f(Face::NoseLength));
 p.drawLine(QPointF(cx,top+head_h*0.48),QPointF(cx+head_w*0.04*(0.5+f(Face::NoseSize)),top+head_h*0.48+nose));
 p.setPen(QPen(QColor(150,70,70),1.5+3*f(Face::LipThickness)));
 const double mouth=head_w*(0.12+0.18*f(Face::MouthSize));
 p.drawLine(QPointF(cx-mouth/2,top+head_h*0.78),QPointF(cx+mouth/2,top+head_h*0.78));
 // Readout
 p.setPen(QColor(200,205,215));
 p.drawText(QRectF(8,8,width()-16,20),Qt::AlignLeft,QString::fromStdWString(model_.name()));
 p.drawText(QRectF(8,8,width()-16,20),Qt::AlignRight,QStringLiteral("%1 m").arg(b(Body::Height),0,'f',2));
}

// ---------------------------------------------------------------- Model
struct ModelView::NativeModel {
#ifdef _WIN32
 model::Renderer renderer;
 model::Camera camera;
 QSize renderSize;
 qreal dpr=0;
 QImage resolved;
 bool uploaded=false,failed=false,warp=false;
#endif
};
ModelView::~ModelView()=default;
ModelView::ModelView(QWidget* parent):QWidget(parent){
 setMinimumSize(240,320);setAttribute(Qt::WA_OpaquePaintEvent);
 setFocusPolicy(Qt::StrongFocus);
 setToolTip(tr("Drag to orbit · Shift-drag to pan · Wheel to zoom · Double-click to reset · M to switch finish · L to move the light · S to toggle shadows"));
#ifdef _WIN32
 auto* bar=new QVBoxLayout(this);bar->setContentsMargins(6,5,6,0);
 auto* settings=new QToolButton(this);
 settings->setText(tr("Lighting ▾"));settings->setFocusPolicy(Qt::NoFocus);
 settings->setAccessibleName(tr("Model lighting and quality"));
 settings->setToolTip(tr("Material, HDR lighting, shadows and anti-aliasing"));
 bar->addWidget(settings,0,Qt::AlignTop|Qt::AlignRight);bar->addStretch();
 connect(settings,&QToolButton::clicked,this,[this,settings]{
  lighting_menu(settings->mapToGlobal(QPoint(0,settings->height())));
 });
#endif
 message_=tr("Import a .glb character model to see it here.");
}

bool ModelView::load_environment(const QString& path){
#ifdef _WIN32
 if(!native_model_||native_model_->failed)return false;
 if(path.isEmpty()){
  if(!native_model_->renderer.environment(nullptr))return false;
  environmentName_.clear();
 }else{
  QFile file(path);
  constexpr qint64 limit=128*1024*1024;
  if(!QFileInfo(path).isFile()||!file.open(QIODevice::ReadOnly)||file.size()>limit)return false;
  const auto data=file.read(limit+1);
  model::Environment env;
  if(file.error()!=QFile::NoError||!env.load({data.constData(),size_t(data.size())})||
     !native_model_->renderer.environment(&env))return false;
  environmentName_=QFileInfo(path).fileName();environmentYaw_=0;
 }
 native_model_->resolved={};
 update();return true;
#else
 Q_UNUSED(path);
 return false;
#endif
}

bool ModelView::set_skin_target(unsigned material){
 if(!backend_.startsWith("DX12")||(material&&!materialNames_.contains(material)))return false;
 skinMaterial_=material;skin_=true;metallic_=false;update();
 return true;
}

void ModelView::lighting_menu(const QPoint& global){
 QMenu menu(this);
 const bool dx=backend_.startsWith("DX12");
 auto toggle=[&](const QString& label,int key,bool on,bool enabled=true){
  auto* action=menu.addAction(label);
  action->setCheckable(true);action->setChecked(on);action->setEnabled(enabled);
  connect(action,&QAction::triggered,this,[this,key]{adjust(key);});
 };
 toggle(tr("Metal finish\tM"),Qt::Key_M,metallic_);
 toggle(tr("Skin shading\tK"),Qt::Key_K,skin_,dx);
 toggle(tr("Subsurface scattering\tB"),Qt::Key_B,diffusion_,dx&&skin_);
 auto* radius=menu.addAction(tr("Skin diffusion length…"));
 radius->setEnabled(dx&&skin_&&diffusion_);
 auto* target=menu.addAction(tr("Choose skin material…"));
 target->setEnabled(dx&&!materialNames_.isEmpty());
 menu.addSeparator();
 toggle(tr("Light from right\tL"),Qt::Key_L,light_right_);
 toggle(tr("Shadows\tS"),Qt::Key_S,shadow_);
 toggle(tr("Contact shadows\tC"),Qt::Key_C,contacts_,dx&&shadow_);
 toggle(tr("Ambient occlusion\tO"),Qt::Key_O,ao_,dx);
 toggle(tr("Anti-aliasing\tA"),Qt::Key_A,antialias_,dx);
 toggle(tr("Show render timings\tT"),Qt::Key_T,profile_,dx);
 menu.addSeparator();
 toggle(tr("Depth of field\tD"),Qt::Key_D,dof_,dx);
 auto* nearer=menu.addAction(tr("Focus closer\t,"));nearer->setEnabled(dx&&dof_&&focusSteps_>-10);
 auto* farther=menu.addAction(tr("Focus farther\t."));farther->setEnabled(dx&&dof_&&focusSteps_<10);
 auto* aperture=menu.addAction(tr("Aperture…"));aperture->setEnabled(dx&&dof_);
 auto* resetLens=menu.addAction(tr("Reset lens"));resetLens->setEnabled(dx&&dof_);
 menu.addSeparator();
 auto* load=menu.addAction(tr("Open HDR panorama…"));load->setEnabled(dx);
 auto* reset=menu.addAction(tr("Use studio lighting"));reset->setEnabled(dx&&!environmentName_.isEmpty());
 auto* turn=menu.addAction(tr("Rotate panorama 30°\tR"));turn->setEnabled(dx&&!environmentName_.isEmpty());
 auto* down=menu.addAction(tr("Darker\t["));down->setEnabled(dx&&exposure_>-5);
 auto* up=menu.addAction(tr("Brighter\t]"));up->setEnabled(dx&&exposure_<5);
 auto* zero=menu.addAction(tr("Reset exposure\t0"));zero->setEnabled(dx&&exposure_!=0);
 const auto selected=menu.exec(global);
 if(selected==target){
  QStringList names{tr("Whole model")};
  QList<unsigned> ids{0};
  for(auto it=materialNames_.cbegin();it!=materialNames_.cend();++it){
   names<<tr("Material %1  %2").arg(it.key()).arg(it.value());
   ids<<it.key();
  }
  bool ok=false;
  const auto choice=QInputDialog::getItem(this,tr("Skin preview"),tr("Apply shading to"),names,
                                         int(ids.indexOf(skinMaterial_)),false,&ok);
  if(ok&&names.contains(choice))set_skin_target(ids.at(names.indexOf(choice)));
 }else if(selected==nearer)adjust(Qt::Key_Comma);
 else if(selected==farther)adjust(Qt::Key_Period);
 else if(selected==resetLens){focusSteps_=-2;fStop_=1.4f;update();}
 else if(selected==aperture||selected==radius){
  bool ok=false;
  const bool lens=selected==aperture;
  const double value=QInputDialog::getDouble(this,lens?tr("Lens aperture"):tr("Subsurface scattering"),
   lens?tr("F-number (smaller blurs more)"):tr("Red diffusion length in mm (500 mm preview scale)"),
   lens?fStop_:scatterMm_,lens?.7:.1,lens?16.:12.,1,&ok);
  if(ok){(lens?fStop_:scatterMm_)=float(value);update();}
 }else if(selected==load){
  const auto path=QFileDialog::getOpenFileName(this,tr("Environment lighting"),{},tr("Radiance panoramas (*.hdr *.rgbe)"));
  if(!path.isEmpty()&&!load_environment(path))
   QMessageBox::warning(this,tr("Environment lighting"),tr("Could not load this panorama. Choose a standard -Y +X Radiance RGBE file up to 8192 × 4096 and 128 MiB."));
 }else if(selected==reset)load_environment({});
 else if(selected==turn)adjust(Qt::Key_R);
 else if(selected==down)adjust(Qt::Key_BracketLeft);
 else if(selected==up)adjust(Qt::Key_BracketRight);
 else if(selected==zero)adjust(Qt::Key_0);
 setFocus();
}

void ModelView::clear(const QString& message){native_model_.reset();environmentName_.clear();textures_.clear();backend_.clear();vertices_.clear();indices_.clear();caption_.clear();message_=message;drawn_=0;update();}

void ModelView::set_mesh(const GlbMesh* mesh,const QString& caption){
 pan_={};vertices_.clear();indices_.clear();skinMaterial_=0;skin_=false;materialNames_.clear();caption_=caption;message_.clear();
 if(!mesh||mesh->empty()){clear(tr("This model has no triangles to show."));return;}
 // The GLB reader appends fresh positions for each primitive. Remap only
 // referenced vertices, retaining material seams even for custom meshes.
 const QVector3D centre=mesh->min*.5f+mesh->max*.5f;
 const QVector3D size=mesh->max-mesh->min;
 const float scale=1.0f/std::max({size.x(),size.y(),size.z(),1e-6f});
 const auto total=mesh->triangles();
 if(mesh->indices.size()%3){clear(tr("Incomplete triangle list."));return;}
 const bool compact=mesh->positions.size()<=model::maxPreviewVertices;
 const std::size_t budget=compact?model::maxPreviewTriangles:model::maxPreviewVertices/3;
 sampleStep_=1+(total-1)/budget;
 const std::size_t selected=1+(total-1)/sampleStep_;
 indices_.reserve(3*selected);
 vertices_.reserve(compact?std::min(mesh->positions.size(),3*selected):3*selected);
 std::vector<unsigned> remap(compact?mesh->positions.size():0,model::maxPreviewVertices);
 if(!std::isfinite(scale)||scale<=0){clear(tr("Model bounds exceed preview limits."));return;}
#ifdef _WIN32
 textures_=mesh->textures;materialNames_=mesh->materialNames;
#endif
 floor_=(mesh->min.y()-centre.y())*scale;
 std::size_t range=0,rangeStart=0;
 for(std::size_t t=0;t<total;t+=sampleStep_){
  while(range<mesh->materials.size()&&mesh->materials[range].end_index<=3*t){
   ++range;rangeStart=vertices_.size();
  }
  const auto surface=range<mesh->materials.size()?mesh->materials[range].surface:model::Surface{};
  for(int k=0;k<3;++k){
   const auto index=mesh->indices[t*3+k];
   if(index>=mesh->positions.size()){clear(tr("Invalid model vertex reference."));return;}
   if(compact&&remap[index]>=rangeStart&&remap[index]<vertices_.size()){
    indices_.push_back(remap[index]);continue;
   }
   if(vertices_.size()>=model::maxPreviewVertices){clear(tr("Too many preview vertices."));return;}
   const unsigned next=unsigned(vertices_.size());
   if(compact)remap[index]=next;
   indices_.push_back(next);
   const auto v=(mesh->positions[index]-centre)*scale;
   const auto uv=index<mesh->uv.size()?mesh->uv[index]:QVector2D{};
   const auto n=index<mesh->normals.size()?mesh->normals[index]:QVector3D{};
   vertices_.push_back({v.x(),v.y(),v.z(),surface,uv.x(),uv.y(),n.x(),n.y(),n.z()});
  }
 }
#ifdef _WIN32
 if(native_model_){
  native_model_->uploaded=false;
  native_model_->resolved={};
 }
#endif
 caption_=tr("%1 · %2 triangles").arg(caption).arg(total);
 update();
}

void ModelView::paintEvent(QPaintEvent*){
 QPainter p(this);
 QLinearGradient bg(0,0,0,height());bg.setColorAt(0,QColor(34,38,50));bg.setColorAt(1,QColor(14,16,22));
 p.fillRect(rect(),bg);
 drawn_=0;
 if(indices_.empty()){p.setPen(QColor(200,205,215));p.drawText(rect().adjusted(12,12,-12,-12),Qt::AlignCenter|Qt::TextWordWrap,message_);return;}
 backend_=QStringLiteral("CPU");
#ifdef _WIN32
 if(!native_model_){
  native_model_=std::make_unique<NativeModel>();
  if(!native_model_->renderer.start()){
   native_model_=std::make_unique<NativeModel>();
   native_model_->warp=true;
   native_model_->failed=!native_model_->renderer.start(true);
  }
 }
 auto& native=*native_model_;
 if(!native.failed){
  if(!native.uploaded){
   native.uploaded=native.renderer.upload(vertices_,textures_,indices_);
   textures_.clear();
  }
  // Supersample within the same allocation cap. Premultiply before resolving
  // to keep the transparent silhouette and translucent shadow free of fringes.
  const qreal ratio=std::min(devicePixelRatioF()*(antialias_&&!interacting_?2:1),2048./std::max(width(),height()));
  const QSize sizePx(std::max(1,qRound(width()*ratio)),std::max(1,qRound(height()*ratio)));
  model::Camera camera{yaw_,pitch_,distance_,float(pan_.x()*ratio),float(pan_.y()*ratio),
                       floor_,light_right_?.55f:-.55f,metallic_,shadow_,ao_,skin_,exposure_,environmentYaw_,skinMaterial_,profile_};
  camera.contact=contacts_;
  camera.scattering=diffusion_?scatterMm_/500.f:0;
  camera.dof=dof_;
  camera.focusOffset=.08f*focusSteps_;camera.fStop=fStop_;
  // Repainting a dock or closing the menu must not repeat GPU readback.
  // New meshes and panorama changes explicitly invalidate this cache.
  if(native.uploaded&&(native.resolved.isNull()||native.renderSize!=sizePx||
      native.dpr!=devicePixelRatioF()||!(native.camera==camera))){
   native.resolved={};
   const QSize target=(QSizeF(size())*devicePixelRatioF()).toSize();
   const bool gpuResolve=sizePx==target*2;
   QImage image(gpuResolve?target:sizePx,gpuResolve?QImage::Format_RGBA8888_Premultiplied:QImage::Format_RGBA8888);
   if(!image.isNull()&&native.renderer.render(sizePx.width(),sizePx.height(),camera,image.bits(),image.bytesPerLine(),gpuResolve)){
    ++frames_;
    if(!gpuResolve&&ratio>devicePixelRatioF()){
     image=image.convertToFormat(QImage::Format_ARGB32_Premultiplied).scaled(target,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    }
    native.resolved=std::move(image);native.camera=camera;
    native.renderSize=sizePx;native.dpr=devicePixelRatioF();
   }
  }
  if(native.uploaded&&!native.resolved.isNull()){
   backend_=native.warp?QStringLiteral("DX12 WARP"):QStringLiteral("DX12");
   drawn_=int(indices_.size()/3);
   p.drawImage(rect(),native.resolved);overlay(p);return;
  }
  native.failed=true;
 }
#endif
 QMatrix4x4 view;view.translate(0,0,-distance_);view.rotate(pitch_,1,0,0);view.rotate(yaw_,0,1,0);
 const float focal=0.9f*std::min(width(),height());
 const QPointF centre=QPointF(width()/2.0,height()/2.0)+pan_;
 const QVector3D light=QVector3D(light_right_?.4f:-.4f,0.6f,0.7f).normalized();
 const auto halfway=(light+QVector3D(0,0,1)).normalized();
 struct Face{float depth;QPointF pts[3];QColor shade;};
 double left=width(),right=0,bottom=0;
 const size_t step=1+(indices_.size()/3-1)/120000;
 std::vector<Face> faces;faces.reserve(indices_.size()/(3*step)+1);
 for(std::size_t i=0;i+2<indices_.size();i+=3*step){
  const auto point=[&](const model::Vertex& v){return view.map(QVector3D(v.x,v.y,v.z));};
  const QVector3D a=point(vertices_[indices_[i]]),b=point(vertices_[indices_[i+1]]),c=point(vertices_[indices_[i+2]]);
  if(a.z()>-0.05f||b.z()>-0.05f||c.z()>-0.05f)continue;          // behind the camera
  QVector3D n=QVector3D::crossProduct(b-a,c-a);
  const float len=n.length();if(len<=0)continue;n/=len;
  // Face-forward normals keep two-sided imports lit consistently.
  if(n.z()<0)n=-n;
  const float diffuse=std::max(0.f,QVector3D::dotProduct(n,light));
  const float rim=1.f-n.z();
  const float gloss=std::max(0.f,QVector3D::dotProduct(n,halfway));
  const auto& mat=vertices_[indices_[i]].surface;
  const float spec=metallic_?155.f*std::pow(gloss,36.f):(16.f+95.f*mat.metal)*std::pow(gloss,4.f+40.f*(1-mat.roughness));
  const float base=42.f+(metallic_?100.f:155.f)*diffuse+spec;
  const float edge=(metallic_?95.f:36.f)*rim*rim;
  Face f;f.depth=(a.z()+b.z()+c.z())/3;
  f.shade=QColor(std::min(255,int(base+edge*0.45f)),std::min(255,int(base+10+edge*0.8f)),std::min(255,int(base+24+edge)));
  if(!metallic_){
   auto channel=[&](float factor){return std::min(255,int(base*std::sqrt(factor)+edge));};
   f.shade=QColor(channel(mat.r),channel(mat.g),channel(mat.b));
  }
  const QVector3D v[3]={a,b,c};
  for(int k=0;k<3;++k)f.pts[k]=centre+QPointF(v[k].x()/-v[k].z()*focal,-v[k].y()/-v[k].z()*focal);
  for(const auto& pt:f.pts){
   left=std::min(left,pt.x());right=std::max(right,pt.x());bottom=std::max(bottom,pt.y());
  }
  faces.push_back(f);
 }
 std::sort(faces.begin(),faces.end(),[](const Face& x,const Face& y){return x.depth<y.depth;});   // far first
 p.setPen(Qt::NoPen);
 if(shadow_&&right>left&&!faces.empty()){
  // Soft screen-space contact shadow, for the preview only.
  QRadialGradient shadow(0,0,1);
  shadow.setColorAt(0,QColor(0,3,12,175));shadow.setColorAt(1,Qt::transparent);
  p.save();p.translate((left+right)/2,bottom);p.scale((right-left)*0.6,12);
  p.setBrush(shadow);p.drawEllipse(QPointF(),1,1);p.restore();
 }
 for(const auto& f:faces){p.setBrush(f.shade);p.drawPolygon(f.pts,3);}
 drawn_=int(faces.size());overlay(p);
}
void ModelView::overlay(QPainter& p){
 p.setPen(QColor(200,205,215));
 const bool dx=backend_.startsWith("DX12");
 const int available=width()-(dx?110:16);
 const auto step=sampleStep_*(dx?1:1+(indices_.size()/3-1)/120000);
 const auto sampling=step>1?tr(" · 1 in %1").arg(step):QString();
 p.drawText(QRectF(8,8,available,18),Qt::AlignLeft,p.fontMetrics().elidedText(backend_+sampling+" · "+caption_,Qt::ElideRight,available));
#ifdef _WIN32
 if(dx&&profile_&&native_model_){
  const auto& native=*native_model_;
  const auto times=native.renderer.timings();
  const auto size=native.renderSize;
  p.save();
  p.setPen(Qt::NoPen);p.setBrush(QColor(10,15,25,225));
  p.drawRoundedRect(QRectF(8,34,210,94),6,6);
  p.setPen(QColor(135,220,245));
  p.drawText(18,52,tr("%1 · %2 × %3").arg(backend_).arg(size.width()).arg(size.height()));
  p.setPen(QColor(226,233,244));
  if(times.milliseconds()>0){
   const auto passes=native.renderer.depthPasses();
   const auto depthLabel=native.renderer.stagedCopies()?tr("Setup and depth"):
     passes.camera&&passes.shadow?tr("Depth and shadows"):
     passes.camera?tr("Camera depth"):passes.shadow?tr("Shadow depth"):tr("Clears");
   p.drawText(18,69,tr("%1   %2 ms").arg(depthLabel).arg(times.depth,0,'f',2));
   p.drawText(18,86,tr("Shading   %1 ms").arg(times.shade,0,'f',2));
   p.drawText(18,103,tr("Readback copy   %1 ms").arg(times.copy,0,'f',2));
   p.drawText(18,120,tr("Last draw   %1 ms").arg(times.milliseconds(),0,'f',2));
  }else p.drawText(18,74,tr("Queue timing unavailable"));
  p.restore();
 }
#endif
 const QString material=metallic_?tr("Metal"):skin_?(skinMaterial_?tr("Skin %1").arg(skinMaterial_):tr("Skin")):tr("Model");
 QString status=tr("%1 [M] · Light [L] · Shadows [S]").arg(material);
 if(dx){
  const QString lighting=environmentName_.isEmpty()?tr("Studio"):tr("%1° · %2").arg(environmentYaw_).arg(environmentName_);
  QString finish=material;
  if(skin_&&diffusion_)finish+=tr(" · SSS %1 mm").arg(scatterMm_,0,'f',1);
  if(dof_)finish+=tr(" · f/%1 · Focus %2").arg(fStop_,0,'f',1).arg(distance_+.08f*focusSteps_,0,'f',2);
  status=tr("%1 · %2 EV · %3").arg(finish).arg(exposure_,0,'f',1).arg(lighting);
 }
 p.drawText(QRectF(8,height()-42,width()-16,18),Qt::AlignLeft,p.fontMetrics().elidedText(status,Qt::ElideRight,width()-16));
 p.drawText(QRectF(8,height()-23,width()-16,18),Qt::AlignLeft,tr("Drag to orbit · Shift-drag to pan"));
}
void ModelView::mousePressEvent(QMouseEvent* e){last_=e->position();}
void ModelView::mouseReleaseEvent(QMouseEvent*){
 if(interacting_){interacting_=false;update();}
}
void ModelView::mouseMoveEvent(QMouseEvent* e){
 if(!(e->buttons()&Qt::LeftButton))return;
 interacting_=true;
 const QPointF d=e->position()-last_;last_=e->position();
 if(e->modifiers()&Qt::ShiftModifier){
  pan_+=d;
  pan_.setX(std::clamp(pan_.x(),-width()/2.,width()/2.));
  pan_.setY(std::clamp(pan_.y(),-height()/2.,height()/2.));
 }else{
  yaw_+=float(d.x())*0.5f;pitch_=std::clamp(pitch_+float(d.y())*0.5f,-89.0f,89.0f);
 }
 update();
}
bool ModelView::adjust(int key){
 switch(key){
 case Qt::Key_L:light_right_=!light_right_;break;
 case Qt::Key_S:shadow_=!shadow_;break;
 case Qt::Key_M:metallic_=!metallic_;skin_=false;break;
 default:
  if(!backend_.startsWith("DX12"))return false;
  switch(key){
  case Qt::Key_C:if(!shadow_)return false;contacts_=!contacts_;break;
  case Qt::Key_B:if(!skin_)return false;diffusion_=!diffusion_;break;
  case Qt::Key_D:dof_=!dof_;break;
  case Qt::Key_Comma:if(!dof_)return false;focusSteps_=std::max(-10,focusSteps_-1);break;
  case Qt::Key_Period:if(!dof_)return false;focusSteps_=std::min(10,focusSteps_+1);break;
  case Qt::Key_K:skin_=!skin_;metallic_=false;break;
  case Qt::Key_R:
   if(environmentName_.isEmpty())return false;
   environmentYaw_=std::fmod(environmentYaw_+30.f,360.f);break;
  case Qt::Key_T:profile_=!profile_;break;
  case Qt::Key_O:ao_=!ao_;break;
  case Qt::Key_A:antialias_=!antialias_;break;
  case Qt::Key_BracketLeft:exposure_=std::max(-5.f,exposure_-.5f);break;
  case Qt::Key_BracketRight:exposure_=std::min(5.f,exposure_+.5f);break;
  case Qt::Key_0:exposure_=0;break;
  default:return false;
  }
 }
 update();return true;
}
void ModelView::keyPressEvent(QKeyEvent* e){
 if(e->modifiers()==Qt::NoModifier&&!e->isAutoRepeat()&&adjust(e->key()))return;
 QWidget::keyPressEvent(e);
}
void ModelView::mouseDoubleClickEvent(QMouseEvent*){interacting_=false;pan_={};yaw_=30;pitch_=15;distance_=2.6f;update();}
void ModelView::wheelEvent(QWheelEvent* e){distance_=std::clamp(distance_*std::pow(0.9f,e->angleDelta().y()/120.f),1.2f,12.0f);update();}

// ---------------------------------------------------------------- Rig
RigView::RigView(QWidget* parent):QWidget(parent){setMinimumSize(240,320);setAttribute(Qt::WA_OpaquePaintEvent);}
void RigView::set_rig(const std::vector<QVector3D>& joints,const std::vector<int>& parents,const QStringList& names,int selected){
 joints_=joints;parents_=parents;names_=names;selected_=selected;update();
}
QPointF RigView::project(const QVector3D& p)const{
 float top=0;for(const auto& j:joints_)top=std::max(top,j.y());
 const float h=std::max(top*1.1f,0.5f);
 const double scale=(height()-60)/double(h);
 QMatrix4x4 r;r.rotate(yaw_,0,1,0);
 const QVector3D v=r.map(p);
 return {width()/2.0+v.x()*scale,height()-30-v.y()*scale};
}
void RigView::paintEvent(QPaintEvent*){
 QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
 QLinearGradient bg(0,0,0,height());bg.setColorAt(0,QColor(26,22,58));bg.setColorAt(1,QColor(10,12,30));
 p.fillRect(rect(),bg);
 p.setPen(QColor(255,255,255,20));
 for(int x=0;x<width();x+=40)p.drawLine(x,0,x,height());
 for(int y=0;y<height();y+=40)p.drawLine(0,y,width(),y);
 if(joints_.empty()){p.setPen(QColor(200,205,215));p.drawText(rect(),Qt::AlignCenter,tr("No rig yet. Build one from the body."));return;}
 for(std::size_t i=0;i<joints_.size();++i){
  const int parent=i<parents_.size()?parents_[i]:-1;
  if(parent<0)continue;
  const bool hot=parent==selected_;   // the segments the selected bone moves
  p.setPen(QPen(hot?QColor(250,204,21):QColor(56,189,248),hot?5:3,Qt::SolidLine,Qt::RoundCap));
  p.drawLine(project(joints_[std::size_t(parent)]),project(joints_[i]));
 }
 for(std::size_t i=0;i<joints_.size();++i){
  const bool hot=int(i)==selected_;
  p.setPen(QPen(QColor(10,12,30),1.5));p.setBrush(hot?QColor(250,204,21):QColor(167,139,250));
  p.drawEllipse(project(joints_[i]),hot?6.0:4.5,hot?6.0:4.5);
 }
 p.setPen(QColor(220,225,240));
 if(selected_>=0&&selected_<names_.size())p.drawText(QRectF(8,6,width()-16,18),Qt::AlignLeft,names_[selected_]);
 p.drawText(QRectF(8,height()-22,width()-16,18),Qt::AlignLeft,tr("%1 bones  -  drag to turn, click a joint").arg(joints_.size()));
}
void RigView::mousePressEvent(QMouseEvent* e){press_=last_=e->position();dragged_=false;}
void RigView::mouseMoveEvent(QMouseEvent* e){
 const QPointF d=e->position()-last_;last_=e->position();
 if((e->position()-press_).manhattanLength()>4)dragged_=true;
 yaw_+=float(d.x())*0.6f;update();
}
void RigView::mouseReleaseEvent(QMouseEvent* e){
 if(dragged_)return;
 int best=-1;double dist=14;
 for(std::size_t i=0;i<joints_.size();++i){
  const double d=QLineF(project(joints_[i]),e->position()).length();
  if(d<dist){dist=d;best=int(i);}
 }
 if(best>=0){selected_=best;update();Q_EMIT bone_clicked(best);}
}

// ---------------------------------------------------------------- Stage
StageView::StageView(QWidget* parent):QWidget(parent){setMinimumSize(320,180);setAttribute(Qt::WA_OpaquePaintEvent);}

void StageView::set_stage(const stage::InteractiveStage& objects,const stage::StageCheckpointSystem& points,const stage::StageConfig& config){
 objects_=objects;points_=points.snapshot();checkpoints_=points;
 held_=0;dragging_=false;   // the stage changed under the mouse
 held_object_=0;resizing_=false;lift_end_=false;key_=false;
 layer_count_=0;for(const auto& l:config.layers)if(!l.path.empty())++layer_count_;
 update();
}

QRectF StageView::end_grip(const stage::InteractiveObject& lift,const QTransform& t)const{
 const auto e=app::stage_edit::lift_end_box(lift);
 const QPointF c=t.map(QPointF(e.x+e.width/2,e.y+e.height/2));
 return {c.x()-6,c.y()-6,12,12};
}
QRectF StageView::key_grip(const stage::InteractiveObject& door,const QTransform& t)const{
 const auto& b=door.visual.bounds;
 const QPointF top=t.map(QPointF(b.x+b.width/2,b.y));
 return {top.x()-6,top.y()-22,12,12};
}

static QRectF player_rect(double x,double y){return {x,y,stage::StagePlay::player_width,stage::StagePlay::player_height};}

QRectF StageView::world_bounds()const{
 if(objects_.objects().empty())return {0,0,1024,512};
 QRectF r;
 for(const auto& o:objects_.objects()){
  const auto& b=o.visual.bounds;
  r=r.united(QRectF(b.x,b.y,b.width,b.height));
 }
 for(const auto& s:points_)r=r.united(player_rect(s.x,s.y));
 return r.adjusted(-32,-r.height()*0.6-64,32,32);
}

QTransform StageView::view_transform()const{
 const QRectF w=world_bounds();
 const double s=std::min((width()-20)/w.width(),(height()-20)/w.height());
 QTransform t;
 t.translate(10+(width()-20-w.width()*s)/2,10+(height()-20-w.height()*s)/2);
 t.scale(s,s);t.translate(-w.x(),-w.y());
 return t;
}

void StageView::paintEvent(QPaintEvent*){
 QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
 QLinearGradient sky(0,0,0,height());sky.setColorAt(0,QColor(40,60,92));sky.setColorAt(1,QColor(18,22,30));
 p.fillRect(rect(),sky);
 if(objects_.objects().empty()){
  p.setPen(QColor(200,205,215));
  p.drawText(rect(),Qt::AlignCenter,tr("No stage yet. Generate one or add objects."));
  return;
 }
 const QTransform t=view_transform();
 // Keep grid lines aligned with world coordinates as the fitted bounds change.
 if(t.m11()>0&&std::isfinite(t.m11())){
  double spacing=64*t.m11();
  while(spacing<24)spacing*=2;
  p.setPen(QPen(QColor(161,198,245,23),1));
  for(double x=std::fmod(t.dx(),spacing);x<width();x+=spacing)p.drawLine(QLineF(x,0,x,height()));
  for(double y=std::fmod(t.dy(),spacing);y<height();y+=spacing)p.drawLine(QLineF(0,y,width(),y));
 }
 static const QColor colors[]={QColor(96,140,80),QColor(230,200,60),QColor(170,110,70),QColor(90,160,210),QColor(150,120,200),QColor(220,70,60)};
 for(const auto& o:objects_.objects()){
  const auto& b=o.visual.bounds;
  const QRectF r=t.mapRect(QRectF(b.x,b.y,b.width,b.height));
  QColor c=colors[std::min<unsigned>(static_cast<unsigned>(o.kind),5)];
  if(!o.enabled)c.setAlpha(80);
  if(dragging_&&o.visual.id==held_object_&&!lift_end_&&!key_)c.setAlpha(70);
  if(o.visual.id==selected_){
   p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor(43,194,255,110),6));p.drawRect(r);
  }
  p.setPen(o.visual.id==selected_?QPen(QColor("#bcf4ff"),2):QPen(c.darker(140),1));
  QLinearGradient surface(r.topLeft(),r.bottomLeft());
  surface.setColorAt(0,c.lighter(130));surface.setColorAt(0.12,c.lighter(108));
  surface.setColorAt(1,c.darker(135));
  p.setBrush(surface);p.drawRect(r);
  // The corner to drag to resize it.
  if(o.visual.id==selected_&&!dragging_){p.setPen(QPen(Qt::black,1));p.setBrush(Qt::white);p.drawRect(handle(r));}
 }
 // The selected lift's far end, dashed, joined to it, with a round grip; the
 // selected door's key, a gold grip above it, joined to its pickup.
 if(const auto* o=objects_.find(selected_)){
  const auto& b=o->visual.bounds;
  const QPointF from=t.map(QPointF(b.x+b.width/2,b.y+b.height/2));
  if(app::stage_edit::is_lift(*o)){
   QRectF end;bool fits=true;
   if(dragging_&&lift_end_&&held_object_==o->visual.id){
    end=object_to_;
    auto trial=objects_;
    fits=app::stage_edit::place_lift_end(trial,o->visual.id,end.x(),end.y())==app::stage_edit::PlaceRefusal::None;
   }else{const auto e=app::stage_edit::lift_end_box(*o);end=QRectF(e.x,e.y,e.width,e.height);}
   const QColor c=fits?QColor(90,160,210):QColor(240,90,80);
   const QRectF on_screen=t.mapRect(end);
   p.setPen(QPen(c,1.5,Qt::DashLine));p.setBrush(Qt::NoBrush);
   p.drawLine(from,on_screen.center());p.drawRect(on_screen);
   p.setPen(QPen(Qt::black,1));p.setBrush(c.lighter(130));
   const QPointF g=on_screen.center();p.drawEllipse(QRectF(g.x()-6,g.y()-6,12,12));
  }
  if(o->kind==stage::ObjectKind::Door){
   const QRectF grip=key_grip(*o,t);
   std::uint64_t key=o->required_key;QPointF to;bool fits=true,line=false;
   if(dragging_&&key_&&held_object_==o->visual.id){
    key=app::stage_edit::pickup_at(objects_,key_to_.x(),key_to_.y());
    fits=key!=0;to=t.map(key_to_);line=true;
   }
   if(const auto* k=objects_.find(key)){
    const auto& kb=k->visual.bounds;
    if(!line)to=t.map(QPointF(kb.x+kb.width/2,kb.y+kb.height/2));
    line=true;
    p.setPen(QPen(QColor(250,204,21),2));p.setBrush(Qt::NoBrush);
    p.drawRect(t.mapRect(QRectF(kb.x,kb.y,kb.width,kb.height)).adjusted(-3,-3,3,3));
   }
   const QColor c=fits?QColor(250,204,21):QColor(240,90,80);
   if(line){p.setPen(QPen(c,1.5,Qt::DashLine));p.drawLine(grip.center(),to);}
   p.setPen(QPen(Qt::black,1));p.setBrush(c);p.drawEllipse(grip);
  }
 }
 if(dragging_&&held_object_&&!lift_end_&&!key_){
  // Where it will go when let go, or red where it cannot.
  auto trial=objects_;
  const bool fits=app::stage_edit::place_object(trial,checkpoints_,held_object_,object_to_.x(),object_to_.y(),object_to_.width(),object_to_.height(),
                                                stage::StagePlay::player_width,stage::StagePlay::player_height)==app::stage_edit::PlaceRefusal::None;
  const QColor c=fits?QColor(120,230,150):QColor(240,90,80);
  p.setPen(QPen(c,2,Qt::DashLine));p.setBrush(QColor(c.red(),c.green(),c.blue(),60));
  p.drawRect(t.mapRect(object_to_));
 }
 // Start points: the outline of the player with a flag on it. Play begins at the green one.
 auto flag=[&](double x,double y,const QColor& c,bool strong){
  const QRectF r=t.mapRect(player_rect(x,y));
  p.setPen(QPen(strong?QColor(Qt::white):c,strong?2:1));
  p.setBrush(QColor(c.red(),c.green(),c.blue(),c.alpha()/4));p.drawRect(r);
  // The flag keeps its size on screen, so it shows on a long stage too.
  const QPointF top=r.topLeft()-QPointF(0,18);
  p.setPen(QPen(c,2));p.drawLine(r.topLeft(),top);
  p.setPen(Qt::NoPen);p.setBrush(c);
  p.drawPolygon(QPolygonF({top,top+QPointF(14,5),top+QPointF(0,10)}));
 };
 for(const auto& s:points_){
  QColor c=s.active?QColor(120,230,150):QColor(190,200,230);
  if(dragging_&&s.id==held_)c.setAlpha(90);
  flag(s.x,s.y,c,s.id==selected_point_&&!dragging_);
 }
 if(dragging_){
  // Shows where it will stand when let go, or red where it cannot.
  app::stage_edit::StartPlace place;
  if(app::stage_edit::stand_start_point(objects_,middle_.x(),middle_.y(),place,stage::StagePlay::player_width,stage::StagePlay::player_height))
   flag(place.x,place.y,QColor(120,230,150),true);
  else flag(middle_.x()-stage::StagePlay::player_width/2,middle_.y()-stage::StagePlay::player_height/2,QColor(240,90,80),false);
 }
 p.setPen(QColor(220,225,235));
 p.drawText(QRectF(8,6,width()-16,18),Qt::AlignLeft,tr("%1 objects, %2 start points, %3 background layers").arg(objects_.size()).arg(points_.size()).arg(layer_count_));
}

void StageView::mousePressEvent(QMouseEvent* e){
 if(e->button()!=Qt::LeftButton)return;
 held_=0;dragging_=false;held_object_=0;resizing_=false;lift_end_=false;key_=false;
 const QTransform t=view_transform();
 const QPointF w=t.inverted().map(e->position());
 // Start points are drawn on top, so they are picked first. On a long stage
 // they are only a few pixels wide; allow a little around them,
 // and the flag above.
 for(auto it=points_.rbegin();it!=points_.rend();++it){
  const QRectF r=player_rect(it->x,it->y);
  if(!t.mapRect(r).adjusted(-4,-18,4,4).contains(e->position()))continue;
  const auto id=it->id;   // a slot may replace points_
  press_=e->position();grab_=r.center()-w;middle_=r.center();held_=id;
  selected_=0;selected_point_=id;update();Q_EMIT point_clicked(id);
  return;
 }
 selected_point_=0;
 const auto& all=objects_.objects();
 auto hold=[&](const stage::InteractiveObject& o,bool corner){
  const auto& b=o.visual.bounds;
  object_from_=object_to_=QRectF(b.x,b.y,b.width,b.height);
  press_=e->position();grab_=w;held_object_=o.visual.id;resizing_=corner;
  selected_=o.visual.id;update();Q_EMIT object_clicked(selected_);
 };
 // The selected lift's end and door's key, then its corner: they may lie over a neighbour.
 if(const auto* o=objects_.find(selected_)){
  if(app::stage_edit::is_lift(*o)&&end_grip(*o,t).adjusted(-3,-3,3,3).contains(e->position())){
   hold(*o,false);lift_end_=true;
   const auto end=app::stage_edit::lift_end_box(*o);
   object_from_=object_to_=QRectF(end.x,end.y,end.width,end.height);
   return;
  }
  if(o->kind==stage::ObjectKind::Door&&key_grip(*o,t).adjusted(-3,-3,3,3).contains(e->position())){
   hold(*o,false);key_=true;key_to_=w;
   return;
  }
 }
 if(const auto* o=objects_.find(selected_)){
  const auto& b=o->visual.bounds;
  if(handle(t.mapRect(QRectF(b.x,b.y,b.width,b.height))).adjusted(-3,-3,3,3).contains(e->position())){hold(*o,true);return;}
 }
 for(auto it=all.rbegin();it!=all.rend();++it){
  const auto& b=it->visual.bounds;
  if(QRectF(b.x,b.y,b.width,b.height).contains(w)){hold(*it,false);return;}
 }
 selected_=0;update();Q_EMIT object_clicked(0);
}

void StageView::mouseMoveEvent(QMouseEvent* e){
 if(!held_&&!held_object_)return;
 if(!dragging_&&(e->position()-press_).manhattanLength()<QApplication::startDragDistance())return;
 dragging_=true;
 const QPointF w=view_transform().inverted().map(e->position());
 if(held_)middle_=w+grab_;
 else{
  // Whole stage units, so a dropped object lines up with typed numbers.
  const QPointF d=w-grab_;
  if(key_)key_to_=w;
  else if(resizing_)object_to_=QRectF(object_from_.topLeft(),QSizeF(std::max(app::stage_edit::min_object_size,std::round(object_from_.width()+d.x())),
                                                              std::max(app::stage_edit::min_object_size,std::round(object_from_.height()+d.y()))));
  else object_to_=object_from_.translated(std::round(d.x()),std::round(d.y()));
 }
 update();
}

void StageView::mouseReleaseEvent(QMouseEvent* e){
 if(e->button()!=Qt::LeftButton||(!held_&&!held_object_))return;
 const auto id=held_,object=held_object_;const bool moved=dragging_,end=lift_end_,key=key_;
 held_=0;held_object_=0;dragging_=false;resizing_=false;lift_end_=false;key_=false;update();
 if(moved&&id)Q_EMIT point_dropped(id,middle_.x(),middle_.y());
 if(!moved||!object)return;
 if(key){
  // Let go over nothing: the door keeps the key it had.
  if(const auto pickup=app::stage_edit::pickup_at(objects_,key_to_.x(),key_to_.y()))Q_EMIT door_key_dropped(object,pickup);
 }else if(object_to_!=object_from_){
  if(end)Q_EMIT lift_end_placed(object,object_to_.x(),object_to_.y());
  else Q_EMIT object_placed(object,object_to_.x(),object_to_.y(),object_to_.width(),object_to_.height());
 }
}

// ---------------------------------------------------------------- Timeline
TimelineView::TimelineView(QWidget* parent):QWidget(parent){setMinimumHeight(120);setMouseTracking(false);setAttribute(Qt::WA_OpaquePaintEvent);}

void TimelineView::set_tracks(const QStringList& tracks,const std::vector<TimelineItem>& items,double length){
 tracks_=tracks;items_=items;length_=std::max(1.0,length);
 setMinimumHeight(ruler_+row_*std::max<int>(1,int(tracks_.size()))+8);
 update();
}
double TimelineView::to_x(double t)const{return header_+t/length_*(width()-header_-8);}
double TimelineView::to_time(double x)const{return std::clamp((x-header_)/(width()-header_-8)*length_,0.0,length_);}
QRectF TimelineView::item_rect(const TimelineItem& item)const{
 const double y=ruler_+item.track*row_+4;
 if(item.duration<=0)return {to_x(item.start)-6,y+3,12,row_-14.0};
 return {to_x(item.start),y,std::max(4.0,to_x(item.start+item.duration)-to_x(item.start)),row_-8.0};
}

void TimelineView::paintEvent(QPaintEvent*){
 QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
 p.fillRect(rect(),QColor(22,24,30));
 p.fillRect(QRect(0,0,width(),ruler_),QColor(32,35,44));
 p.setPen(QColor(150,155,170));
 const double step=length_<=12?1:length_<=60?5:length_<=600?30:300;
 for(double t=0;t<=length_+1e-9;t+=step){
  const double x=to_x(t);p.drawLine(QPointF(x,ruler_-6),QPointF(x,ruler_));
  p.drawText(QPointF(x+3,ruler_-8),QStringLiteral("%1%2").arg(t).arg(unit));
 }
 for(int i=0;i<tracks_.size();++i){
  const int y=ruler_+i*row_;
  p.fillRect(QRect(0,y,width(),row_),i%2?QColor(26,28,36):QColor(30,32,40));
  p.setPen(QColor(200,205,215));
  p.drawText(QRect(6,y,header_-10,row_),Qt::AlignVCenter|Qt::AlignLeft,fontMetrics().elidedText(tracks_[i],Qt::ElideRight,header_-12));
 }
 for(const auto& item:items_){
  const QRectF r=item_rect(item);
  p.setPen(item.id==selected_?QPen(Qt::white,2):QPen(item.color.darker(150),1));
  p.setBrush(item.color);
  if(item.duration<=0){
   QPolygonF d;d<<QPointF(r.center().x(),r.top())<<QPointF(r.right(),r.center().y())<<QPointF(r.center().x(),r.bottom())<<QPointF(r.left(),r.center().y());
   p.drawPolygon(d);
  }else{
   p.drawRoundedRect(r,3,3);
   p.setPen(Qt::black);p.drawText(r.adjusted(4,0,-2,0),Qt::AlignVCenter|Qt::AlignLeft,fontMetrics().elidedText(item.label,Qt::ElideRight,int(r.width())-6));
  }
 }
 p.setPen(QPen(QColor(255,90,90),2));
 const double x=to_x(playhead_);p.drawLine(QPointF(x,0),QPointF(x,height()));
}

void TimelineView::mousePressEvent(QMouseEvent* e){
 const QPointF pos=e->position();
 for(auto it=items_.rbegin();it!=items_.rend();++it){
  if(item_rect(*it).adjusted(-2,-2,2,2).contains(pos)){
   selected_=dragging_=it->id;drag_start_=it->start;drag_offset_=to_time(pos.x())-it->start;
   update();Q_EMIT item_selected(selected_);return;
  }
 }
 if(pos.x()>=header_){scrubbing_=true;playhead_=to_time(pos.x());update();Q_EMIT playhead_moved(playhead_);}
}
void TimelineView::mouseMoveEvent(QMouseEvent* e){
 if(scrubbing_){playhead_=to_time(e->position().x());update();Q_EMIT playhead_moved(playhead_);return;}
 if(!dragging_)return;
 for(auto& item:items_)if(item.id==dragging_){item.start=std::max(0.0,to_time(e->position().x())-drag_offset_);break;}
 update();
}
void TimelineView::mouseReleaseEvent(QMouseEvent*){
 scrubbing_=false;
 if(!dragging_)return;
 const auto id=dragging_;dragging_=0;
 for(const auto& item:items_)if(item.id==id&&std::abs(item.start-drag_start_)>1e-6)Q_EMIT item_moved(id,item.start);
}

// ---------------------------------------------------------------- Texture
TexturePreview::TexturePreview(QWidget* parent):QWidget(parent){setMinimumSize(200,200);setAttribute(Qt::WA_OpaquePaintEvent);}
void TexturePreview::paintEvent(QPaintEvent*){
 QPainter p(this);
 const int cell=12;
 for(int y=0;y<height();y+=cell)for(int x=0;x<width();x+=cell)
  p.fillRect(x,y,cell,cell,((x/cell+y/cell)%2)?QColor(46,48,56):QColor(36,38,46));
 if(image_.isNull()){p.setPen(QColor(200,205,215));p.drawText(rect(),Qt::AlignCenter,tr("Select an image asset"));return;}
 const double fit=std::min(double(width())/(image_.width()*tiles_),double(height())/(image_.height()*tiles_))*zoom_;
 const QSizeF tile(image_.width()*fit,image_.height()*fit);
 const QPointF origin((width()-tile.width()*tiles_)/2,(height()-tile.height()*tiles_)/2);
 p.setRenderHint(QPainter::SmoothPixmapTransform,fit<1);
 for(int y=0;y<tiles_;++y)for(int x=0;x<tiles_;++x)
  p.drawImage(QRectF(origin+QPointF(x*tile.width(),y*tile.height()),tile),image_);
 p.setPen(QColor(230,230,235));
 p.drawText(QRectF(6,4,width()-12,18),Qt::AlignLeft,QStringLiteral("%1 x %2").arg(image_.width()).arg(image_.height()));
}

// ---------------------------------------------------------------- Native bridge
struct NativeViewport::Native {
#ifdef _WIN32
 Dx12Device device;
 Dx12Viewport viewport;
 sprites::CharacterPreview preview;
 stage::Background background;
 std::vector<std::uint64_t> textures;   // ids currently in the preview cache
 QString synced;                        // layer key the background was built from
 bool preview_ready=false;
#endif
 bool active=false;
};

#ifdef _WIN32
namespace {
// Qt decodes the image (no WIC needed); Core receives tightly packed RGBA.
bool to_rgba(const QString& path,RgbaImage& out){
 QImage image(path);
 if(image.isNull())return false;
 if(image.width()>4096||image.height()>4096)image=image.scaled(4096,4096,Qt::KeepAspectRatio,Qt::SmoothTransformation);
 image=image.convertToFormat(QImage::Format_RGBA8888);
 out.width=unsigned(image.width());out.height=unsigned(image.height());
 out.pixels.resize(std::size_t(out.width)*out.height*4);
 for(unsigned y=0;y<out.height;++y)std::memcpy(out.pixels.data()+std::size_t(y)*out.width*4,image.constScanLine(int(y)),std::size_t(out.width)*4);
 return true;
}
constexpr std::uint64_t kind_texture_base=1;   // 6 solid colours for object kinds
constexpr std::uint64_t layer_texture_base=100;
}
#endif

NativeViewport::NativeViewport(QWidget* parent):QWidget(parent),native_(new Native){
 setMinimumSize(320,180);
 status_=tr("QPainter preview");
}
NativeViewport::~NativeViewport(){stop_native();}

bool NativeViewport::native_active()const{return native_&&native_->active;}

QPaintEngine* NativeViewport::paintEngine()const{
 return native_active()?nullptr:QWidget::paintEngine();
}

bool NativeViewport::start_native(){
#ifdef _WIN32
 if(native_->active)return true;
 setAttribute(Qt::WA_NativeWindow);
 setAttribute(Qt::WA_PaintOnScreen);
 setAttribute(Qt::WA_NoSystemBackground);
 const auto hwnd=reinterpret_cast<HWND>(winId());
 const qreal dpr=devicePixelRatioF();
 const UINT w=UINT(std::max(1.0,width()*dpr)),h=UINT(std::max(1.0,height()*dpr));
 bool device=native_->device.start();
 QString adapter=tr("hardware");
 if(!device){device=native_->device.start_warp();adapter=tr("WARP software");}
 if(!device||!native_->viewport.start(native_->device,hwnd,w,h)){
  native_->viewport.stop();native_->device.stop();
  setAttribute(Qt::WA_PaintOnScreen,false);
  status_=tr("DX12 unavailable; using QPainter preview");Q_EMIT status_changed(status_);update();
  return false;
 }
 native_->active=true;
 status_=tr("DX12 swap chain on editor window (%1 adapter)").arg(adapter);
 Q_EMIT status_changed(status_);update();
 return true;
#else
 status_=tr("Native DX12 bridge is Windows-only; using QPainter preview");
 Q_EMIT status_changed(status_);
 return false;
#endif
}

void NativeViewport::stop_native(){
#ifdef _WIN32
 if(!native_||!native_->active)return;
 native_->preview.reset_after_fence();native_->preview_ready=false;native_->textures.clear();native_->background={};native_->synced.clear();
 native_->viewport.stop();native_->device.stop();native_->active=false;
 setAttribute(Qt::WA_PaintOnScreen,false);
 status_=tr("QPainter preview");Q_EMIT status_changed(status_);
#endif
}

void NativeViewport::set_stage(const stage::InteractiveStage& objects,const stage::StageConfig& config){
 config_=config;objects_=objects.objects();
 layers_.clear();
 for(const auto& l:config.layers)if(!l.path.empty())
  layers_<<QStringLiteral("%1|%2").arg(QString::fromStdWString(l.path)).arg(l.depth);
 update();
}

int NativeViewport::native_textures()const{
#ifdef _WIN32
 return native_?int(native_->textures.size()):0;
#else
 return 0;
#endif
}

bool NativeViewport::render_native_frame(){
#ifdef _WIN32
 if(!native_active())return false;
 auto& n=*native_;
 if(!n.preview_ready){
  n.preview_ready=n.preview.start(n.device,80);
  if(!n.preview_ready)return false;
  static const QColor kinds[]={QColor(96,140,80),QColor(230,200,60),QColor(170,110,70),QColor(90,160,210),QColor(150,120,200),QColor(220,70,60)};
  for(std::uint64_t k=0;k<6;++k){
   RgbaImage solid;solid.width=solid.height=4;solid.pixels.resize(64);
   for(int i=0;i<16;++i){solid.pixels[i*4]=std::uint8_t(kinds[k].red());solid.pixels[i*4+1]=std::uint8_t(kinds[k].green());solid.pixels[i*4+2]=std::uint8_t(kinds[k].blue());solid.pixels[i*4+3]=255;}
   if(!n.preview.add_texture(n.viewport,n.device,kind_texture_base+k,solid))return false;
  }
 }
 // Rebuild the background only when the layer list changed.
 QString key;
 for(std::size_t i=0;i<config_.layers.size();++i){const auto& l=config_.layers[i];if(!l.path.empty())key+=QStringLiteral("%1|%2|%3|%4|%5|%6\n").arg(i).arg(QString::fromStdWString(l.path)).arg(l.depth).arg(l.x).arg(l.y).arg(l.visible);}
 if(key!=n.synced){
  for(auto id:n.textures)n.preview.remove_texture(n.viewport,n.device,id);
  n.textures.clear();n.background={};
  for(std::size_t i=0;i<config_.layers.size();++i){
   const auto& l=config_.layers[i];if(l.path.empty())continue;
   RgbaImage image;const auto id=layer_texture_base+i;
   if(!to_rgba(QString::fromStdWString(l.path),image))continue;
   if(!n.preview.add_texture(n.viewport,n.device,id,image))continue;
   n.textures.push_back(id);
   n.background.add({{id,l.depth,l.x,l.y,l.visible},id,image.width,image.height});
  }
  n.synced=key;
 }
 // Stage objects fit to the view, drawn over the parallax background.
 std::vector<sprites::RenderSprite> overlay;
 if(!objects_.empty()){
  QRectF r;
  for(const auto& o:objects_)r=r.united(QRectF(o.visual.bounds.x,o.visual.bounds.y,o.visual.bounds.width,o.visual.bounds.height));
  r.adjust(-32,-r.height()*0.6-64,32,32);
  const double dpr=devicePixelRatioF(),w=width()*dpr,h=height()*dpr;
  const double scale=std::min((w-20)/r.width(),(h-20)/r.height());
  const double ox=10+(w-20-r.width()*scale)/2-r.x()*scale,oy=10+(h-20-r.height()*scale)/2-r.y()*scale;
  for(const auto& o:objects_){
   if(!o.enabled)continue;
   const auto& b=o.visual.bounds;
   sprites::DrawSprite sprite{o.visual.id,{ox+b.x*scale,oy+b.y*scale,b.width*scale,b.height*scale},{0,0,4,4,0,0}};
   overlay.push_back({sprite,kind_texture_base+std::min<unsigned>(unsigned(o.kind),5),0,0,1,1});
  }
 }
 const double dpr=devicePixelRatioF();
 const bool ok=n.preview.stage_frame(n.viewport,n.device,n.background,{config_.camera_x,config_.camera_y},config_.zoom,
  scene2d::Scene{},{},{},width()*dpr,height()*dpr,true,overlay);
 const double ms=n.viewport.gpu_ms();
 const QString s=ok?tr("DX12: %1 layers, %2 objects%3").arg(n.background.size()).arg(overlay.size()).arg(ms>=0?tr(", %1 ms GPU").arg(ms,0,'f',3):QString())
                   :tr("DX12 frame failed");
 if(s!=status_){status_=s;Q_EMIT status_changed(status_);}
 return ok;
#else
 return false;
#endif
}

void NativeViewport::resizeEvent(QResizeEvent* e){
 QWidget::resizeEvent(e);
#ifdef _WIN32
 if(native_->active){
  const qreal dpr=devicePixelRatioF();
  if(!native_->viewport.resize(native_->device,UINT(std::max(1.0,width()*dpr)),UINT(std::max(1.0,height()*dpr))))stop_native();
 }
#endif
}

void NativeViewport::paintEvent(QPaintEvent*){
#ifdef _WIN32
 if(native_->active){
  if(!render_native_frame()){stop_native();update();}
  return;
 }
#endif
 QPainter p(this);
 p.fillRect(rect(),clear_);
 // Parallax layers as depth bands: deeper layers are darker and higher.
 int i=0;
 for(const auto& entry:layers_){
  const auto parts=entry.split('|');
  const double depth=parts.value(1).toDouble();
  const QColor c=QColor::fromHsv((200+i*37)%360,120,int(80+120*(1-depth)));
  const double top=height()*(0.25+0.5*(1-depth));
  p.fillRect(QRectF(0,top,width(),height()-top),QColor(c.red(),c.green(),c.blue(),120));
  p.setPen(QColor(230,230,235));
  p.drawText(QPointF(8,top+16),QFileInfo(parts.value(0)).fileName());
  ++i;
 }
 p.setPen(QColor(200,205,215));
 p.drawText(rect().adjusted(8,8,-8,-8),Qt::AlignRight|Qt::AlignTop,status_);
}

}
