#include "claude_prompt.hpp"
#include <QApplication>
#include <QClipboard>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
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
#include <QTimer>
#include <QVBoxLayout>

namespace mtb::editor::claude {
namespace {
constexpr int max_prompt=16384, max_response=256*1024;
QString from_id(std::string_view id){return QString::fromLatin1(id.data(),qsizetype(id.size()));}
void add_models(QComboBox& box,const QString& except={}){
 for(const auto& m:mtbx::ai::models){
  if(from_id(m.id)!=except)box.addItem(from_id(m.name),from_id(m.id));
 }
}
bool valid_key(const QString& key){
 if(key.isEmpty()||key.size()>4096)return false;
 for(const auto c:key)if(c.unicode()<33||c.unicode()>126)return false;
 return true;
}
QString response_error(int code){
 if(code>=300&&code<400)return QObject::tr("Anthropic redirected the request. No redirect was followed.");
 if(code==401||code==403)return QObject::tr("Check your API key and permission to use this model.");
 if(code==429)return QObject::tr("Anthropic rate limit reached. Try again later.");
 if(code>=500)return QObject::tr("Anthropic is temporarily unavailable.");
 if(code!=200)return QObject::tr("Request failed. Check your connection, key and model access.");
 return {};
}
}

void populate(QComboBox& box){
 box.setObjectName("PromptModel");
 box.setAccessibleName(QObject::tr("Prompt model"));
 box.setToolTip(QObject::tr("Copy and paste needs no key. Direct API requests require paid consent."));
 box.addItem(QObject::tr("Offline"),QString());
 box.addItem(QObject::tr("Claude · Copy and paste"),clipboard_mode);
 add_models(box);
 box.setCurrentIndex(0);
}

QString review(QWidget* parent,const QString& model,const QString& prompt){
 QNetworkAccessManager network;
 Review dialog(parent,network,model,prompt);
 if(dialog.exec()!=QDialog::Accepted)return {};
 return dialog.suggestion();
}

Review::Review(QWidget* parent,QNetworkAccessManager& network,const QString& model,const QString& prompt)
 :QDialog(parent),network_(network),primary_(model){
 setObjectName("ClaudeReview");
 setWindowTitle(tr("Review Claude prompt"));
 resize(570,555);
 auto* layout=new QVBoxLayout(this);
 layout->setSpacing(10);
 const bool manual=model==clipboard_mode;
 heading_=new QLabel(manual?tr("Copy and paste with Claude"):tr("Refine your prompt"));
 heading_->setObjectName("Heading");
 layout->addWidget(heading_);
 note_=new QLabel(manual
  ?tr("Copy your prompt into Claude. Ask for one plain-text character or stage description, then copy the answer and choose Paste reply.")
  :tr("Copy and paste without a key, or use Send once to send the text and a fixed instruction to Anthropic. No project files or history are attached. Limit of 512 output tokens."));
 note_->setWordWrap(true);layout->addWidget(note_);
 text_=new QPlainTextEdit(prompt);text_->setAccessibleName(tr("Your prompt"));layout->addWidget(text_,1);
 text_->setPlaceholderText(tr("Enter your prompt here, or paste a reply you already have."));
 auto* manual_buttons=new QHBoxLayout;
 copy_=new QPushButton(tr("Copy prompt"));paste_=new QPushButton(tr("Paste reply"));
 for(auto* b:{copy_,paste_}){b->setAutoDefault(false);manual_buttons->addWidget(b);}
 manual_buttons->addStretch();layout->addLayout(manual_buttons);
 reply_=new QPlainTextEdit;reply_->setReadOnly(true);reply_->setAccessibleName(tr("Claude suggestion"));
 reply_->hide();layout->addWidget(reply_,2);
 connect(copy_,&QPushButton::clicked,this,[this]{
  QApplication::clipboard()->setText(copy_text());
  status_->setText(tr("Prompt copied. Paste it into Claude, then copy the reply."));
 });
 connect(paste_,&QPushButton::clicked,this,[this]{paste_reply(QApplication::clipboard()->text());});
 rule_=new QCheckBox(tr("Set a manual quota rule"));layout->addWidget(rule_);
 ruleBox_=new QWidget;
 auto* grid=new QFormLayout(ruleBox_);grid->setContentsMargins(0,0,0,0);
 remaining_=new QSpinBox;threshold_=new QSpinBox;
 for(auto* field:{remaining_,threshold_}){field->setRange(0,100);field->setSuffix("%");}
 remaining_->setValue(100);threshold_->setValue(10);
 fallback_=new QComboBox;
 fallback_->addItem(tr("Stop without sending"),QString());add_models(*fallback_,model);
 grid->addRow(tr("Remaining quota (estimate)"),remaining_);
 grid->addRow(tr("Switch at or below"),threshold_);
 grid->addRow(tr("Fallback"),fallback_);
 layout->addWidget(ruleBox_);ruleBox_->hide();
 route_=new QLabel;route_->setObjectName("ClaudeRoute");route_->setTextFormat(Qt::PlainText);route_->setWordWrap(true);layout->addWidget(route_);
 key_=new QLineEdit;key_->setEchoMode(QLineEdit::Password);
 key_->setInputMethodHints(Qt::ImhHiddenText|Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
 key_->setAccessibleName(tr("Anthropic API key"));key_->setPlaceholderText(tr("Anthropic API key • used once, never saved"));
 layout->addWidget(key_);
 consent_=new QCheckBox(tr("Allow one paid request to Anthropic using this key"));layout->addWidget(consent_);
 status_=new QLabel;status_->setWordWrap(true);status_->setTextFormat(Qt::PlainText);layout->addWidget(status_);
 auto* buttons=new QHBoxLayout;layout->addLayout(buttons);buttons->addStretch();
 auto* cancel=new QPushButton(tr("Cancel"));
 send_=new QPushButton(tr("Send once"));accept_=new QPushButton(tr("Use suggestion"));
 for(auto* b:{cancel,send_,accept_}){buttons->addWidget(b);b->setAutoDefault(false);}
 send_->setObjectName("Primary");accept_->setObjectName("Primary");accept_->hide();
 connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
 connect(accept_,&QPushButton::clicked,this,&QDialog::accept);
 connect(send_,&QPushButton::clicked,this,&Review::submit);
 auto edited=[this]{
  consent_->setChecked(false);
  refresh();
 };
 connect(rule_,&QCheckBox::toggled,ruleBox_,&QWidget::setVisible);
 connect(rule_,&QCheckBox::toggled,this,edited);
 connect(fallback_,&QComboBox::currentIndexChanged,this,edited);
 for(auto* field:{remaining_,threshold_})connect(field,&QSpinBox::valueChanged,this,edited);
 connect(key_,&QLineEdit::textChanged,this,edited);
 connect(text_,&QPlainTextEdit::textChanged,this,edited);
 connect(consent_,&QCheckBox::toggled,this,&Review::refresh);
 if(manual)hide_api();
 refresh();
}

Review::~Review(){
 if(pending_){pending_->disconnect(this);pending_->abort();}
}

mtbx::ai::RoutingChoice Review::choice() const{
 mtbx::ai::RoutingSettings s;
 s.enabled=true;
 s.authorized=valid_key(key_->text());
 s.allow_paid_requests=consent_->isChecked();
 s.primary_model=primary_.toStdString();
 s.fallback_enabled=rule_->isChecked()&&fallback_->currentIndex()>0;
 if(s.fallback_enabled)s.fallback_model=fallback_->currentData().toString().toStdString();
 // No account lookup. With the rule off only the primary is eligible.
 s.fallback_at_quota_percent=rule_->isChecked()?threshold_->value():0;
 return mtbx::ai::ModelRouter(s).choose(rule_->isChecked()?remaining_->value():100);
}

void Review::hide_api(){
 send_->setEnabled(false);
 for(QWidget* w:QList<QWidget*>{rule_,ruleBox_,route_,key_,consent_,send_})w->hide();
}

QString Review::copy_text() const{
 return text_->toPlainText();
}

void Review::paste_reply(const QString& reply){
 if(!paste_->isEnabled()||pending_)return;
 if(reply.size()>max_prompt||reply.toUtf8().size()>max_prompt){
  status_->setText(tr("Copy a shorter reply of 16 KiB or less."));return;
 }
 if(reply.trimmed().isEmpty()||reply.contains(QChar::Null)){
  status_->setText(tr("Copy a plain-text reply first, then choose Paste reply."));return;
 }
 preview(reply);
}

void Review::preview(const QString& reply){
 copy_->setEnabled(false);paste_->setEnabled(false);
 copy_->hide();paste_->hide();
 key_->clear();consent_->setChecked(false);hide_api();
 heading_->setText(tr("Review suggestion"));
 note_->setText(text_->toPlainText().isEmpty()?tr("Check the pasted reply before using it."):
  tr("Compare your prompt above with the suggestion below. Nothing has been applied."));
 text_->setReadOnly(true);
 text_->setVisible(!text_->toPlainText().isEmpty());
 reply_->setPlainText(reply);reply_->show();reply_->setFocus();
 accept_->show();
 status_->setText(tr("Use suggestion puts the reply in the offline prompt. Choose Generate there to change your project."));
}

void Review::refresh(){
 if(pending_||!reply_->isHidden())return;
 copy_->setEnabled(!copy_text().trimmed().isEmpty());
 if(primary_==clipboard_mode){
  status_->setText(tr("No API key needed. The editor sends nothing online."));
  return;
 }
 const bool low=rule_->isChecked()&&remaining_->value()<=threshold_->value();
 route_->setText(low?(fallback_->currentIndex()?tr("Fallback   ·   %1").arg(fallback_->currentText())
                          :tr("Quota threshold reached. Sending is blocked.")):tr("Send to   ·   %1").arg(primary_));
 const auto size=text_->toPlainText().trimmed().toUtf8().size();
 const auto decision=choice();
 const bool ready=decision.ready&&size>0&&size<=max_prompt;
 send_->setEnabled(ready);
 if(!size)status_->setText(tr("Enter a prompt first."));
 else if(size>max_prompt)status_->setText(tr("Shorten the prompt to 16 KiB or less."));
 else if(!valid_key(key_->text())&&!key_->text().isEmpty())status_->setText(tr("Check the API key for spaces or invalid characters."));
 else if(decision.reason==mtbx::ai::RoutingReason::InvalidSettings)status_->setText(tr("Select a supported model."));
 else status_->setText(ready?tr("Nothing has been sent. Review the model and prompt before sending."):tr("Paid access is off until you provide a key and allow this request."));
}

void Review::submit(){
 if(primary_==clipboard_mode||!reply_->isHidden())return;
 const auto decision=choice();
 const auto prompt=text_->toPlainText().trimmed();
 if(pending_||!send_->isEnabled()||!decision.ready||prompt.isEmpty()||prompt.toUtf8().size()>max_prompt)return;
 const QJsonObject message{{"role","user"},{"content",prompt}};
 const QJsonObject body{{"model",QString::fromStdString(decision.model)},{"max_tokens",512},{"stream",false},
  {"system","Rewrite the user's creative brief as one concise plain-text prompt for an offline character or stage generator. Preserve names and intent. For characters use named followed by a name and a relevant body type (slim, athletic, curvy, muscular or large). For stages use plains, hills or temple and short or long when appropriate. Return only the prompt."},
  {"messages",QJsonArray{message}}};
 QNetworkRequest request(QUrl(QStringLiteral("https://api.anthropic.com/v1/messages")));
 request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
 request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
 request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
 request.setAttribute(QNetworkRequest::CacheSaveControlAttribute,false);
 request.setRawHeader("Content-Type","application/json");
 request.setRawHeader("anthropic-version","2026-10-21");
 request.setRawHeader("Authorization",QByteArray("Bearer ")+key_->text().toLatin1());
 request.setTransferTimeout(30000);
 copy_->setEnabled(false);paste_->setEnabled(false);send_->setEnabled(false);
 bytes_.clear();
 pending_=network_.post(request,QJsonDocument(body).toJson(QJsonDocument::Compact));
 pending_->setReadBufferSize(max_response+1);
 key_->clear();consent_->setChecked(false);
 for(QWidget* w:QList<QWidget*>{key_,rule_,fallback_,remaining_,threshold_,consent_,send_})w->setEnabled(false);
 text_->setReadOnly(true);
 status_->setText(tr("Waiting for Claude… Cancelling may still incur a charge."));
 connect(pending_,&QNetworkReply::readyRead,this,&Review::receive);
 connect(pending_,&QNetworkReply::finished,this,[this]{
  if(!pending_)return;
  receive();
  if(!pending_)return;
  const int code=pending_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  auto error=response_error(code);
  if(error.isEmpty()&&pending_->error()!=QNetworkReply::NoError)error=tr("Network or TLS error. No retry was made.");
  finish(error);
 });
 QTimer::singleShot(45000,this,[this]{if(pending_)finish(tr("Request timed out. No retry was made."));});
}

void Review::receive(){
 if(!pending_)return;
 if(pending_->bytesAvailable())bytes_+=pending_->read(max_response+1-bytes_.size());
 if(bytes_.size()>max_response)finish(tr("Reply too large. No text was applied."));
}

void Review::finish(const QString& error){
 auto* reply=pending_.data();pending_=nullptr;
 reply->disconnect(this);
 if(!reply->isFinished())reply->abort();
 reply->deleteLater();
 hide_api();copy_->hide();paste_->hide();
 if(!error.isEmpty()){status_->setText(error);return;}
 const auto object=QJsonDocument::fromJson(bytes_).object();
 QStringList parts;
 for(const auto& item:object.value("content").toArray()){
  const auto block=item.toObject();
  if(block.value("type")=="text")parts<<block.value("text").toString();
 }
 const auto answer=parts.join("\n").trimmed();
 if(object.value("type")!="message"||object.value("role")!="assistant"||answer.isEmpty()||
    object.value("stop_reason")!="end_turn"||answer.toUtf8().size()>max_prompt){
  status_->setText(tr("Claude did not return a complete text suggestion. No changes were made."));return;
 }
 preview(answer);
}

QString Review::suggestion() const{
 return result()==QDialog::Accepted&&!accept_->isHidden()?reply_->toPlainText():QString();
}
}
