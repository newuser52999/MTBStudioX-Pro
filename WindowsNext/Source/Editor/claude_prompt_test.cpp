// Packaged editor self-test. No connection or credential is used.
#include "claude_prompt.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSslSocket>
#include <cstring>

namespace mtb::editor::claude {
namespace {
class Reply final : public QNetworkReply {
 QByteArray body_;
public:
 explicit Reply(QObject* parent):QNetworkReply(parent){open(QIODevice::ReadOnly|QIODevice::Unbuffered);}
 void abort()override{setFinished(true);}
 qint64 bytesAvailable()const override{return body_.size()+QNetworkReply::bytesAvailable();}
 qint64 readData(char* data,qint64 count)override{
  const auto length=qMin<qint64>(body_.size(),count);
  if(!length)return -1;
  std::memcpy(data,body_.constData(),size_t(length));
  body_.remove(0,length);
  return length;
 }
 void respond(int status,QByteArray bytes){
  setAttribute(QNetworkRequest::HttpStatusCodeAttribute,status);
  body_=std::move(bytes);
  Q_EMIT readyRead();
  if(!isFinished()){setFinished(true);Q_EMIT finished();}
 }
};
class FakeNetwork final : public QNetworkAccessManager {
public:
 int calls=0;
 Reply* last=nullptr;
 QJsonObject payload;
 bool secure=false;
 QNetworkReply* createRequest(Operation op,const QNetworkRequest& r,QIODevice* device)override{
  ++calls;
  secure=op==PostOperation&&r.url()==QUrl("https://api.anthropic.com/v1/messages")&&
   r.rawHeader("Authorization")=="Bearer test-only"&&r.rawHeader("anthropic-version")=="2026-10-21"&&
   r.attribute(QNetworkRequest::RedirectPolicyAttribute).toInt()==QNetworkRequest::ManualRedirectPolicy;
  if(device)payload=QJsonDocument::fromJson(device->readAll()).object();
  return last=new Reply(this);
 }
};
}
bool self_test(QComboBox& selector,const QString& screenshot){
#ifdef _WIN32
 if(!QSslSocket::availableBackends().contains("schannel")||!QSslSocket::supportsSsl())return false;
#endif
 if(selector.currentIndex()!=0||!selector.currentData().toString().isEmpty()||
    selector.findData(clipboard_mode)!=1||selector.count()!=int(mtbx::ai::models.size())+2)return false;
 FakeNetwork fake;
 const auto prompt=QStringLiteral("A lean ninja named Kira in a temple");
 // Exercise the clipboard boundary with in-memory strings only.
 {
  Review manual(nullptr,fake,clipboard_mode,prompt);
  if(!manual.send_->isHidden()||!manual.key_->isHidden()||!manual.consent_->isHidden()||
     !manual.copy_->isEnabled()||!manual.paste_->isEnabled()||manual.copy_text()!=prompt)return false;
  manual.text_->setPlainText(prompt+" arena");
  manual.submit();
  const QString exact(8192,QChar(0x00e9)); // 16 KiB in UTF-8
  for(const auto& bad:QStringList{QString(),QStringLiteral(" \n\t"),exact+"x",exact+" "}){
   manual.paste_reply(bad);
   if(!manual.reply_->isHidden()||!manual.accept_->isHidden()||manual.status_->text().isEmpty()||
      !manual.suggestion().isEmpty()||manual.copy_text()!=prompt+" arena")return false;
  }
  manual.paste_reply(exact);
  if(!manual.reply_->isReadOnly()||manual.reply_->toPlainText()!=exact||manual.accept_->isHidden()||
     manual.copy_text()!=prompt+" arena"||!manual.suggestion().isEmpty())return false;
  manual.reject();
  if(!manual.suggestion().isEmpty()||fake.calls)return false;
 }
 {
  Review pasteOnly(nullptr,fake,clipboard_mode,{});
  if(pasteOnly.copy_->isEnabled()||!pasteOnly.paste_->isEnabled())return false;
  const QString plain=QStringLiteral("A short temple arena\n<stone tiles>");
  pasteOnly.paste_reply(plain);
  pasteOnly.paste_reply("unexpected change");
  pasteOnly.accept_->click();
  if(pasteOnly.result()!=QDialog::Accepted||pasteOnly.suggestion()!=plain||fake.calls)return false;
 }
 {
  Review manual(nullptr,fake,clipboard_mode,prompt);
  manual.show();QApplication::processEvents();
  const auto folder=QFileInfo(screenshot).absolutePath();
  if(!manual.grab().save(folder+"/Claude-copy.png"))return false;
  manual.paste_reply(QStringLiteral("A slim martial artist named Kira on a short temple stage."));
  QApplication::processEvents();
  if(!manual.grab().save(folder+"/Claude-preview.png"))return false;
  manual.reject();
 }
 {
  Review switched(nullptr,fake,selector.itemData(2).toString(),prompt);
  switched.key_->setText("test-only");switched.consent_->setChecked(true);
  if(switched.copy_text()!=prompt||!switched.send_->isEnabled())return false;
  switched.paste_reply("A short temple arena");switched.submit();
  if(!switched.key_->text().isEmpty()||switched.consent_->isChecked()||!switched.send_->isHidden()||
     switched.send_->isEnabled()||!switched.rule_->isHidden()||fake.calls)return false;
 }
 for(int i=2;i<selector.count();++i){
  const auto id=selector.itemData(i).toString();
  Review d(nullptr,fake,id,prompt);
  if(d.consent_->isChecked()||d.send_->isEnabled()||d.rule_->isChecked()||d.key_->echoMode()!=QLineEdit::Password)return false;
  d.submit();
  d.key_->setText("test-only");
  d.submit();
  if(fake.calls||d.send_->isEnabled()||d.fallback_->findData(id)>=0)return false;
  d.consent_->setChecked(true);
  if(!d.send_->isEnabled()||d.choice().model!=id.toStdString())return false;
 }
 Review d(nullptr,fake,"claude-opus-5-6",prompt);
 d.rule_->setChecked(true);d.remaining_->setValue(10);
 d.consent_->setChecked(true);d.submit();
 if(d.send_->isEnabled()||fake.calls)return false;
 d.key_->setText("bad key");d.consent_->setChecked(true);d.submit();
 if(fake.calls)return false;
 d.key_->setText("test-only");d.consent_->setChecked(true);
 if(d.send_->isEnabled()||d.choice().reason!=mtbx::ai::RoutingReason::QuotaExhausted)return false;
 d.fallback_->setCurrentIndex(d.fallback_->findData("claude-sonnet-5-6"));
 if(d.consent_->isChecked()||d.send_->isEnabled())return false;
 d.key_->clear();d.show();QApplication::processEvents();
 if(!d.grab().save(screenshot))return false;
 d.key_->setText("test-only");d.consent_->setChecked(true);
 d.text_->setPlainText(prompt+" arena");
 if(d.send_->isEnabled()||d.consent_->isChecked())return false;
 d.consent_->setChecked(true);d.send_->click();d.submit();
 d.paste_reply("ignored while waiting");
 if(d.copy_->isEnabled()||d.paste_->isEnabled()||!d.accept_->isHidden()||!d.reply_->isHidden())return false;
 if(fake.calls!=1||!fake.secure||!d.key_->text().isEmpty()||d.consent_->isChecked()||
    fake.payload.value("model")!="claude-sonnet-5-6"||fake.payload.value("max_tokens").toInt()!=512||
    fake.payload.value("messages").toArray().at(0).toObject().value("content")!=prompt+" arena")return false;
 fake.last->respond(200,R"({"type":"message","role":"assistant","content":[{"type":"text","text":"A short temple arena"}],"stop_reason":"end_turn"})");
 if(!d.suggestion().isEmpty()||d.reply_->toPlainText()!="A short temple arena"||d.result()==QDialog::Accepted)return false;
 d.accept_->click();
 if(d.result()!=QDialog::Accepted||d.suggestion()!="A short temple arena"||fake.calls!=1)return false;
 for(const int code:{200,302,401,403,429,503,0,413}){
  Review error(nullptr,fake,"claude-haiku-5-5",prompt);
  error.key_->setText("test-only");error.consent_->setChecked(true);error.submit();
  const auto count=fake.calls;
  fake.last->respond(code==413?200:code,code==413?QByteArray(262145,'x'):QByteArray("untrusted error text"));
  if(fake.calls!=count||!error.accept_->isHidden()||!error.suggestion().isEmpty()||error.status_->text().contains("untrusted")||
     error.status_->text().isEmpty()||error.send_->isEnabled())return false;
 }
 {
  Review cancelled(nullptr,fake,"claude-sonnet-5-5",prompt);
  cancelled.key_->setText("test-only");cancelled.consent_->setChecked(true);cancelled.submit();
 }
 return fake.last->isFinished()&&fake.calls==10;
}
}
