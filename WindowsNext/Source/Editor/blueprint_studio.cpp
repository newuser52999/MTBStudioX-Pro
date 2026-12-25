#include "blueprint_studio.hpp"
#include "editor_document.hpp"
#include "../Core/blueprint_graph_serialization.hpp"
#include "../Core/blueprint_run_stack.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPolygonF>
#include <QPushButton>
#include <QSaveFile>
#include <QShortcut>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <sstream>

namespace mtb::editor {
using namespace blueprint;

namespace {
// ------------------------------------------------------------ node library
struct PinInfo { PinId id; PinDirection dir; PinType type; const char* label; bool required; };
struct NodeInfo { std::uint32_t type; const char* name; const char* category; QColor colour; std::vector<PinInfo> pins; };

const std::vector<NodeInfo>& library()
{
 using D=PinDirection; using T=PinType;
 static const QColor event(176,52,72),flow(70,90,170),math(40,130,110),io(150,110,40);
 static const std::vector<NodeInfo> list={
  {bp_types::OnStart,"On Start","Events",event,{{1,D::Output,T::Execution,"",false}}},
  {bp_types::OnTick,"On Tick","Events",event,{{1,D::Output,T::Execution,"",false}}},
  {bp_types::Print,"Print","Output",io,{{1,D::Input,T::Execution,"",false},{2,D::Output,T::Execution,"",false},{3,D::Input,T::Any,"value",false}}},
  {bp_types::Integer,"Integer","Values",math,{{1,D::Output,T::Integer,"value",false}}},
  {bp_types::Add,"Add","Math",math,{{1,D::Input,T::Integer,"a",true},{2,D::Input,T::Integer,"b",true},{3,D::Output,T::Integer,"sum",false}}},
  {bp_types::Multiply,"Multiply","Math",math,{{1,D::Input,T::Integer,"a",true},{2,D::Input,T::Integer,"b",true},{3,D::Output,T::Integer,"product",false}}},
  {bp_types::Greater,"Greater Than","Math",math,{{1,D::Input,T::Integer,"a",true},{2,D::Input,T::Integer,"b",true},{3,D::Output,T::Boolean,"a > b",false}}},
  {bp_types::Branch,"Branch","Flow",flow,{{1,D::Input,T::Execution,"",false},{2,D::Input,T::Boolean,"condition",false},{3,D::Output,T::Execution,"true",false},{4,D::Output,T::Execution,"false",false}}},
  {bp_types::Sequence,"Sequence","Flow",flow,{{1,D::Input,T::Execution,"",false},{2,D::Output,T::Execution,"first",false},{3,D::Output,T::Execution,"then",false}}},
  {bp_types::Counter,"Counter","Values",math,{{1,D::Input,T::Execution,"",false},{2,D::Output,T::Execution,"",false},{3,D::Output,T::Integer,"count",false}}},
 };
 return list;
}
const NodeInfo* info(std::uint32_t type)
{
 for(const auto& n:library())if(n.type==type)return &n;
 return nullptr;
}
const PinInfo* pin_info(std::uint32_t type,PinId pin)
{
 if(const auto* i=info(type))for(const auto& p:i->pins)if(p.id==pin)return &p;
 return nullptr;
}
QColor pin_colour(PinType t)
{
 switch(t){
  case PinType::Execution:return QColor(235,238,250);
  case PinType::Boolean:return QColor(220,70,70);
  case PinType::Integer:return QColor(60,200,170);
  case PinType::Float:return QColor(140,220,90);
  case PinType::String:return QColor(230,90,200);
  default:return QColor(170,175,200);
 }
}
QString value_text(const Value& v)
{
 if(std::holds_alternative<std::monostate>(v))return QStringLiteral("(none)");
 if(const auto* b=std::get_if<bool>(&v))return *b?QStringLiteral("true"):QStringLiteral("false");
 if(const auto* i=std::get_if<std::int64_t>(&v))return QString::number(*i);
 if(const auto* d=std::get_if<double>(&v))return QString::number(*d);
 if(const auto* s=std::get_if<std::string>(&v))return QString::fromStdString(*s);
 if(const auto* p=std::get_if<Vec3>(&v))return QStringLiteral("(%1, %2, %3)").arg(p->x).arg(p->y).arg(p->z);
 return {};
}
const char* problem_text(LoadProblem p)
{
 switch(p){
  case LoadProblem::InvalidGraph:return "the graph is not valid (a wire joins pins of different types or directions)";
  case LoadProblem::DuplicateGraph:return "the graph is already loaded";
  case LoadProblem::UnknownNodeType:return "a node type is not known to this editor";
  case LoadProblem::MultipleDataSources:return "a data input has more than one wire";
  case LoadProblem::RequiredInputUnconnected:return "a required input is not connected";
  default:return "ready";
 }
}
constexpr double node_w=176,header_h=24,row_h=20;
} // namespace

// ------------------------------------------------------------ canvas
BlueprintCanvas::BlueprintCanvas(GraphDocument& doc,BlueprintLayout& layout,QWidget* parent)
 :QWidget(parent),doc_(doc),layout_(layout)
{
 setFocusPolicy(Qt::StrongFocus);setMouseTracking(true);setMinimumSize(320,240);
}

NodeId BlueprintCanvas::add_node(std::uint32_t type,QPointF at)
{
 const auto* i=info(type);if(!i)return 0;
 NodeId id=1;for(const auto& n:doc_.nodes)id=std::max(id,n.id+1);
 Q_EMIT edit_started();
 GraphNode n;n.id=id;n.type_id=type;
 for(const auto& p:i->pins)n.pins.push_back({p.id,p.dir,p.type,p.required});
 doc_.nodes.push_back(std::move(n));
 layout_.positions[id]=at;
 if(type==bp_types::Integer)layout_.values[id]=0;
 sel_.set_only(id);update();Q_EMIT edited();
 return id;
}

bool BlueprintCanvas::connect_pins(NodeId from,PinId out,NodeId to,PinId in)
{
 const auto* a=blueprint::detail::find_node(doc_,from);const auto* b=blueprint::detail::find_node(doc_,to);
 if(!a||!b||from==to)return false;
 const auto* pa=blueprint::detail::find_pin(*a,out);const auto* pb=blueprint::detail::find_pin(*b,in);
 if(!pa||!pb||pa->direction!=PinDirection::Output||pb->direction!=PinDirection::Input)return false;
 if((pa->type==PinType::Execution)!=(pb->type==PinType::Execution))return false;
 if(!blueprint::detail::compatible(pa->type,pb->type))return false;
 Q_EMIT edit_started();
 auto& c=doc_.connections;
 // A data input has one source; an exec output has one target (replace).
 c.erase(std::remove_if(c.begin(),c.end(),[&](const GraphConnection& w){
  return (pb->type!=PinType::Execution&&w.to.node_id==to&&w.to.pin_id==in)||
         (pa->type==PinType::Execution&&w.from.node_id==from&&w.from.pin_id==out);}),c.end());
 c.push_back({{from,out},{to,in}});
 update();Q_EMIT edited();
 return true;
}

void BlueprintCanvas::remove_node(NodeId id)
{
 if(!blueprint::detail::find_node(doc_,id))return;
 Q_EMIT edit_started();
 auto& c=doc_.connections;
 c.erase(std::remove_if(c.begin(),c.end(),[id](const GraphConnection& w){return w.from.node_id==id||w.to.node_id==id;}),c.end());
 doc_.nodes.erase(std::remove_if(doc_.nodes.begin(),doc_.nodes.end(),[id](const GraphNode& n){return n.id==id;}),doc_.nodes.end());
 layout_.positions.erase(id);layout_.values.erase(id);
 if(layout_.breakpoints.erase(id))Q_EMIT breakpoint_toggled(id,false);
 sel_.remove(id);
 update();Q_EMIT edited();
}

std::size_t BlueprintCanvas::remove_selected()
{
 sel_.prune(doc_);
 if(sel_.empty())return 0;
 const auto ids=sel_.ids();
 Q_EMIT edit_started();
 const auto removed=blueprint::remove_nodes(doc_,ids);
 for(const auto id:ids){
  layout_.positions.erase(id);layout_.values.erase(id);
  if(layout_.breakpoints.erase(id))Q_EMIT breakpoint_toggled(id,false);
 }
 sel_.clear();
 update();Q_EMIT edited();
 return removed;
}

bool BlueprintCanvas::move_selected(QPointF by)
{
 sel_.prune(doc_);
 if(sel_.empty()||by.isNull()||!std::isfinite(by.x())||!std::isfinite(by.y()))return false;
 Q_EMIT edit_started();
 for(const auto id:sel_.ids())layout_.positions[id]+=by;
 update();Q_EMIT edited();
 return true;
}

void BlueprintCanvas::select_nodes(const std::vector<NodeId>& ids,bool additive)
{
 std::vector<NodeId> known;
 for(const auto id:ids)if(blueprint::detail::find_node(doc_,id))known.push_back(id);
 sel_.choose(std::move(known),additive);update();
}
void BlueprintCanvas::select_all(){sel_.select_all(doc_);update();}

void BlueprintCanvas::fit()
{
 if(doc_.nodes.empty()||width()<50||height()<50){fit_pending_=true;zoom_=1;pan_={40,40};update();return;}
 fit_pending_=false;
 QRectF box;for(const auto& n:doc_.nodes)box=box.united(node_rect(n));
 box.adjust(-30,-30,30,30);
 zoom_=std::clamp(std::min(width()/box.width(),height()/box.height()),0.3,1.0);
 pan_=QPointF(width()/2.0,height()/2.0)-box.center()*zoom_;
 update();
}
void BlueprintCanvas::resizeEvent(QResizeEvent* e){QWidget::resizeEvent(e);if(fit_pending_)fit();}
void BlueprintCanvas::set_run_marks(NodeId paused,NodeId failed){paused_=paused;failed_=failed;update();}
void BlueprintCanvas::forget_missing()
{
 const auto gone=[this](NodeId id){return id&&!blueprint::detail::find_node(doc_,id);};
 sel_.prune(doc_);
 if(gone(paused_))paused_=0;
 if(gone(failed_))failed_=0;
 if(drag_==Drag::Node||drag_==Drag::Wire||drag_==Drag::Box)drag_=Drag::None;
 update();
}
void BlueprintCanvas::set_heat(const std::vector<NodeHeat>& heat)
{
 std::map<NodeId,float> next;
 for(const auto& h:heat)next[h.node_id]=h.heat;
 if(next!=heat_){heat_=std::move(next);update();}
}
QPointF BlueprintCanvas::view_centre()const{return to_world(QPointF(width()/2.0,height()/2.0))-QPointF(node_w/2,40);}

QRectF BlueprintCanvas::node_rect(const GraphNode& n)const
{
 int ins=0,outs=0;
 for(const auto& p:n.pins)(p.direction==PinDirection::Input?ins:outs)++;
 const auto it=layout_.positions.find(n.id);
 const QPointF at=it==layout_.positions.end()?QPointF():it->second;
 const double extra=n.type_id==bp_types::Integer?row_h:0;
 return {at,QSizeF(node_w,header_h+std::max(ins,outs)*row_h+8+extra)};
}
QPointF BlueprintCanvas::pin_pos(const GraphNode& n,PinId pin)const
{
 const QRectF r=node_rect(n);
 int in_row=0,out_row=0;
 for(const auto& p:n.pins){
  const bool input=p.direction==PinDirection::Input;
  const int row=input?in_row++:out_row++;
  if(p.id==pin)return {input?r.left():r.right(),r.top()+header_h+row*row_h+row_h/2+4};
 }
 return r.center();
}
BlueprintCanvas::PinHit BlueprintCanvas::pin_at(QPointF w)const
{
 for(const auto& n:doc_.nodes)for(const auto& p:n.pins)
  if(QLineF(w,pin_pos(n,p.id)).length()<=9/zoom_+2)return {n.id,p.id,p.direction==PinDirection::Output};
 return {};
}
NodeId BlueprintCanvas::node_at(QPointF w)const
{
 for(auto it=doc_.nodes.rbegin();it!=doc_.nodes.rend();++it)if(node_rect(*it).contains(w))return it->id;
 return 0;
}

void BlueprintCanvas::paintEvent(QPaintEvent*)
{
 QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
 p.fillRect(rect(),QColor(14,17,36));
 // Grid
 const double step=32*zoom_;
 p.setPen(QColor(30,36,70));
 for(double x=std::fmod(pan_.x(),step);x<width();x+=step)p.drawLine(QPointF(x,0),QPointF(x,height()));
 for(double y=std::fmod(pan_.y(),step);y<height();y+=step)p.drawLine(QPointF(0,y),QPointF(width(),y));
 if(doc_.nodes.empty()){
  p.setPen(QColor(150,160,210));
  p.drawText(rect(),Qt::AlignCenter,tr("Double-click a node in the palette to add it.\nDrag from a pin to another pin to wire them. Right-click a node for breakpoints."));
 }
 auto bezier=[&](QPointF a,QPointF b){
  QPainterPath path(a);const double dx=std::max(40.0,std::abs(b.x()-a.x())*0.5);
  path.cubicTo(a+QPointF(dx,0),b-QPointF(dx,0),b);return path;};
 p.translate(pan_);p.scale(zoom_,zoom_);
 // Wires
 for(const auto& c:doc_.connections){
  const auto* a=blueprint::detail::find_node(doc_,c.from.node_id);const auto* b=blueprint::detail::find_node(doc_,c.to.node_id);
  if(!a||!b)continue;
  const auto* pin=blueprint::detail::find_pin(*a,c.from.pin_id);
  const bool exec=pin&&pin->type==PinType::Execution;
  p.setPen(QPen(pin?pin_colour(pin->type):Qt::gray,exec?3.0:2.0));p.setBrush(Qt::NoBrush);
  p.drawPath(bezier(pin_pos(*a,c.from.pin_id),pin_pos(*b,c.to.pin_id)));
 }
 if(drag_==Drag::Wire){
  const auto* a=blueprint::detail::find_node(doc_,wire_from_.node);
  if(a){p.setPen(QPen(QColor(251,191,36),2,Qt::DashLine));
   const QPointF s=pin_pos(*a,wire_from_.pin);
   p.drawPath(wire_from_.output?bezier(s,wire_end_):bezier(wire_end_,s));}
 }
 // Nodes
 QFont pin_font=font();pin_font.setPointSizeF(8.5);
 for(const auto& n:doc_.nodes){
  const auto* i=info(n.type_id);const QRectF r=node_rect(n);
  QColor outline(60,70,120);double width_pen=1.2;
  if(sel_.contains(n.id)){outline=n.id==sel_.primary()?QColor(150,185,255):QColor(110,145,235);width_pen=n.id==sel_.primary()?2.6:2;}
  if(n.id==paused_){outline=QColor(251,191,36);width_pen=3;}
  if(n.id==failed_){outline=QColor(239,68,68);width_pen=3;}
  p.setPen(QPen(outline,width_pen));p.setBrush(QColor(24,28,56,235));p.drawRoundedRect(r,6,6);
  QPainterPath head;head.addRoundedRect(QRectF(r.topLeft(),QSizeF(r.width(),header_h)),6,6);
  p.fillPath(head,i?i->colour:QColor(90,90,90));
  p.setPen(Qt::white);p.setFont(font());
  p.drawText(QRectF(r.left()+10,r.top(),r.width()-30,header_h),Qt::AlignVCenter,i?tr(i->name):tr("Unknown %1").arg(n.type_id));
  if(layout_.breakpoints.count(n.id)){p.setBrush(QColor(239,68,68));p.setPen(Qt::white);p.drawEllipse(QPointF(r.right()-12,r.top()+header_h/2),5,5);}
  if(watched_.count(n.id)){   // watched outputs: a cyan diamond beside the breakpoint dot
   const QPointF c(r.right()-26,r.top()+header_h/2);
   p.setBrush(QColor(56,189,248));p.setPen(Qt::white);
   p.drawPolygon(QPolygonF({c+QPointF(0,-5),c+QPointF(5,0),c+QPointF(0,5),c+QPointF(-5,0)}));
  }
  p.setFont(pin_font);
  for(const auto& pin:n.pins){
   const QPointF at=pin_pos(n,pin.id);const bool input=pin.direction==PinDirection::Input;
   p.setPen(QPen(pin_colour(pin.type),1.5));p.setBrush(pin.type==PinType::Execution?pin_colour(pin.type):QColor(20,24,48));
   if(pin.type==PinType::Execution){QPolygonF tri;tri<<at+QPointF(-4,-5)<<at+QPointF(5,0)<<at+QPointF(-4,5);p.drawPolygon(tri);}
   else p.drawEllipse(at,4.5,4.5);
   const auto* pi=pin_info(n.type_id,pin.id);
   if(pi&&*pi->label){p.setPen(QColor(200,206,235));
    const QRectF tr_rect=input?QRectF(at.x()+9,at.y()-9,node_w/2,18):QRectF(at.x()-9-node_w/2,at.y()-9,node_w/2,18);
    p.drawText(tr_rect,Qt::AlignVCenter|(input?Qt::AlignLeft:Qt::AlignRight),tr(pi->label));}
  }
  if(const auto h=heat_.find(n.id);h!=heat_.end()){
   // Heat bar along the bottom edge: colour and length follow the node's share
   // of the hottest node's time (Core blueprint_profiler_heat.hpp).
   const auto c=heat_colour(h->second);
   const QRectF bar(r.left()+6,r.bottom()-5,std::max(4.0,(r.width()-12)*double(h->second)),3);
   p.setPen(Qt::NoPen);p.setBrush(QColor(c.r,c.g,c.b));p.drawRoundedRect(bar,1.5,1.5);
  }
  if(n.type_id==bp_types::Integer){
   const auto v=layout_.values.count(n.id)?layout_.values.at(n.id):0;
   p.setPen(QColor(255,235,160));
   p.drawText(QRectF(r.left()+10,r.bottom()-row_h-4,r.width()-20,row_h),Qt::AlignVCenter,tr("= %1   (right-click to set)").arg(v));
  }
 }
 if(drag_==Drag::Box){
  const auto b=blueprint::selection_box(box_from_.x(),box_from_.y(),box_to_.x(),box_to_.y());
  p.setPen(QPen(QColor(120,160,255),1.0/zoom_,Qt::DashLine));p.setBrush(QColor(120,160,255,40));
  p.drawRect(QRectF(QPointF(b.left,b.top),QPointF(b.right,b.bottom)));
 }
}

void BlueprintCanvas::mousePressEvent(QMouseEvent* e)
{
 setFocus();
 const QPointF w=to_world(e->position());
 if(e->button()==Qt::MiddleButton||(e->button()==Qt::LeftButton&&e->modifiers().testFlag(Qt::AltModifier))){drag_=Drag::Pan;drag_last_=e->position();return;}
 if(e->button()!=Qt::LeftButton)return;
 if(const auto hit=pin_at(w);hit.node){drag_=Drag::Wire;wire_from_=hit;wire_end_=w;return;}
 const bool ctrl=e->modifiers().testFlag(Qt::ControlModifier);
 const NodeId hit=node_at(w);
 drag_moved_=false;drag_last_=e->position();
 if(!hit&&e->modifiers().testFlag(Qt::ShiftModifier)){
  // Box select: Shift replaces, Ctrl+Shift adds.
  drag_=Drag::Box;box_from_=box_to_=w;box_additive_=ctrl;update();return;
 }
 const bool drags=sel_.press(hit,ctrl);
 if(drags){drag_=Drag::Node;Q_EMIT edit_started();}  // a drag that moves nothing adds no undo step
 else drag_=hit||ctrl?Drag::None:Drag::Pan;
 update();
}
void BlueprintCanvas::mouseMoveEvent(QMouseEvent* e)
{
 if(drag_==Drag::Pan){pan_+=e->position()-drag_last_;drag_last_=e->position();update();}
 else if(drag_==Drag::Node&&!sel_.empty()){
  const QPointF by=(e->position()-drag_last_)/zoom_;
  if(!by.isNull()){drag_moved_=true;for(const auto id:sel_.ids())layout_.positions[id]+=by;}
  drag_last_=e->position();update();}
 else if(drag_==Drag::Box){box_to_=to_world(e->position());update();}
 else if(drag_==Drag::Wire){wire_end_=to_world(e->position());update();}
}
void BlueprintCanvas::mouseReleaseEvent(QMouseEvent* e)
{
 if(drag_==Drag::Wire){
  const auto hit=pin_at(to_world(e->position()));
  if(hit.node&&hit.output!=wire_from_.output){
   if(wire_from_.output)connect_pins(wire_from_.node,wire_from_.pin,hit.node,hit.pin);
   else connect_pins(hit.node,hit.pin,wire_from_.node,wire_from_.pin);
  }
 }else if(drag_==Drag::Node){sel_.release(drag_moved_);Q_EMIT edited();}
 else if(drag_==Drag::Box){
  box_to_=to_world(e->position());
  const auto box=blueprint::selection_box(box_from_.x(),box_from_.y(),box_to_.x(),box_to_.y());
  std::vector<blueprint::NodeBox> boxes;
  for(const auto& n:doc_.nodes){const QRectF r=node_rect(n);boxes.push_back({n.id,{r.left(),r.top(),r.right(),r.bottom()}});}
  sel_.choose(blueprint::nodes_in_box(boxes,box),box_additive_);
 }
 drag_=Drag::None;update();
}
void BlueprintCanvas::wheelEvent(QWheelEvent* e)
{
 const QPointF before=to_world(e->position());
 zoom_=std::clamp(zoom_*(e->angleDelta().y()>0?1.12:1/1.12),0.3,2.5);
 pan_=e->position()-before*zoom_;update();
}
void BlueprintCanvas::select(NodeId id)
{
 sel_.set_only(blueprint::detail::find_node(doc_,id)?id:0);update();
}
void BlueprintCanvas::centre_on(NodeId id)
{
 const auto* n=blueprint::detail::find_node(doc_,id);
 if(!n)return;
 pan_=QPointF(width()/2.0,height()/2.0)-node_rect(*n).center()*zoom_;
 fit_pending_=false;update();
}
bool BlueprintCanvas::node_visible(NodeId id)const
{
 const auto* n=blueprint::detail::find_node(doc_,id);
 return n&&QRectF(0,0,width(),height()).contains(to_screen(node_rect(*n).center()));
}

bool BlueprintCanvas::copy_selected()
{
 sel_.prune(doc_);
 if(sel_.empty())return false;
 Clipboard c;c.fragment=blueprint::copy_fragment(doc_,sel_.ids());
 if(c.fragment.empty())return false;
 for(const auto& n:c.fragment.nodes){
  if(const auto p=layout_.positions.find(n.id);p!=layout_.positions.end())c.positions[n.id]=p->second;
  if(const auto v=layout_.values.find(n.id);v!=layout_.values.end())c.values[n.id]=v->second;
 }
 clipboard_=std::move(c);
 return true;
}

std::vector<NodeId> BlueprintCanvas::paste(std::optional<QPointF> at)
{
 if(clipboard_.fragment.empty())return {};
 // Offset: the copy's top-left moves to `at`, or 32 units further per paste.
 QPointF top_left(0,0);bool first=true;
 for(const auto& [id,p]:clipboard_.positions){
  if(first){top_left=p;first=false;}else{top_left.setX(std::min(top_left.x(),p.x()));top_left.setY(std::min(top_left.y(),p.y()));}
 }
 const QPointF shift=at?*at-top_left:QPointF(32,32)*double(clipboard_.pastes+1);
 Q_EMIT edit_started();
 const auto map=blueprint::paste_fragment(doc_,clipboard_.fragment);
 if(!map){Q_EMIT edited();return {};}            // refused: unchanged, so no undo step
 std::vector<NodeId> added;
 for(const auto& [old_id,new_id]:*map){
  const auto p=clipboard_.positions.find(old_id);
  layout_.positions[new_id]=(p!=clipboard_.positions.end()?p->second:top_left)+shift;
  if(const auto v=clipboard_.values.find(old_id);v!=clipboard_.values.end())layout_.values[new_id]=v->second;
  else if(const auto* n=blueprint::detail::find_node(doc_,new_id);n&&n->type_id==bp_types::Integer)layout_.values[new_id]=0;
  added.push_back(new_id);
 }
 if(!at)++clipboard_.pastes;
 sel_.choose(added,false);sel_.add(added.front());update();Q_EMIT edited();
 return added;
}

std::vector<NodeId> BlueprintCanvas::duplicate_selected()
{
 // Keeps what was copied before: duplicating is not copying.
 Clipboard keep=clipboard_;
 if(!copy_selected())return {};
 auto added=paste();
 clipboard_=std::move(keep);
 return added;
}

void BlueprintCanvas::keyPressEvent(QKeyEvent* e)
{
 if((e->key()==Qt::Key_Delete||e->key()==Qt::Key_Backspace)&&!sel_.empty()){remove_selected();return;}
 if(e->matches(QKeySequence::SelectAll)){select_all();return;}
 if(e->key()==Qt::Key_Escape&&!sel_.empty()&&drag_==Drag::None){sel_.clear();update();return;}
 if(e->matches(QKeySequence::Copy)){copy_selected();return;}
 if(e->matches(QKeySequence::Paste)){paste();return;}
 if(e->key()==Qt::Key_D&&(e->modifiers()&Qt::ControlModifier)){duplicate_selected();return;}
 QWidget::keyPressEvent(e);
}
void BlueprintCanvas::contextMenuEvent(QContextMenuEvent* e)
{
 const QPointF w=to_world(e->pos());
 if(const auto hit=pin_at(w);hit.node&&!hit.output){
  QMenu m(this);auto* drop=m.addAction(tr("Disconnect this input"));
  if(m.exec(e->globalPos())==drop){Q_EMIT edit_started();auto& c=doc_.connections;
   c.erase(std::remove_if(c.begin(),c.end(),[&](const GraphConnection& x){return x.to.node_id==hit.node&&x.to.pin_id==hit.pin;}),c.end());
   update();Q_EMIT edited();}
  return;
 }
 const NodeId id=node_at(w);
 if(!id){
  QMenu m(this);auto* here=m.addAction(tr("Paste here (Ctrl+V)"));here->setEnabled(has_clipboard());
  if(m.exec(e->globalPos())==here)paste(w);
  return;
 }
 // Right-click inside the selection keeps the group for Copy, Duplicate
 // and Delete; elsewhere it chooses that node alone.
 if(!sel_.contains(id))sel_.set_only(id);else sel_.add(id);
 update();
 const bool group=sel_.size()>1;
 const auto* n=blueprint::detail::find_node(doc_,id);
 QMenu m(this);
 const bool has=layout_.breakpoints.count(id)!=0;
 auto* bp=m.addAction(has?tr("Remove breakpoint"):tr("Add breakpoint"));
 // A data-only node runs inside the node that reads it and is never held:
 // offer only to remove a breakpoint an older layout put there.
 if(!has&&!blueprint::can_hold_breakpoint(doc_,id)){bp->setEnabled(false);bp->setText(tr("Add breakpoint (data-only nodes run inside their reader)"));}
 QAction* set=n&&n->type_id==bp_types::Integer?m.addAction(tr("Set value...")):nullptr;
 auto* watch=m.addAction(watched_.count(id)?tr("Stop watching outputs"):tr("Watch outputs"));
 watch->setEnabled(watched_.count(id)||!PinWatchList::data_outputs(doc_,id).empty());
 m.addSeparator();auto* copy=m.addAction(tr("Copy (Ctrl+C)"));auto* dup=m.addAction(tr("Duplicate (Ctrl+D)"));
 m.addSeparator();auto* del=m.addAction(group?tr("Delete %1 nodes").arg(sel_.size()):tr("Delete node"));
 auto* chosen=m.exec(e->globalPos());
 if(chosen==bp){if(has)layout_.breakpoints.erase(id);else layout_.breakpoints.insert(id);Q_EMIT breakpoint_toggled(id,!has);update();Q_EMIT edited();}
 else if(set&&chosen==set){bool ok=false;
  const int v=QInputDialog::getInt(this,tr("Integer"),tr("Value"),int(layout_.values[id]),-1000000000,1000000000,1,&ok);
  if(ok){Q_EMIT edit_started();layout_.values[id]=v;update();Q_EMIT edited();}}
 else if(chosen==watch)Q_EMIT watch_toggled(id);
 else if(chosen==copy)copy_selected();
 else if(chosen==dup)duplicate_selected();
 else if(chosen==del)remove_selected();
}

// ------------------------------------------------------------ workspace
class BlueprintWorkspace final : public Workspace {
 GraphDocument graph_;BlueprintLayout layout_;QString name_;
 BlueprintCanvas* canvas_;QComboBox* graphs_;QListWidget* palette_;QLabel* state_;
 QPlainTextEdit* output_;QListWidget* trace_;QTableWidget* profile_;QCheckBox* heat_map_;QPushButton* export_csv_;
 QListWidget* run_stack_;std::vector<NodeId> run_stack_nodes_;
 QTableWidget* watch_table_;QLabel* watch_hint_;QPushButton *watch_remove_,*watch_clear_;PinWatchList watch_;
 QPushButton *run_,*pause_,*resume_,*step_node_,*step_graph_,*stop_,*undo_,*redo_;
 QLineEdit* find_;QLabel* find_count_;
 BlueprintEditHistory<BlueprintLayoutEdit> history_;
 NodeRegistry registry_;BlueprintExecutionHooks hooks_;GraphExecutor executor_{registry_,hooks_};
 QTimer ticker_,save_timer_;std::map<NodeId,std::int64_t> counters_;bool has_tick_events_=false;
 GraphId loaded_id_=0;
public:
 BlueprintWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Blueprint,parent){
  build_registry();
  auto* root=new QVBoxLayout(this);
  // Toolbar: graph file and run/debug controls.
  auto* bar=new QHBoxLayout;
  auto* title=new QLabel(tr("Blueprint Studio"));title->setObjectName("WorkspaceTitle");bar->addWidget(title);
  graphs_=new QComboBox;graphs_->setMinimumWidth(160);bar->addWidget(graphs_);
  auto* add_graph=new QPushButton(tr("New graph"));bar->addWidget(add_graph);
  undo_=new QPushButton(tr("Undo"));redo_=new QPushButton(tr("Redo"));
  undo_->setToolTip(tr("Undo the last graph edit (Ctrl+Z)"));redo_->setToolTip(tr("Redo (Ctrl+Y or Ctrl+Shift+Z)"));
  bar->addWidget(undo_);bar->addWidget(redo_);
  find_=new QLineEdit;find_->setPlaceholderText(tr("Find node (Ctrl+F)"));find_->setClearButtonEnabled(true);
  find_->setMaximumWidth(180);
  find_->setToolTip(tr("Name, category, value or #id. Enter or F3: next match; Shift+F3: previous; Esc: back to the graph"));
  find_count_=new QLabel;find_count_->setMinimumWidth(56);
  bar->addWidget(find_);bar->addWidget(find_count_);
  bar->addSpacing(12);
  run_=new QPushButton(tr("▶ Run"));run_->setObjectName("BuildButton");
  pause_=new QPushButton(tr("Pause"));resume_=new QPushButton(tr("Resume"));
  step_node_=new QPushButton(tr("Step node"));step_graph_=new QPushButton(tr("Step graph"));stop_=new QPushButton(tr("■ Stop"));
  for(auto* b:{run_,pause_,resume_,step_node_,step_graph_,stop_})bar->addWidget(b);
  state_=new QLabel;bar->addWidget(state_,1);
  root->addLayout(bar);
  auto* split=new QSplitter(Qt::Horizontal);
  palette_=new QListWidget;palette_->setMaximumWidth(170);
  for(const auto& n:library()){auto* item=new QListWidgetItem(QStringLiteral("%1  ·  %2").arg(tr(n.name),tr(n.category)));item->setData(Qt::UserRole,int(n.type));palette_->addItem(item);}
  palette_->setToolTip(tr("Double-click to add a node"));
  canvas_=new BlueprintCanvas(graph_,layout_);
  auto* tabs=new QTabWidget;tabs->setMinimumWidth(260);
  output_=new QPlainTextEdit;output_->setReadOnly(true);
  trace_=new QListWidget;
  profile_=new QTableWidget(0,5);profile_->setHorizontalHeaderLabels({tr("Node"),tr("Calls"),tr("Fails"),tr("Mean ms"),tr("Max ms")});
  profile_->verticalHeader()->hide();profile_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  auto* profile_page=new QWidget;auto* profile_box=new QVBoxLayout(profile_page);profile_box->setContentsMargins(0,0,0,0);
  auto* profile_bar=new QHBoxLayout;
  heat_map_=new QCheckBox(tr("Heat map"));heat_map_->setChecked(true);
  heat_map_->setToolTip(tr("Colour bar under each node: its share of the slowest node's total time"));
  export_csv_=new QPushButton(tr("Export CSV…"));
  profile_bar->addWidget(heat_map_);profile_bar->addStretch(1);profile_bar->addWidget(export_csv_);
  profile_box->addLayout(profile_bar);profile_box->addWidget(profile_,1);
  // Watch (Core blueprint_pin_watch.hpp): chosen data outputs with the last
  // value the executor wrote, refreshed after every tick, pause and step.
  auto* watch_page=new QWidget;auto* watch_box=new QVBoxLayout(watch_page);watch_box->setContentsMargins(0,0,0,0);
  auto* watch_bar=new QHBoxLayout;
  watch_hint_=new QLabel;watch_hint_->setWordWrap(true);
  watch_remove_=new QPushButton(tr("Remove"));watch_clear_=new QPushButton(tr("Clear"));
  watch_bar->addWidget(watch_hint_,1);watch_bar->addWidget(watch_remove_);watch_bar->addWidget(watch_clear_);
  watch_table_=new QTableWidget(0,4);watch_table_->setHorizontalHeaderLabels({tr("Node"),tr("Pin"),tr("Value"),tr("Changes")});
  watch_table_->verticalHeader()->hide();watch_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  watch_table_->setSelectionBehavior(QAbstractItemView::SelectRows);watch_table_->horizontalHeader()->setStretchLastSection(true);
  watch_box->addLayout(watch_bar);watch_box->addWidget(watch_table_,1);
  // Run stack (Core blueprint_run_stack.hpp): the held node, what runs next
  // and which output queued it, then the nodes already run in this tick.
  run_stack_=new QListWidget;
  run_stack_->setToolTip(tr("Where the graph is held, what runs next, and what ran in this tick (newest first). Double-click a row to show the node."));
  tabs->addTab(output_,tr("Output"));tabs->addTab(trace_,tr("Trace"));tabs->addTab(profile_page,tr("Profiler"));tabs->addTab(watch_page,tr("Watch"));
  tabs->addTab(run_stack_,tr("Run stack"));
  split->addWidget(palette_);split->addWidget(canvas_);split->addWidget(tabs);
  split->setStretchFactor(1,1);split->setSizes({150,700,280});
  root->addWidget(split,1);

  connect(palette_,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* it){
   if(!loaded())return;canvas_->add_node(std::uint32_t(it->data(Qt::UserRole).toInt()),canvas_->view_centre());});
  connect(canvas_,&BlueprintCanvas::edit_started,this,[this]{history_.begin(edit_state());});
  connect(canvas_,&BlueprintCanvas::edited,this,[this]{history_.commit(edit_state());save_timer_.start();update_state();});
  connect(undo_,&QPushButton::clicked,this,[this]{undo();});
  connect(redo_,&QPushButton::clicked,this,[this]{redo();});
  // Standard keys bind every platform binding (Windows: Ctrl+Z; Ctrl+Y and
  // Ctrl+Shift+Z). One shortcut per action: two with the same key would be
  // ambiguous and neither would fire.
  auto* undo_keys=new QShortcut(QKeySequence::Undo,this);undo_keys->setContext(Qt::WidgetWithChildrenShortcut);
  connect(undo_keys,&QShortcut::activated,this,[this]{undo();});
  auto* redo_keys=new QShortcut(QKeySequence::Redo,this);redo_keys->setContext(Qt::WidgetWithChildrenShortcut);
  connect(redo_keys,&QShortcut::activated,this,[this]{redo();});
  // Find (Core blueprint_node_search.hpp): typing jumps to the best match;
  // Enter and F3 step on, Shift+F3 steps back, both wrapping.
  connect(find_,&QLineEdit::textChanged,this,[this]{find(true,true);});
  connect(find_,&QLineEdit::returnPressed,this,[this]{find(true,false);});
  auto* find_keys=new QShortcut(QKeySequence::Find,this);find_keys->setContext(Qt::WidgetWithChildrenShortcut);
  connect(find_keys,&QShortcut::activated,this,[this]{find_->setFocus(Qt::ShortcutFocusReason);find_->selectAll();});
  auto* next_keys=new QShortcut(QKeySequence::FindNext,this);next_keys->setContext(Qt::WidgetWithChildrenShortcut);
  connect(next_keys,&QShortcut::activated,this,[this]{find(true,false);});
  auto* prev_keys=new QShortcut(QKeySequence::FindPrevious,this);prev_keys->setContext(Qt::WidgetWithChildrenShortcut);
  connect(prev_keys,&QShortcut::activated,this,[this]{find(false,false);});
  auto* find_escape=new QShortcut(QKeySequence(Qt::Key_Escape),find_);find_escape->setContext(Qt::WidgetShortcut);
  connect(find_escape,&QShortcut::activated,this,[this]{find_->clear();canvas_->setFocus(Qt::ShortcutFocusReason);});
  connect(canvas_,&BlueprintCanvas::breakpoint_toggled,this,[this](NodeId n,bool on){
   if(on)hooks_.debugger().add_breakpoint(graph_.id,n);else hooks_.debugger().remove_breakpoint(graph_.id,n);});
  connect(graphs_,&QComboBox::currentTextChanged,this,[this](const QString& n){if(!n.isEmpty()&&n!=name_)open_graph(n);});
  connect(add_graph,&QPushButton::clicked,this,[this]{
   bool ok=false;const QString n=QInputDialog::getText(this,tr("New graph"),tr("Name"),QLineEdit::Normal,tr("Graph %1").arg(graphs_->count()+1),&ok);
   if(ok&&!n.trimmed().isEmpty())new_graph(n.trimmed());});
  connect(heat_map_,&QCheckBox::toggled,this,[this]{update_state();});
  connect(canvas_,&BlueprintCanvas::watch_toggled,this,[this](NodeId n){toggle_watch(n);});
  connect(watch_clear_,&QPushButton::clicked,this,[this]{watch_.clear();update_state();});
  connect(run_stack_,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* it){
   const int row=run_stack_->row(it);
   if(row<0||std::size_t(row)>=run_stack_nodes_.size())return;
   const NodeId n=run_stack_nodes_[std::size_t(row)];
   if(n&&blueprint::detail::find_node(graph_,n)){canvas_->select(n);canvas_->centre_on(n);}});
  connect(watch_remove_,&QPushButton::clicked,this,[this]{remove_watch_rows();});
  connect(watch_table_,&QTableWidget::itemSelectionChanged,this,[this]{watch_remove_->setEnabled(!watch_table_->selectedItems().isEmpty());});
  connect(watch_table_,&QTableWidget::cellDoubleClicked,this,[this](int row,int){
   if(row>=0&&std::size_t(row)<watch_.size()){const NodeId n=watch_.entries()[std::size_t(row)].node;canvas_->select(n);canvas_->centre_on(n);}});
  connect(export_csv_,&QPushButton::clicked,this,[this]{
   const QString start=QDir(doc_->is_open()?doc_->folder():QDir::homePath()).filePath(name_+QStringLiteral("_profile.csv"));
   const QString path=QFileDialog::getSaveFileName(this,tr("Export profiler CSV"),start,tr("CSV files (*.csv)"));
   if(path.isEmpty())return;
   if(export_profile(path))output_->appendPlainText(tr("Profiler data saved to %1").arg(QDir::toNativeSeparators(path)));
   else output_->appendPlainText(tr("Could not save profiler data to %1").arg(QDir::toNativeSeparators(path)));});
  connect(run_,&QPushButton::clicked,this,[this]{run();});
  connect(pause_,&QPushButton::clicked,this,[this]{executor_.pause(graph_.id);update_state();});
  connect(resume_,&QPushButton::clicked,this,[this]{executor_.resume(graph_.id);continue_run();});
  connect(step_node_,&QPushButton::clicked,this,[this]{executor_.step_node(graph_.id);tick_once();});
  connect(step_graph_,&QPushButton::clicked,this,[this]{executor_.step_graph(graph_.id);tick_once();});
  connect(stop_,&QPushButton::clicked,this,[this]{executor_.stop(graph_.id);ticker_.stop();tick_once();});
  ticker_.setInterval(33);connect(&ticker_,&QTimer::timeout,this,[this]{tick_once();});
  save_timer_.setSingleShot(true);save_timer_.setInterval(400);connect(&save_timer_,&QTimer::timeout,this,[this]{save();});
  update_state();
 }
 ~BlueprintWorkspace()override{ticker_.stop();if(save_timer_.isActive())save();}

 void refresh()override{
  const QString dir=folder();
  const QSignalBlocker b(graphs_);
  graphs_->clear();
  if(dir.isEmpty()){name_.clear();graph_={};layout_={};history_.clear();watch_.clear();canvas_->forget_missing();update_state();return;}
  for(const auto& f:QDir(dir).entryList({QStringLiteral("*.mtbbp")},QDir::Files,QDir::Name))graphs_->addItem(f.chopped(6));
  if(graphs_->count()==0){new_graph(tr("Main"));return;}
  const int keep=graphs_->findText(name_);
  graphs_->setCurrentIndex(keep>=0?keep:0);
  if(keep<0)open_graph(graphs_->currentText());
 }

 bool self_test(QString& log)override;

private:
 bool loaded()const{return !name_.isEmpty();}
 // ---- undo and redo (Core blueprint_edit_history.hpp)
 BlueprintEditState<BlueprintLayoutEdit> edit_state()const{return {graph_,{layout_.positions,layout_.values}};}
 bool show_edit_state(const BlueprintEditState<BlueprintLayoutEdit>& s){
  if(!loaded()||s.graph.id!=graph_.id)return false;   // never restore another graph's step
  graph_=s.graph;layout_.positions=s.layout.positions;layout_.values=s.layout.values;
  // Breakpoints stay, except on nodes the step removed (or turned data-only).
  for(auto it=layout_.breakpoints.begin();it!=layout_.breakpoints.end();){
   if(blueprint::can_hold_breakpoint(graph_,*it)){++it;continue;}
   hooks_.debugger().remove_breakpoint(graph_.id,*it);it=layout_.breakpoints.erase(it);
  }
  canvas_->forget_missing();save_timer_.start();
  return true;
 }
 // update_state() after the history call: inside apply the step has not yet
 // moved to the other stack, so Undo/Redo would show the old availability.
 bool undo(){const bool done=history_.undo(edit_state(),[this](const auto& s){return show_edit_state(s);});update_state();return done;}
 bool redo(){const bool done=history_.redo(edit_state(),[this](const auto& s){return show_edit_state(s);});update_state();return done;}
 // ---- find (Core blueprint_node_search.hpp)
 // One entry per node with its palette name and category as shown; the
 // English name is listed too when a translation differs, so either finds it.
 std::vector<NodeSearchEntry> search_entries()const{
  std::vector<NodeSearchEntry> out;out.reserve(graph_.nodes.size());
  for(const auto& n:graph_.nodes){
   const auto* i=info(n.type_id);
   NodeSearchEntry e;e.id=n.id;
   e.name=i?tr(i->name).toStdString():tr("Unknown node").toStdString();
   e.category=i?tr(i->category).toStdString():std::string();
   if(const auto v=layout_.values.find(n.id);v!=layout_.values.end()&&n.type_id==bp_types::Integer)e.value=std::int64_t(v->second);
   out.push_back(e);
   if(i&&e.name!=i->name){e.name=i->name;e.category=i->category;out.push_back(std::move(e));}
  }
  return out;
 }
 // restart: the best match (as the text changes). Otherwise the match after
 // (or before) the selected node. Returns the node found, or 0.
 NodeId find(bool forward,bool restart){
  const std::string text=find_->text().toStdString();
  const auto hits=loaded()?search_nodes(search_entries(),text):std::vector<NodeSearchHit>{};
  if(hits.empty()){find_count_->setText(text.find_first_not_of(" \t")==std::string::npos?QString():tr("No match"));return 0;}
  const NodeId target=restart?hits.front().id:next_match(hits,canvas_->selected(),forward);
  canvas_->select(target);canvas_->centre_on(target);
  find_count_->setText(tr("%1 of %2").arg(match_position(hits,target)).arg(hits.size()));
  return target;
 }
 // After an edit or another graph: the count follows without moving the view.
 void refresh_find_count(){
  const std::string text=find_->text().toStdString();
  if(text.find_first_not_of(" \t")==std::string::npos){find_count_->clear();return;}
  const auto hits=loaded()?search_nodes(search_entries(),text):std::vector<NodeSearchHit>{};
  const auto at=match_position(hits,canvas_->selected());
  find_count_->setText(hits.empty()?tr("No match"):at?tr("%1 of %2").arg(at).arg(hits.size()):tr("%1 found").arg(hits.size()));
 }
 QString folder()const{
  if(!doc_->is_open())return {};
  QDir d(doc_->folder());d.mkpath(QStringLiteral("Blueprints"));
  return d.filePath(QStringLiteral("Blueprints"));
 }
 QString graph_path(const QString& n)const{return QDir(folder()).filePath(n+QStringLiteral(".mtbbp"));}
 // Writes this graph's profiler table (Core export_csv) atomically.
 bool export_profile(const QString& path){
  if(!loaded())return false;
  const std::string csv=profile_csv(hooks_.profiler(),graph_.id);
  QSaveFile f(path);
  if(!f.open(QIODevice::WriteOnly))return false;
  if(f.write(csv.data(),qint64(csv.size()))!=qint64(csv.size())){f.cancelWriting();return false;}
  return f.commit();
 }

 // ---- watch (Core blueprint_pin_watch.hpp)
 // Node menu: watch all of a node's data outputs, or stop when all are watched.
 bool toggle_watch(NodeId n){
  if(!loaded())return false;
  const bool was=watch_.watches_node(graph_,n);
  const bool now=watch_.toggle_node(graph_,n);
  if(!was&&!now&&!PinWatchList::data_outputs(graph_,n).empty())
   output_->appendPlainText(tr("The watch list is full (%1 pins). Remove some to watch node %2.").arg(watch_.limit()).arg(n));
  update_state();
  return now;
 }
 void remove_watch_rows(){
  std::vector<std::pair<NodeId,PinId>> gone;
  for(const auto& r:watch_table_->selectionModel()->selectedRows())
   if(r.row()>=0&&std::size_t(r.row())<watch_.size()){const auto& w=watch_.entries()[std::size_t(r.row())];gone.emplace_back(w.node,w.pin);}
  for(const auto& [n,p]:gone)watch_.remove(n,p);
  update_state();
 }
 // Drops pins that left the graph, reads the executor, refills the table.
 void update_watch(){
  watch_.prune(graph_);
  if(loaded_id_)watch_.refresh([this](NodeId n,PinId p){return executor_.last_value(graph_.id,n,p);});
  watch_table_->setRowCount(int(watch_.size()));
  std::set<NodeId> nodes;
  for(int r=0;r<int(watch_.size());++r){
   const auto& w=watch_.entries()[std::size_t(r)];
   if(watch_.watches_node(graph_,w.node))nodes.insert(w.node);
   const auto* n=blueprint::detail::find_node(graph_,w.node);
   const auto* i=n?info(n->type_id):nullptr;
   const auto* pi=n?pin_info(n->type_id,w.pin):nullptr;
   const QStringList cells={QStringLiteral("%1 %2").arg(w.node).arg(i?tr(i->name):QString()),
    pi&&*pi->label?tr(pi->label):QStringLiteral("#%1").arg(w.pin),
    w.has_value?QString::fromStdString(format_watch_value(w.value)):tr("not run yet"),QString::number(w.changes)};
   for(int c=0;c<cells.size();++c){
    auto* item=new QTableWidgetItem(cells[c]);
    if(w.changed){QFont f=item->font();f.setBold(true);item->setFont(f);}
    if(c==2&&w.has_value)item->setToolTip(QString::fromStdString(format_watch_value(w.value,2000)));
    watch_table_->setItem(r,c,item);
   }
  }
  canvas_->set_watched(std::move(nodes));
  watch_hint_->setText(watch_.empty()?tr("Right-click a node and choose Watch outputs."):
   tr("%1 of %2 pins · bold: changed since the last update").arg(watch_.size()).arg(watch_.limit()));
  watch_clear_->setEnabled(!watch_.empty());
  watch_remove_->setEnabled(!watch_table_->selectedItems().isEmpty());
 }

 // Run stack tab: one row per held, queued or run node (Core blueprint_run_stack.hpp).
 void update_run_stack(){
  run_stack_->clear();run_stack_nodes_.clear();
  const auto view=loaded_id_?build_run_stack(snapshot_run_stack(executor_,graph_.id)):RunStackView{};
  const NodeNameFn name_of=[this](NodeId id)->std::string{
   const auto* n=blueprint::detail::find_node(graph_,id);
   const auto* i=n?info(n->type_id):nullptr;
   return i?tr(i->name).toStdString():std::string();};
  for(const auto& r:view.rows){
   auto* item=new QListWidgetItem(QString::fromStdString(describe_run_row(r,name_of)));
   if(r.kind==RunRowKind::Held||r.kind==RunRowKind::Faulted){QFont f=item->font();f.setBold(true);item->setFont(f);}
   run_stack_->addItem(item);run_stack_nodes_.push_back(r.kind==RunRowKind::More?0:r.node);
  }
  if(view.empty()){
   auto* item=new QListWidgetItem(tr("Nothing is under way. Pause, step or stop at a breakpoint to see what runs next."));
   item->setFlags(Qt::NoItemFlags);run_stack_->addItem(item);run_stack_nodes_.push_back(0);
  }
 }

 void build_registry(){
  auto add=[this](std::uint32_t t,NodeFunction f){registry_.add(t,{info(t)->name,std::move(f)});};
  add(bp_types::OnStart,[](NodeContext& c){c.fire(1);return NodeStatus::Ok;});
  add(bp_types::OnTick,[](NodeContext& c){c.fire(1);return NodeStatus::Ok;});
  add(bp_types::Print,[this](NodeContext& c){output_->appendPlainText(value_text(c.input(3)));c.fire(2);return NodeStatus::Ok;});
  add(bp_types::Integer,[this](NodeContext& c){const auto it=layout_.values.find(c.node());c.set_output(1,std::int64_t(it==layout_.values.end()?0:it->second));return NodeStatus::Ok;});
  add(bp_types::Add,[](NodeContext& c){const auto a=c.input_as<std::int64_t>(1,0);const auto b=c.input_as<std::int64_t>(2,0);c.set_output(3,a+b);return NodeStatus::Ok;});
  add(bp_types::Multiply,[](NodeContext& c){const auto a=c.input_as<std::int64_t>(1,0);const auto b=c.input_as<std::int64_t>(2,0);c.set_output(3,a*b);return NodeStatus::Ok;});
  add(bp_types::Greater,[](NodeContext& c){const auto a=c.input_as<std::int64_t>(1,0);const auto b=c.input_as<std::int64_t>(2,0);c.set_output(3,a>b);return NodeStatus::Ok;});
  add(bp_types::Branch,[](NodeContext& c){c.fire(c.input_as<bool>(2,false)?3:4);return NodeStatus::Ok;});
  add(bp_types::Sequence,[](NodeContext& c){c.fire(2);c.fire(3);return NodeStatus::Ok;});
  add(bp_types::Counter,[this](NodeContext& c){c.set_output(3,++counters_[c.node()]);c.fire(2);return NodeStatus::Ok;});
 }

 // ---- persistence (Core serialization + editor layout side file)
 void new_graph(const QString& n){
  save();
  GraphId id=1;
  for(int i=0;i<graphs_->count();++i){GraphDocument g;if(read_graph(graph_path(graphs_->itemText(i)),g))id=std::max(id,g.id+1);}
  graph_={};graph_.id=id;layout_={};name_=n;history_.clear();watch_.clear();
  save();
  const QSignalBlocker b(graphs_);
  if(graphs_->findText(n)<0)graphs_->addItem(n);
  graphs_->setCurrentText(n);
  reset_run();canvas_->update();update_state();
 }
 static bool read_graph(const QString& path,GraphDocument& g){
  QFile f(path);if(!f.open(QIODevice::ReadOnly))return false;
  std::istringstream in(f.readAll().toStdString());
  return bool(load_graph_document(in,g));
 }
 bool open_graph(const QString& n){
  save();
  GraphDocument g;
  if(!read_graph(graph_path(n),g)){Q_EMIT doc_->message(tr("Blueprint %1 could not be read").arg(n));return false;}
  graph_=std::move(g);layout_={};name_=n;history_.clear();watch_.clear();
  QFile lf(graph_path(n)+QStringLiteral(".layout.json"));
  if(lf.open(QIODevice::ReadOnly)){
   const auto o=QJsonDocument::fromJson(lf.readAll()).object();
   for(const auto& v:o.value(QStringLiteral("nodes")).toArray()){
    const auto e=v.toObject();const NodeId id=NodeId(e.value(QStringLiteral("id")).toInteger());
    layout_.positions[id]=QPointF(e.value(QStringLiteral("x")).toDouble(),e.value(QStringLiteral("y")).toDouble());
    if(e.contains(QStringLiteral("value")))layout_.values[id]=e.value(QStringLiteral("value")).toInteger();
    if(e.value(QStringLiteral("breakpoint")).toBool())layout_.breakpoints.insert(id);
   }
  }
  // Nodes without a saved position get a simple column layout.
  double y=0;for(const auto& node:graph_.nodes)if(!layout_.positions.count(node.id)){layout_.positions[node.id]=QPointF(0,y);y+=120;}
  // Breakpoints saved on data-only (or missing) nodes could never be hit.
  std::erase_if(layout_.breakpoints,[this](NodeId id){return !blueprint::can_hold_breakpoint(graph_,id);});
  reset_run();canvas_->fit();update_state();
  return true;
 }
 bool save(){
  save_timer_.stop();
  if(!loaded()||folder().isEmpty())return false;
  std::ostringstream out;
  if(!save_graph_document(out,graph_)){Q_EMIT doc_->message(tr("Blueprint %1 is not valid and was not saved").arg(name_));return false;}
  QSaveFile f(graph_path(name_));
  if(!f.open(QIODevice::WriteOnly))return false;
  const auto bytes=out.str();f.write(bytes.data(),qint64(bytes.size()));
  if(!f.commit())return false;
  QJsonArray nodes;
  for(const auto& node:graph_.nodes){
   QJsonObject e{{QStringLiteral("id"),qint64(node.id)}};
   const auto p=layout_.positions.count(node.id)?layout_.positions.at(node.id):QPointF();
   e[QStringLiteral("x")]=p.x();e[QStringLiteral("y")]=p.y();
   if(layout_.values.count(node.id))e[QStringLiteral("value")]=layout_.values.at(node.id);
   if(layout_.breakpoints.count(node.id))e[QStringLiteral("breakpoint")]=true;
   nodes.append(e);
  }
  QSaveFile lf(graph_path(name_)+QStringLiteral(".layout.json"));
  if(!lf.open(QIODevice::WriteOnly))return false;
  lf.write(QJsonDocument(QJsonObject{{QStringLiteral("format"),1},{QStringLiteral("nodes"),nodes}}).toJson());
  return lf.commit();
 }

 // ---- running
 void reset_run(){
  ticker_.stop();
  if(loaded_id_)executor_.unload(loaded_id_);
  loaded_id_=0;counters_.clear();canvas_->set_run_marks(0,0);watch_.forget_values();
 }
 bool run(){
  if(!loaded())return false;
  reset_run();save();
  hooks_.debugger().clear_breakpoints();
  for(const auto id:layout_.breakpoints)hooks_.debugger().add_breakpoint(graph_.id,id);
  const auto result=executor_.load(graph_);
  if(!result.ok()){
   output_->appendPlainText(tr("Cannot run: %1%2.").arg(tr(problem_text(result.problem)),
    result.node?tr(" (node %1)").arg(result.node):QString()));
   canvas_->set_run_marks(0,result.node);update_state();return false;
  }
  loaded_id_=graph_.id;
  bool any=false;has_tick_events_=false;
  for(const auto& n:graph_.nodes){
   if(n.type_id==bp_types::OnStart)any=executor_.trigger(graph_.id,n.id)||any;
   if(n.type_id==bp_types::OnTick)has_tick_events_=true;
  }
  if(!any&&!has_tick_events_){output_->appendPlainText(tr("Add an On Start or On Tick node to run this graph."));update_state();return false;}
  output_->appendPlainText(tr("— run %1 —").arg(name_));
  tick_once();
  if(has_tick_events_||executor_.state(graph_.id)==GraphRunState::Running)ticker_.start();
  return true;
 }
 void continue_run(){tick_once();if(has_tick_events_&&loaded_id_)ticker_.start();}
 TickResult tick_once(){
  if(!loaded_id_){update_state();return TickResult::Idle;}
  const auto s=executor_.state(graph_.id);
  if(has_tick_events_&&s!=GraphRunState::Paused&&s!=GraphRunState::Stopped&&s!=GraphRunState::Faulted&&executor_.pending(graph_.id)==0)
   for(const auto& n:graph_.nodes)if(n.type_id==bp_types::OnTick)executor_.trigger(graph_.id,n.id);
  const auto r=executor_.tick(graph_.id);
  if(r==TickResult::Faulted){
   const auto e=executor_.error(graph_.id);
   output_->appendPlainText(tr("Error in node %1: %2").arg(e.node).arg(QString::fromStdString(e.message)));
   ticker_.stop();
  }
  if(r==TickResult::Stopped)ticker_.stop();
  if(!has_tick_events_&&(r==TickResult::Completed||r==TickResult::Idle)&&executor_.pending(graph_.id)==0)ticker_.stop();
  update_state();
  return r;
 }
 void update_state(){
  const bool ok=loaded();
  const auto s=loaded_id_?executor_.state(graph_.id):GraphRunState::Idle;
  const NodeId held=loaded_id_?executor_.paused_at(graph_.id):0;
  canvas_->set_run_marks(s==GraphRunState::Paused?held:0,s==GraphRunState::Faulted?executor_.error(graph_.id).node:0);
  QString text=ok?tr("%1 · %2 nodes · %3").arg(name_).arg(graph_.nodes.size()).arg(tr(run_state_name(s))):tr("Open a project to use Blueprint Studio");
  if(s==GraphRunState::Paused&&held)text+=tr(" before node %1").arg(held);
  state_->setText(text);
  const bool paused=s==GraphRunState::Paused;
  run_->setEnabled(ok);pause_->setEnabled(loaded_id_&&!paused&&s!=GraphRunState::Stopped&&s!=GraphRunState::Faulted&&(ticker_.isActive()||executor_.pending(graph_.id)));
  resume_->setEnabled(paused);step_node_->setEnabled(paused);step_graph_->setEnabled(paused);
  stop_->setEnabled(loaded_id_!=0&&s!=GraphRunState::Stopped);
  palette_->setEnabled(ok);
  undo_->setEnabled(ok&&history_.can_undo());redo_->setEnabled(ok&&history_.can_redo());
  find_->setEnabled(ok);refresh_find_count();
  // Trace and profiler from the shared Core debugger/profiler.
  static const char* kinds[]={"started","completed","FAILED","breakpoint","paused","resumed","stopped"};
  trace_->clear();
  const auto events=hooks_.debugger().events_for(graph_.id);
  const std::size_t from=events.size()>200?events.size()-200:0;
  for(std::size_t i=from;i<events.size();++i){
   const auto& e=events[i];
   trace_->addItem(QStringLiteral("#%1  node %2  %3").arg(e.sequence).arg(e.node_id).arg(QString::fromLatin1(kinds[std::min<unsigned>(unsigned(e.kind),6)])));
  }
  trace_->scrollToBottom();
  const auto profiles=hooks_.profiler().snapshot(graph_.id);
  profile_->setRowCount(int(profiles.size()));
  for(int r=0;r<int(profiles.size());++r){
   const auto& p=profiles[std::size_t(r)];
   const auto* n=blueprint::detail::find_node(graph_,p.node_id);
   const auto* i=n?info(n->type_id):nullptr;
   const QStringList cells={QStringLiteral("%1 %2").arg(p.node_id).arg(i?tr(i->name):QString()),QString::number(p.calls),QString::number(p.failures),
    QString::number(p.mean_ms,'f',4),QString::number(p.max_ms,'f',4)};
   for(int c=0;c<cells.size();++c)profile_->setItem(r,c,new QTableWidgetItem(cells[c]));
  }
  canvas_->set_heat(heat_map_->isChecked()?compute_node_heat(profiles):std::vector<NodeHeat>{});
  update_watch();
  update_run_stack();
  export_csv_->setEnabled(ok&&!profiles.empty());
 }
};

// Builds On Start -> Print(Add(Integer 2, Integer 3)), runs it, then checks
// breakpoints, stepping, a missing input, and save/reopen.
bool BlueprintWorkspace::self_test(QString& log)
{
 refresh();
 if(!loaded()){log+="Blueprint: no project\n";return false;}
 new_graph(QStringLiteral("SelfTest"));
 const NodeId start=canvas_->add_node(bp_types::OnStart,{0,0});
 const NodeId a=canvas_->add_node(bp_types::Integer,{0,120});
 const NodeId b=canvas_->add_node(bp_types::Integer,{0,220});
 const NodeId add=canvas_->add_node(bp_types::Add,{220,140});
 const NodeId print=canvas_->add_node(bp_types::Print,{440,20});
 layout_.values[a]=2;layout_.values[b]=3;
 const bool wired=canvas_->connect_pins(start,1,print,1)&&canvas_->connect_pins(a,1,add,1)&&
  canvas_->connect_pins(b,1,add,2)&&canvas_->connect_pins(add,3,print,3);
 // Undo and redo: the last wire, then a whole node with its wires.
 const auto wires_all=graph_.connections.size(),nodes_all=graph_.nodes.size();
 undo_->click();
 bool undo_ok=graph_.connections.size()==wires_all-1&&redo_->isEnabled();
 redo_->click();
 undo_ok=undo_ok&&graph_.connections.size()==wires_all&&!redo_->isEnabled();
 canvas_->remove_node(add);
 undo_ok=undo_ok&&graph_.nodes.size()==nodes_all-1&&graph_.connections.size()==wires_all-3;
 undo_->click();
 undo_ok=undo_ok&&graph_.nodes.size()==nodes_all&&graph_.connections.size()==wires_all&&layout_.positions.count(add)&&layout_.values[a]==2;
 // Copy and paste: the Integer 2 comes back as a new node with its value,
 // 32 units along; a second paste goes further; each paste is one undo step.
 canvas_->select(a);
 bool paste_ok=canvas_->copy_selected();
 const auto pasted=canvas_->paste();
 paste_ok=paste_ok&&pasted.size()==1&&pasted.front()!=a&&graph_.nodes.size()==nodes_all+1&&
  layout_.values[pasted.front()]==2&&layout_.positions[pasted.front()]==layout_.positions[a]+QPointF(32,32)&&
  canvas_->selected()==pasted.front();
 const auto again=canvas_->paste();
 paste_ok=paste_ok&&again.size()==1&&layout_.positions[again.front()]==layout_.positions[a]+QPointF(64,64);
 // Duplicate the Add node: no wires come along (its sources were not copied).
 canvas_->select(add);
 const auto dup=canvas_->duplicate_selected();
 paste_ok=paste_ok&&dup.size()==1&&graph_.nodes.size()==nodes_all+3&&graph_.connections.size()==wires_all;
 // Duplicate kept the clipboard: the next paste is the Integer again.
 const auto third=canvas_->paste();
 paste_ok=paste_ok&&third.size()==1&&layout_.values[third.front()]==2;
 undo_->click();undo_->click();undo_->click();undo_->click();
 paste_ok=paste_ok&&graph_.nodes.size()==nodes_all&&graph_.connections.size()==wires_all&&layout_.values[a]==2;
 // Find: typing selects and shows the best match, Enter and Shift+F3 step
 // through the matches (wrapping), a value or #id finds one node, and text
 // that matches nothing leaves the selection where it was.
 canvas_->resize(std::max(canvas_->width(),400),std::max(canvas_->height(),300));
 find_->setText(QStringLiteral("integer"));
 bool find_ok=canvas_->selected()==std::min(a,b)&&canvas_->node_visible(std::min(a,b))&&find_count_->text()==tr("%1 of %2").arg(1).arg(2);
 Q_EMIT find_->returnPressed();
 find_ok=find_ok&&canvas_->selected()==std::max(a,b)&&canvas_->node_visible(std::max(a,b))&&find_count_->text()==tr("%1 of %2").arg(2).arg(2);
 Q_EMIT find_->returnPressed();
 find_ok=find_ok&&canvas_->selected()==std::min(a,b);
 find_ok=find_ok&&find(false,false)==std::max(a,b);
 find_->setText(QStringLiteral("3"));                      // Integer b: value 3 (and id 3)
 find_ok=find_ok&&canvas_->selected()==b;
 find_->setText(QStringLiteral("#%1").arg(print));
 find_ok=find_ok&&canvas_->selected()==print&&canvas_->node_visible(print);
 find_->setText(QStringLiteral("no such node"));
 find_ok=find_ok&&canvas_->selected()==print&&find_count_->text()==tr("No match");
 find_->setText(QStringLiteral("math add"));
 find_ok=find_ok&&canvas_->selected()==add;
 find_->clear();
 find_ok=find_ok&&find_count_->text().isEmpty()&&canvas_->selected()==add;
 // Multi-select through the real mouse and keys: Shift+drag a box over the
 // two Integers, Ctrl+click Add, drag the three together (one undo step),
 // copy and paste the group with its two inner wires, delete the pasted
 // group (one undo step), Ctrl+A and Esc, and a click inside a group.
 const auto mouse=[&](QEvent::Type t,QPointF world,Qt::KeyboardModifiers mods){
  const QPointF at=canvas_->world_to_screen(world);
  QMouseEvent ev(t,at,canvas_->mapToGlobal(at),Qt::LeftButton,t==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,mods);
  QCoreApplication::sendEvent(canvas_,&ev);};
 const auto key=[&](int k,Qt::KeyboardModifiers mods){QKeyEvent ev(QEvent::KeyPress,k,mods);QCoreApplication::sendEvent(canvas_,&ev);};
 const auto centre_of=[&](NodeId id){return layout_.positions[id]+QPointF(88,30);};
 canvas_->select(0);
 mouse(QEvent::MouseButtonPress,{-20,100},Qt::ShiftModifier);
 mouse(QEvent::MouseMove,{100,300},Qt::ShiftModifier);
 mouse(QEvent::MouseButtonRelease,{100,300},Qt::ShiftModifier);
 bool multi_ok=canvas_->selection().ids()==std::vector<NodeId>{std::min(a,b),std::max(a,b)};
 mouse(QEvent::MouseButtonPress,centre_of(add),Qt::ControlModifier);
 mouse(QEvent::MouseButtonRelease,centre_of(add),Qt::ControlModifier);
 multi_ok=multi_ok&&canvas_->selection().size()==3&&canvas_->selected()==add;
 const QPointF pa=layout_.positions[a],pb=layout_.positions[b],padd=layout_.positions[add],pstart=layout_.positions[start];
 const QPointF grab=centre_of(a);
 mouse(QEvent::MouseButtonPress,grab,Qt::NoModifier);
 mouse(QEvent::MouseMove,grab+QPointF(40,10),Qt::NoModifier);
 mouse(QEvent::MouseButtonRelease,grab+QPointF(40,10),Qt::NoModifier);
 const QPointF moved=layout_.positions[a]-pa;
 multi_ok=multi_ok&&canvas_->selection().size()==3&&!moved.isNull()&&
  layout_.positions[b]-pb==moved&&layout_.positions[add]-padd==moved&&layout_.positions[start]==pstart;
 undo_->click();
 multi_ok=multi_ok&&layout_.positions[a]==pa&&layout_.positions[b]==pb&&layout_.positions[add]==padd;
 canvas_->select_nodes({a,b,add});
 multi_ok=multi_ok&&canvas_->copy_selected();
 const auto group=canvas_->paste();
 multi_ok=multi_ok&&group.size()==3&&graph_.nodes.size()==nodes_all+3&&graph_.connections.size()==wires_all+2&&
  canvas_->selection().size()==3&&canvas_->selection().contains(group.back());
 multi_ok=multi_ok&&canvas_->remove_selected()==3&&graph_.nodes.size()==nodes_all&&graph_.connections.size()==wires_all&&canvas_->selection().empty();
 undo_->click();
 multi_ok=multi_ok&&graph_.nodes.size()==nodes_all+3&&graph_.connections.size()==wires_all+2;
 redo_->click();
 multi_ok=multi_ok&&graph_.nodes.size()==nodes_all&&graph_.connections.size()==wires_all;
 key(Qt::Key_A,Qt::ControlModifier);
 multi_ok=multi_ok&&canvas_->selection().size()==graph_.nodes.size();
 mouse(QEvent::MouseButtonPress,centre_of(print),Qt::NoModifier);
 mouse(QEvent::MouseButtonRelease,centre_of(print),Qt::NoModifier);
 multi_ok=multi_ok&&canvas_->selection().ids()==std::vector<NodeId>{print}&&layout_.positions[print]==QPointF(440,20);
 key(Qt::Key_A,Qt::ControlModifier);key(Qt::Key_Escape,Qt::NoModifier);
 multi_ok=multi_ok&&canvas_->selection().empty()&&canvas_->selected()==0;
 canvas_->fit();
 output_->clear();
 const bool ran=run()&&output_->toPlainText().contains(QStringLiteral("\n5"));
 // Watch: Add's sum and the Integer 2 show after the run; Print has no data
 // outputs to watch; the canvas marks watched nodes.
 bool watch_ok=toggle_watch(add)&&toggle_watch(a)&&!toggle_watch(print)&&watch_.size()==2&&
  canvas_->watched()==std::set<NodeId>{a,add}&&watch_table_->rowCount()==2;
 watch_ok=watch_ok&&watch_.get(add,3)&&watch_.get(add,3)->value==Value(std::int64_t(5))&&
  watch_.get(a,1)&&watch_.get(a,1)->value==Value(std::int64_t(2));
 for(int r=0;r<watch_table_->rowCount();++r)
  if(watch_.entries()[std::size_t(r)].node==add)watch_ok=watch_ok&&watch_table_->item(r,2)&&watch_table_->item(r,2)->text()==QStringLiteral("5");
 // Breakpoint on Print: holds before it; Step node prints.
 layout_.breakpoints.insert(print);
 output_->clear();
 const bool started=run();
 const bool held=started&&executor_.state(graph_.id)==GraphRunState::Paused&&executor_.paused_at(graph_.id)==print&&
  !output_->toPlainText().contains(QStringLiteral("\n5"));
 // Held before Print: the run started afresh, so Add (read by Print) has
 // not been evaluated yet.
 watch_ok=watch_ok&&watch_.get(add,3)&&!watch_.get(add,3)->has_value;
 // Run stack: held before Print (queued by On Start's output), On Start ran.
 const auto row_text=[this](int r){return run_stack_->item(r)?run_stack_->item(r)->text():QString();};
 const QString print_name=QString::fromStdString(run_node_label(print,[this](NodeId id){const auto* n=blueprint::detail::find_node(graph_,id);const auto* i=n?info(n->type_id):nullptr;return i?tr(i->name).toStdString():std::string();}));
 bool stack_ok=run_stack_->count()==2&&row_text(0).startsWith(QStringLiteral("Held before %1 ").arg(print_name))&&
  row_text(0).contains(QStringLiteral("after #%1 ").arg(start))&&row_text(1).startsWith(QStringLiteral("Ran #%1").arg(start))&&
  run_stack_nodes_==std::vector<NodeId>{print,start};
 step_node_->click();
 // The tick finished: nothing is under way, one placeholder row.
 stack_ok=stack_ok&&run_stack_->count()==1&&run_stack_nodes_==std::vector<NodeId>{0}&&!(run_stack_->item(0)->flags()&Qt::ItemIsEnabled);
 const bool stepped=output_->toPlainText().contains(QStringLiteral("\n5"));
 watch_ok=watch_ok&&watch_.get(add,3)->has_value&&watch_.get(add,3)->value==Value(std::int64_t(5));
 // Stop watching Add from the node menu path; Clear empties the tab.
 watch_ok=watch_ok&&!toggle_watch(add)&&watch_.size()==1&&canvas_->watched()==std::set<NodeId>{a};
 watch_clear_->click();
 watch_ok=watch_ok&&watch_.empty()&&watch_table_->rowCount()==0&&canvas_->watched().empty();
 layout_.breakpoints.clear();
 NodeProfile p;
 const bool profiled=hooks_.profiler().find(graph_.id,add,p)&&p.calls>=2&&!hooks_.debugger().events_for(graph_.id).empty()&&trace_->count()>0;
 // Heat map on the canvas and CSV export of the same numbers.
 update_state();
 const auto& heat=canvas_->heat();
 bool hot_one=false;for(const auto& [id,h]:heat)hot_one=hot_one||h==1.0f;
 const bool heat_ok=heat.count(add)&&heat.count(print)&&hot_one;
 heat_map_->setChecked(false);
 const bool heat_off=canvas_->heat().empty();
 heat_map_->setChecked(true);
 const QString csv_path=QDir(doc_->folder()).filePath(QStringLiteral("blueprint_selftest_profile.csv"));
 bool csv_ok=export_profile(csv_path);
 if(csv_ok){QFile f(csv_path);csv_ok=f.open(QIODevice::ReadOnly);
  const QString text=csv_ok?QString::fromUtf8(f.readAll()):QString();f.close();
  csv_ok=csv_ok&&text.startsWith(QStringLiteral("graph_id,node_id,calls"))&&text.contains(QStringLiteral("\n%1,%2,").arg(graph_.id).arg(add));}
 QFile::remove(csv_path);
 // A required input left unconnected is refused with a clear message.
 auto saved=graph_.connections;
 graph_.connections.erase(std::remove_if(graph_.connections.begin(),graph_.connections.end(),[&](const GraphConnection& c){return c.to.node_id==add&&c.to.pin_id==2;}),graph_.connections.end());
 output_->clear();
 const bool refused=!run()&&output_->toPlainText().contains(QStringLiteral("required input"));
 graph_.connections=saved;
 // Save and reopen: graph and layout round-trip through the project folder.
 const bool saved_ok=save();
 const auto nodes=graph_.nodes.size(),wires=graph_.connections.size();
 graph_={};layout_={};name_.clear();
 const bool reopened=open_graph(QStringLiteral("SelfTest"))&&graph_.nodes.size()==nodes&&graph_.connections.size()==wires&&
  layout_.values[a]==2&&layout_.values[b]==3&&QFile::exists(graph_path(QStringLiteral("SelfTest")));
 canvas_->fit();
 const bool drawn=!canvas_->grab().isNull();
 log+=QStringLiteral("Blueprint: wire %1, run prints 5 %2, breakpoint holds %3, step node %4, trace/profiler %5, missing input refused %6, save/reopen %7, heat map %8, profiler CSV %9, undo/redo %10, copy/paste %11, find %12, multi-select %13, watch %14, run stack %15\n")
  .arg(wired?"ok":"FAILED",ran?"ok":"FAILED",held?"ok":"FAILED",stepped?"ok":"FAILED",profiled?"ok":"FAILED",refused?"ok":"FAILED",(saved_ok&&reopened)?"ok":"FAILED",
   (heat_ok&&heat_off)?"ok":"FAILED",csv_ok?"ok":"FAILED").arg(undo_ok?"ok":"FAILED",paste_ok?"ok":"FAILED",find_ok?"ok":"FAILED",multi_ok?"ok":"FAILED",watch_ok?"ok":"FAILED",stack_ok?"ok":"FAILED");
 return wired&&stack_ok&&watch_ok&&undo_ok&&paste_ok&&find_ok&&multi_ok&&ran&&held&&stepped&&profiled&&refused&&saved_ok&&reopened&&drawn&&heat_ok&&heat_off&&csv_ok;
}

Workspace* create_blueprint_workspace(EditorDocument* doc,QWidget* parent){return new BlueprintWorkspace(doc,parent);}

}
