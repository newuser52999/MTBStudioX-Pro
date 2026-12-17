#pragma once
// Compiles a graph's generated C++ into a library with the Visual Studio C++
// tools already on this PC (g++ on Linux, for the self-test). Runs only when
// the user presses Build. Work happens in a temporary folder with fixed file
// names, so no project or graph name ever reaches a command line.
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTemporaryDir>
#include <QTimer>
#include <functional>
#include <memory>

namespace mtb::editor {
class NativeBuilder : public QObject {
 Q_OBJECT
public:
 // Called once: an empty error means `library` now exists.
 using Done=std::function<void(const QString& error,const QString& compiler_output)>;
 explicit NativeBuilder(QObject* parent=nullptr);
 ~NativeBuilder()override;
 // Where the C++ tools are, or empty when this PC has none.
 static QString tools();
 bool busy()const{return busy_;}
 // Builds `source` and puts the result at `library`.
 void build(const QByteArray& source,const QByteArray& header,const QString& library,Done done);
private:
 void finish(const QString& error);
 QProcess process_;QTimer limit_;std::unique_ptr<QTemporaryDir> work_;QString library_;Done done_;bool busy_=false;
};
}
