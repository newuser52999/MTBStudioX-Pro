#pragma once
// System information panel: what this PC actually has (Core system_info),
// detected once off the UI thread, then live RAM/VRAM/editor-CPU readings
// every 2 s while visible. Only detected capabilities are shown as
// available; an NPU appears only when Windows reports one.
#include "../Core/system_info.hpp"
#include <QTimer>
#include <QWidget>
#include <memory>

class QLabel;class QProgressBar;class QVBoxLayout;

namespace mtb { class CpuMonitor; }

namespace mtb::editor {
class SystemPanel : public QWidget {
 Q_OBJECT
public:
 explicit SystemPanel(QWidget* parent=nullptr);
 ~SystemPanel()override;
 void start_detection();
 bool ready()const{return ready_;}
 const system::SystemInfo& info()const{return info_;}
 QString summary()const;              // one line for the header / reports
 QString backends_text()const;
Q_SIGNALS:
 void detected();
protected:
 void showEvent(QShowEvent*)override;
 void hideEvent(QHideEvent*)override;
private:
 void build();
 void refresh_live();
 QVBoxLayout* layout_=nullptr;
 QLabel* status_=nullptr;
 QProgressBar* ram_=nullptr;
 QLabel* cpu_use_=nullptr;
 std::vector<QProgressBar*> vram_;
 system::SystemInfo info_;
 bool ready_=false,started_=false;
 QTimer timer_;
 std::unique_ptr<CpuMonitor> cpu_;
};
}
