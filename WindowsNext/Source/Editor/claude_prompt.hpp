#pragma once
#include <mtbx/ai/model_router.hpp>
#include <QDialog>
#include <QPointer>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QNetworkAccessManager;
class QNetworkReply;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

namespace mtb::editor::claude {
void populate(QComboBox& selector);
QString review(QWidget* parent,const QString& model,const QString& prompt);
bool self_test(QComboBox& selector,const QString& screenshot);

// Every dialog owns one review. The editor only receives text on explicit acceptance.
class Review final : public QDialog {
public:
 Review(QWidget* parent,QNetworkAccessManager& network,const QString& model,const QString& prompt);
 ~Review() override;
 QString suggestion() const;
private:
 friend bool self_test(QComboBox&,const QString&);
 mtbx::ai::RoutingChoice choice() const;
 void refresh();
 void submit();
 void receive();
 void finish(const QString& error);
 QNetworkAccessManager& network_;
 QPointer<QNetworkReply> pending_;
 QByteArray bytes_;
 QString primary_;
 QPlainTextEdit* text_;
 QComboBox* fallback_;
 QSpinBox *remaining_,*threshold_;
 QLineEdit* key_;
 QCheckBox *rule_,*consent_;
 QWidget* ruleBox_;
 QLabel *route_,*status_,*heading_,*note_;
 QPushButton *send_,*accept_;
};
}
