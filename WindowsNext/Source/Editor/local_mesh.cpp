#include "local_mesh.hpp"
#include <QComboBox>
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
bool preview_local_mesh(QWidget* parent,const QString& output,LocalMesh provider,QByteArray& approvedBytes){
 approvedBytes.clear();
 using namespace mtb::geometry;
 const bool trellis=provider==LocalMesh::Trellis;
 const QString title=trellis?"Trellis2-GGUF":"Hunyuan3D-2mv";
 const auto fail=[&](const QString& text){QMessageBox::warning(parent,title,text);return false;};
 const QString python=qEnvironmentVariable(trellis?"MTB_TRELLIS_PYTHON":"MTB_HUNYUAN_PYTHON");
 const QString model=qEnvironmentVariable(trellis?"MTB_TRELLIS_COMFYUI":"MTB_HUNYUAN_MODEL");
 const bool installed=trellis
  ? QFileInfo(model+"/folder_paths.py").isFile()&&QFileInfo(model+"/models/Trellis2/pipeline.json").isFile()
  : QFileInfo(model+"/config.yaml").isFile()&&QFileInfo(model+"/model.fp16.safetensors").isFile();
 if(!QFileInfo(python).isAbsolute()||!QFileInfo(python).isFile()||!QFileInfo(python).isExecutable()||
    !QFileInfo(model).isAbsolute()||!installed)
  return fail(trellis
   ?QObject::tr("Set MTB_TRELLIS_PYTHON to your CUDA Python executable and MTB_TRELLIS_COMFYUI "
                "to the ComfyUI folder, then restart. See integrations/Trellis2GGUF/README.md.")
   :QObject::tr("Set MTB_HUNYUAN_PYTHON to your CUDA Python executable and MTB_HUNYUAN_MODEL "
                "to the hunyuan3d-dit-v2-mv folder, then restart. See integrations/Hunyuan3D2/README.md."));
 QDialog picker(parent);
 picker.setWindowTitle(title);
 QFormLayout form(&picker);
 form.addRow(new QLabel(trellis?QObject::tr("Choose one transparent PNG with the subject cut out."):QObject::tr("Choose a front PNG and at least one other view. Use transparent backgrounds.")));
 const QStringList views=trellis?QStringList{"front"}:QStringList{"front","left","back","right"};
 QComboBox quant;
 if(trellis){
  quant.addItems({"Q4_K_M","Q5_K_M","Q6_K","Q8_0"});
  form.addRow(QObject::tr("GGUF precision"),&quant);
 }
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
 auto* terms=new QLabel(trellis
  ?QObject::tr("<a style='color:#91e4ff' href='https://huggingface.co/Aero-Ex/Trellis2-GGUF'>TRELLIS.2 (MIT)</a> and "
               "<a style='color:#91e4ff' href='https://huggingface.co/facebook/dinov3-vitl16-pretrain-lvd1689m/blob/main/LICENSE.md'>Meta DINOv3 terms</a>")
  :QObject::tr("<a style='color:#91e4ff' href='https://huggingface.co/tencent/Hunyuan3D-2mv/blob/main/LICENSE'>Tencent license</a> excludes the EU, UK and South Korea."));
 terms->setProperty("role","LocalTerms");
 terms->setOpenExternalLinks(true);
 form.addRow(terms);
 auto* approved=new QCheckBox(trellis?QObject::tr("I confirm my use complies with both licenses."):QObject::tr("I accept the license and confirm eligible, noncommercial local use."));
 form.addRow(approved);
 auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
 auto* run=buttons->button(QDialogButtonBox::Ok);
 run->setText(QObject::tr("Generate locally"));
 auto update=[&]{
  int count=0;
  for(auto* path:paths)if(!path->text().isEmpty())++count;
  run->setEnabled(approved->isChecked()&&!paths.first()->text().isEmpty()&&count>=(trellis?1:2));
 };
 for(auto* path:paths)QObject::connect(path,&QLineEdit::textChanged,&picker,update);
 QObject::connect(approved,&QCheckBox::toggled,&picker,update);
 QObject::connect(buttons,&QDialogButtonBox::accepted,&picker,&QDialog::accept);
 QObject::connect(buttons,&QDialogButtonBox::rejected,&picker,&QDialog::reject);
 form.addRow(buttons);
 update();
 if(picker.exec()!=QDialog::Accepted||!run->isEnabled())return false;

 const QString script=QFileInfo(output).dir().filePath("worker.py");
 if(!QFile::copy(trellis?":/editor/trellis_worker.py":":/editor/hunyuan_worker.py",script))return fail(QObject::tr("Could not stage local worker."));
 QStringList args={"-I","-X","utf8",script,"--model",model,"--output",output};
 if(trellis)args<<"--approved"<<"--quant"<<quant.currentText();
 else args<<"--approved-noncommercial";
 for(int i=0;i<views.size();++i)if(!paths[i]->text().isEmpty())args<<"--"+views[i]<<paths[i]->text();
 QProgressDialog progress(QObject::tr("Checking weights and generating geometry on the local GPU..."),
                          QObject::tr("Cancel"),0,0,parent);
 progress.setWindowTitle(title);
 progress.setMinimumDuration(0);
 QProcess process;
 process.setWorkingDirectory(QFileInfo(output).absolutePath());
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
 const auto size=file.size();
 const auto bytes=file.read(128*1024*1024+1);
 if(bytes.size()!=size||!file.atEnd()||file.error()!=QFile::NoError)
  return fail(QObject::tr("Could not read the complete generated GLB."));
 file.close();
 const auto id=trellis?Provider::Trellis2GGUF:Provider::Hunyuan3D2mv;
 auto adapters=catalogue();
 for(auto& a:adapters)if(a.id==id)a.installed=a.ready=true;
 const Request request{id,Task::ImageToMesh,true,false,approved->isChecked(),true};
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
 if(preview.exec()!=QDialog::Accepted)return false;
 approvedBytes=bytes;
 return true;
}
}
