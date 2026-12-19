#include "native_build.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace mtb::editor {
namespace {
#ifdef _WIN32
const QString built_name=QStringLiteral("graph.dll");
#else
const QString built_name=QStringLiteral("graph.so");
#endif
bool write(const QString& file,const QByteArray& bytes){QFile f(file);return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();}
}

QString NativeBuilder::tools(){
#ifdef _WIN32
 static const QString found=[]{
  const QString vswhere=qEnvironmentVariable("ProgramFiles(x86)")+QStringLiteral("/Microsoft Visual Studio/Installer/vswhere.exe");
  if(!QFileInfo::exists(vswhere))return QString();
  QProcess p;
  p.start(vswhere,{"-latest","-products","*","-requires","Microsoft.VisualStudio.Component.VC.Tools.x86.x64","-property","installationPath","-utf8"});
  if(!p.waitForFinished(15000))return QString();
  const QString bat=QString::fromUtf8(p.readAllStandardOutput()).section('\n',0,0).trimmed()+QStringLiteral("/VC/Auxiliary/Build/vcvars64.bat");
  return QFileInfo(bat).isFile()?QDir::toNativeSeparators(bat):QString();
 }();
 return found;
#else
 return QStandardPaths::findExecutable(QStringLiteral("g++"));
#endif
}

NativeBuilder::NativeBuilder(QObject* parent):QObject(parent){
 process_.setProcessChannelMode(QProcess::MergedChannels);
 limit_.setSingleShot(true);limit_.setInterval(180000);
 connect(&limit_,&QTimer::timeout,this,[this]{if(busy_){process_.kill();finish(tr("the compiler took longer than three minutes"));}});
 connect(&process_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){if(e==QProcess::FailedToStart)finish(tr("the compiler could not be started"));});
 connect(&process_,&QProcess::finished,this,[this](int code,QProcess::ExitStatus status){
  if(!busy_)return;
  if(status!=QProcess::NormalExit||code!=0)return finish(tr("the compiler reported an error"));
  // Into place under another name first, so a half-copied file is never found.
  const QString built=work_->filePath(built_name),part=library_+QStringLiteral(".part");
  QFile::remove(part);
  if(!QFileInfo::exists(built)||!QFile::copy(built,part))return finish(tr("the compiled file could not be copied into the project"));
  if(QFileInfo::exists(library_)&&!QFile::remove(library_)){QFile::remove(part);return finish(tr("the previous compiled file is in use; close the play window and build again"));}
  finish(QFile::rename(part,library_)?QString():tr("the compiled file could not be saved"));
 });
}
NativeBuilder::~NativeBuilder(){done_=nullptr;busy_=false;process_.disconnect(this);if(process_.state()!=QProcess::NotRunning){process_.kill();process_.waitForFinished(3000);}}

void NativeBuilder::build(const QByteArray& source,const QByteArray& header,const QString& library,Done done){
 if(busy_){done(tr("a build is already running"),{});return;}
 busy_=true;done_=std::move(done);library_=library;
 const QString tool=tools();
 if(tool.isEmpty())return finish(tr("no Visual Studio C++ tools were found on this PC"));
 work_=std::make_unique<QTemporaryDir>();
 if(!work_->isValid()||!write(work_->filePath("graph.cpp"),source)||!write(work_->filePath("blueprint_native.hpp"),header))return finish(tr("the temporary build folder could not be written"));
 process_.setWorkingDirectory(work_->path());
#ifdef _WIN32
 // /MT: the library needs nothing but Windows. /Brepro: the same graph gives
 // the same file, so building again does not ask for permission again.
 const QByteArray script="@echo off\r\ncall \""+tool.toLocal8Bit()+"\" >nul\r\nif errorlevel 1 exit /b 1\r\n"
  "cl /nologo /std:c++20 /O2 /EHsc /W4 /permissive- /utf-8 /MT /LD /Brepro /DMTB_BLUEPRINT_LIBRARY graph.cpp /Fe:graph.dll /link /Brepro\r\nexit /b %errorlevel%\r\n";
 if(!write(work_->filePath("build.bat"),script))return finish(tr("the temporary build folder could not be written"));
 const QString shell=qEnvironmentVariable("SystemRoot",QStringLiteral("C:/Windows"))+QStringLiteral("/System32/cmd.exe");
 process_.start(QDir::toNativeSeparators(shell),{"/d","/c","build.bat"});
#else
 process_.start(tool,{"-std=c++20","-O2","-shared","-fPIC","-DMTB_BLUEPRINT_LIBRARY","graph.cpp","-o",built_name});
#endif
 limit_.start();
}

void NativeBuilder::finish(const QString& error){
 if(!busy_)return;
 limit_.stop();busy_=false;
 const QString output=process_.state()==QProcess::NotRunning?QString::fromLocal8Bit(process_.readAll()):QString();
 const auto done=std::move(done_);done_=nullptr;
 if(done)done(error,output);
}
}
