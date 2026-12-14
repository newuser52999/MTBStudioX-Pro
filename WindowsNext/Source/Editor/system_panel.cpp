#include "system_panel.hpp"
#include <algorithm>
#ifdef _WIN32
#include "../Core/cpu_monitor.hpp"
#endif
#include <QCoreApplication>
#include <QLabel>
#include <QPointer>
#include <QProgressBar>
#include <QThreadPool>
#include <QVBoxLayout>

#ifndef _WIN32
namespace mtb { class CpuMonitor { public: double sample(){return -1;} }; }
#endif

namespace mtb::editor {
using namespace mtb::system;
namespace {
QString bytes(std::uint64_t b){return QString::fromStdString(format_bytes(b));}
QLabel* line(const QString& html,const char* name=nullptr){
 auto* l=new QLabel(html);l->setWordWrap(true);l->setTextFormat(Qt::RichText);
 if(name)l->setObjectName(name);
 return l;
}
QProgressBar* bar(){
 auto* b=new QProgressBar;b->setObjectName("UsageBar");b->setTextVisible(true);b->setRange(0,1000);b->setFixedHeight(16);
 return b;
}
void set_bar(QProgressBar* b,std::uint64_t used,std::uint64_t total,const QString& what){
 if(!total){b->setValue(0);b->setFormat(QObject::tr("%1: not reported").arg(what));return;}
 b->setValue(int(std::min<std::uint64_t>(1000,used*1000/total)));
 b->setFormat(QObject::tr("%1: %2 of %3").arg(what,bytes(used),bytes(total)));
}
QString yes_no(bool v){return v?QStringLiteral("<span style='color:#4ade80'>✓</span>"):QStringLiteral("<span style='color:#6b7280'>✗</span>");}
}

SystemPanel::SystemPanel(QWidget* parent):QWidget(parent),cpu_(std::make_unique<CpuMonitor>()){
 setObjectName("SystemPanel");
 layout_=new QVBoxLayout(this);layout_->setContentsMargins(8,6,8,6);layout_->setSpacing(4);
 status_=line(tr("Detecting hardware…"),"Muted");
 layout_->addWidget(status_);
 layout_->addStretch();
 timer_.setInterval(2000);
 connect(&timer_,&QTimer::timeout,this,&SystemPanel::refresh_live);
}
SystemPanel::~SystemPanel()=default;

void SystemPanel::start_detection(){
 if(started_)return;
 started_=true;
 QPointer<SystemPanel> self(this);
 // Creating a D3D12 device per adapter takes time: never on the UI thread.
 QThreadPool::globalInstance()->start([self]{
  auto result=std::make_shared<SystemInfo>(detect_system());
  QMetaObject::invokeMethod(qApp,[self,result]{
   if(!self)return;
   self->info_=*result;self->ready_=true;
   self->build();
   Q_EMIT self->detected();
  },Qt::QueuedConnection);
 });
}

QString SystemPanel::summary()const{
 if(!ready_)return {};
 QStringList parts;
 parts<<(info_.cpu_name.empty()?tr("CPU"):QString::fromStdString(info_.cpu_name));
 const auto gpu=std::find_if(info_.gpus.begin(),info_.gpus.end(),[](const auto& g){return !g.software;});
 parts<<(gpu!=info_.gpus.end()?QString::fromStdString(gpu->name):tr("No hardware GPU"));
 parts<<tr("NPU: %1").arg(QString::fromLatin1(detection_name(info_.npu)));
 return parts.join(QStringLiteral(" • "));
}

QString SystemPanel::backends_text()const{
 const auto c=to_capabilities(info_);
 return tr("CPU %1   DX12 %2   NPU %3").arg(yes_no(c.cpu),yes_no(c.dx12),yes_no(c.npu));
}

void SystemPanel::build(){
 // Clear the "Detecting" view.
 while(auto* item=layout_->takeAt(0)){if(auto* w=item->widget()){w->hide();w->deleteLater();}delete item;}
 vram_.clear();
 const auto& i=info_;
 auto* title=line(tr("<b>Processor</b>"),"SectionLabel");layout_->addWidget(title);
 layout_->addWidget(line(QStringLiteral("%1<br><span style='color:#9aa3d0'>%2 cores / %3 threads • AVX2 %4 • AVX-512 %5</span>")
  .arg(i.cpu_name.empty()?tr("Unknown CPU"):QString::fromStdString(i.cpu_name).toHtmlEscaped())
  .arg(i.physical_cores?QString::number(i.physical_cores):tr("?")).arg(i.logical_cores)
  .arg(yes_no(i.avx2),yes_no(i.avx512))));
 cpu_use_=line(QString(),"Muted");layout_->addWidget(cpu_use_);
 layout_->addWidget(line(tr("<b>Memory</b>"),"SectionLabel"));
 ram_=bar();layout_->addWidget(ram_);
 layout_->addWidget(line(tr("<b>Graphics</b>"),"SectionLabel"));
 if(i.gpus.empty())layout_->addWidget(line(tr("No graphics adapters reported."),"Muted"));
 for(const auto& g:i.gpus){
  QString details=QStringLiteral("%1 • VRAM %2").arg(QString::fromLatin1(vendor_name(g.vendor_id)),bytes(g.dedicated_vram));
  details+=g.dx12?tr(" • DX12 FL %1").arg(QString::fromStdString(g.feature_level)):tr(" • no DX12");
  if(!g.driver_version.empty())details+=tr(" • driver %1").arg(QString::fromStdString(g.driver_version));
  layout_->addWidget(line(QStringLiteral("%1%2<br><span style='color:#9aa3d0'>%3</span>")
   .arg(QString::fromStdString(g.name).toHtmlEscaped(),g.software?tr(" <span style='color:#6b7280'>(software)</span>"):QString(),details)));
  auto* b=bar();layout_->addWidget(b);vram_.push_back(b);
 }
 layout_->addWidget(line(tr("<b>AI accelerator (NPU)</b>"),"SectionLabel"));
 if(i.npu==Detection::Detected){
  for(const auto& n:i.npus)layout_->addWidget(line(QStringLiteral("<span style='color:#4ade80'>✓ %1</span>%2")
   .arg(QString::fromStdString(n.name).toHtmlEscaped(),n.dedicated_memory?tr(" • %1").arg(bytes(n.dedicated_memory)):QString())));
 }else{
  const QString colour=i.npu==Detection::NotDetected?QStringLiteral("#9aa3d0"):QStringLiteral("#fbbf24");
  layout_->addWidget(line(QStringLiteral("<span style='color:%1'>%2</span><br><span style='color:#9aa3d0'>%3</span>")
   .arg(colour,QString::fromLatin1(detection_name(i.npu)),QString::fromStdString(i.npu_note).toHtmlEscaped())));
 }
 layout_->addWidget(line(tr("<b>Available compute</b>"),"SectionLabel"));
 layout_->addWidget(line(backends_text()));
 layout_->addStretch();
 refresh_live();
 if(isVisible())timer_.start();
}

void SystemPanel::refresh_live(){
 if(!ready_)return;
 refresh_usage(info_);
 set_bar(ram_,info_.total_ram-std::min(info_.total_ram,info_.available_ram),info_.total_ram,tr("RAM in use"));
 for(std::size_t k=0;k<vram_.size()&&k<info_.gpus.size();++k){
  const auto& g=info_.gpus[k];
  if(g.vram_live)set_bar(vram_[k],g.vram_usage,g.vram_budget,tr("VRAM in use"));
  else{vram_[k]->setValue(0);vram_[k]->setFormat(tr("VRAM use not reported"));}
 }
 const double cpu=cpu_->sample();
 cpu_use_->setText(cpu>=0?tr("Editor CPU use: %1%").arg(cpu,0,'f',1):QString());
}

void SystemPanel::showEvent(QShowEvent* e){QWidget::showEvent(e);start_detection();if(ready_){refresh_live();timer_.start();}}
void SystemPanel::hideEvent(QHideEvent* e){timer_.stop();QWidget::hideEvent(e);}
}
