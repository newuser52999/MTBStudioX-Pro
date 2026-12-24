#include "hunyuan.hpp"
#include "editor_views.hpp"
#include "glb_mesh.hpp"
#include "../../../integrations/GeometryProviderRegistry/asset_staging.hpp"
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

namespace mtb::editor {
bool preview_hunyuan(QWidget* parent,const QString& directory){
 using namespace mtb::geometry;
 const QString title=QObject::tr("Hunyuan3D-2mv");
 const auto fail=[&](const QString& text){QMessageBox::warning(parent,title,text);return false;};
 const QString python=qEnvironmentVariable("MTB_HUNYUAN_PYTHON");
 const QString model=qEnvironmentVariable("MTB_HUNYUAN_MODEL");
 if(!QFileInfo(python).isAbsolute()||!QFileInfo(python).isExecutable()||
    !QFileInfo(model).isAbsolute()||!QFileInfo(model+"/config.yaml").isFile()||
    !QFileInfo(model+"/model.fp16.safetensors").isFile())
  return fail(QObject::tr("Optional local provider. Set MTB_HUNYUAN_PYTHON to your CUDA Python executable "
   "and MTB_HUNYUAN_MODEL to the hunyuan3d-dit-v2-mv folder, then restart. "
   "See integrations/Hunyuan3D2/README.md in the project repository."));
 QDialog picker(parent);
 picker.setWindowTitle(title);
 QFormLayout form(&picker);
 form.addRow(new QLabel(QObject::tr("Choose a front PNG and at least one other view. Use transparent backgrounds.")));
 const QStringList views={"front","left","back","right"};
 QList<QLineEdit*> paths;
 for(const auto& view:views){
  auto* field=new QLineEdit;
  field->setReadOnly(true);
  auto* browse=new QPushButton(view);
  QObject::connect(browse,&QPushButton::clicked,&picker,[&,field,view]{
   const auto file=QFileDialog::getOpenFileName(&picker,view,{},QObject::tr("PNG image (*.png)"));
   if(!file.isEmpty())field->setText(file);
  });
  paths.append(field);
  form.addRow(browse,field);
 }
 auto* terms=new QLabel(QObject::tr("<a style='color:#91e4ff' href='https://huggingface.co/tencent/Hunyuan3D-2mv/blob/main/LICENSE'>Tencent license</a> excludes the EU, UK and South Korea."));
 terms->setProperty("role","LocalTerms");
 terms->setOpenExternalLinks(true);
 form.addRow(terms);
 auto* approved=new QCheckBox(QObject::tr("I accept the license and confirm eligible, noncommercial local use."));
 form.addRow(approved);
 auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
 auto* run=buttons->button(QDialogButtonBox::Ok);
 run->setText(QObject::tr("Generate locally"));
 auto update=[&]{
  int count=0;
  for(auto* path:paths)if(!path->text().isEmpty())++count;
  run->setEnabled(approved->isChecked()&&!paths.first()->text().isEmpty()&&count>=2);
 };
 for(auto* path:paths)QObject::connect(path,&QLineEdit::textChanged,&picker,update);
 QObject::connect(approved,&QCheckBox::toggled,&picker,update);
 QObject::connect(buttons,&QDialogButtonBox::accepted,&picker,&QDialog::accept);
 QObject::connect(buttons,&QDialogButtonBox::rejected,&picker,&QDialog::reject);
 form.addRow(buttons);
 update();
 if(picker.exec()!=QDialog::Accepted||!run->isEnabled())return false;

 const QDir dir(directory);
 const QString script=dir.filePath("worker.py"),output=dir.filePath("Hunyuan3D-2mv.glb");
 if(!QFile::copy(":/editor/hunyuan_worker.py",script))return fail(QObject::tr("Could not stage local worker."));
 QStringList args={"-I","-X","utf8",script,"--approved-noncommercial","--model",model,"--output",output};
 for(int i=0;i<views.size();++i)if(!paths[i]->text().isEmpty())args<<"--"+views[i]<<paths[i]->text();
 QProgressDialog progress(QObject::tr("Checking weights and generating geometry on the local GPU..."),
                          QObject::tr("Cancel"),0,0,parent);
 progress.setWindowTitle(title);
 progress.setMinimumDuration(0);
 QProcess process;
 process.setWorkingDirectory(directory);
 process.setStandardOutputFile(QProcess::nullDevice());
 QByteArray errors;
 QObject::connect(&process,&QProcess::readyReadStandardError,&progress,[&]{
  errors=(errors+process.readAllStandardError()).right(2048);
 });
 QObject::connect(&process,&QProcess::finished,&progress,&QDialog::accept);
 QObject::connect(&process,&QProcess::errorOccurred,&progress,[&](QProcess::ProcessError error){
  if(error==QProcess::FailedToStart)progress.reject();
 });
 QTimer timeout;
 timeout.setSingleShot(true);
 QObject::connect(&timeout,&QTimer::timeout,&progress,&QDialog::reject);
 timeout.start(30*60*1000);
 QTimer::singleShot(0,&progress,[&]{process.start(python,args);});
 const int result=progress.exec();
 if(process.state()!=QProcess::NotRunning){process.kill();process.waitForFinished();}
 if(!timeout.isActive())return fail(QObject::tr("Generation timed out."));
 if(process.error()==QProcess::FailedToStart)return fail(process.errorString());
 if(result!=QDialog::Accepted)return false;
 if(process.exitStatus()!=QProcess::NormalExit||process.exitCode()!=0)
  return fail(QObject::tr("Local generation failed. Check CUDA and model setup.\n%1").arg(QString::fromUtf8(errors)));
 QFile file(output);
 if(!file.open(QIODevice::ReadOnly)||file.size()<=0||file.size()>128*1024*1024)
  return fail(QObject::tr("Missing or oversized generated GLB."));
 const auto bytes=file.readAll();
 file.close();
 auto adapters=catalogue();
 for(auto& a:adapters)if(a.id==Provider::Hunyuan3D2mv)a.installed=a.ready=true;
 const Request request{Provider::Hunyuan3D2mv,Task::ImageToMesh,true,false,approved->isChecked(),true};
 const Job job{request,Studio::Character,paths.first()->text().toStdString()};
 const auto staged=stage_glb(adapters,job,{bytes.begin(),bytes.end()});
 GlbMesh mesh;
 QString error;
 if(staged.status!=StageStatus::AwaitingPreview||!read_glb_mesh(bytes,mesh,&error)||mesh.empty())
  return fail(QObject::tr("Invalid generated geometry. %1").arg(error));
 QDialog preview(parent);
 preview.setWindowTitle(title);
 QVBoxLayout layout(&preview);
 auto* view=new ModelView;
 view->set_mesh(&mesh,title);
 layout.addWidget(view);
 auto* confirm=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
 confirm->button(QDialogButtonBox::Ok)->setText(QObject::tr("Import model"));
 QObject::connect(confirm,&QDialogButtonBox::accepted,&preview,&QDialog::accept);
 QObject::connect(confirm,&QDialogButtonBox::rejected,&preview,&QDialog::reject);
 layout.addWidget(confirm);
 return preview.exec()==QDialog::Accepted;
}
}
