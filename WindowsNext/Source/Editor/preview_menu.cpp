#include "preview_menu.hpp"
#include <QAction>
#include <QMainWindow>
#include <QMenuBar>
#include <QMenu>
#include <QMessageBox>
#include <QTimer>
#include <QTemporaryDir>
#include "../AppShell/preview_host.hpp"
#include "../Core/windows_gamepad.hpp"

namespace mtb::editor {
void install_preview_menu(QMainWindow* owner){
    auto* menu=owner->menuBar()->addMenu(QStringLiteral("AI &previews"));
    menu->setObjectName(QStringLiteral("AiPreviews"));
    auto* timer=new QTimer(menu);
    timer->setTimerType(Qt::PreciseTimer);
    auto host=std::make_shared<showcase::Host>();
    auto pads=std::make_shared<input::XInputDevices>();
    QObject::connect(timer,&QTimer::timeout,menu,[timer,host,pads]{
        if(!host->update(pads->read(0)))timer->stop();
    });
    for(auto entry:showcase::scenes){
        auto* action=menu->addAction(QString::fromWCharArray(entry.title));
        QObject::connect(action,&QAction::triggered,menu,[owner,host,timer,entry]{
            if(host->open(reinterpret_cast<HWND>(owner->winId()),entry.scene,showcase::settings_path()))
                timer->start(8);
            else
                QMessageBox::warning(owner,QStringLiteral("AI previews"),QStringLiteral("Could not open this preview."));
        });
    }
}

bool check_preview_menu(QMainWindow* owner){
    auto* menu=owner->findChild<QMenu*>(QStringLiteral("AiPreviews"));
    if(!menu||menu->actions().size()!=static_cast<qsizetype>(showcase::scenes.size()))return false;
    // Use a real HWND even when the packaged editor runs with Qt's offscreen plugin.
    QTemporaryDir temp;
    if(!temp.isValid())return false;
    HWND parent=CreateWindowW(L"STATIC",L"Test",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!parent)return false;
    showcase::Host host;
    const auto settings=std::filesystem::path(temp.path().toStdWString())/L"settings.txt";
    bool ok=true;
    int index=0;
    for(auto entry:showcase::scenes){
        if(menu->actions().at(index++)->text()!=QString::fromWCharArray(entry.title)
           ||!host.open(parent,entry.scene,settings)||!host.update({})){
            ok=false;
            break;
        }
    }
    host.close();
    DestroyWindow(parent);
    return ok;
}
}
