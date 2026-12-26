#pragma once
// Look-and-feel pieces for the editor shell: the logo mark, status pills and
// icon glyphs. Icons come from the icon font built into Windows 10/11
// (Segoe Fluent Icons, or Segoe MDL2 Assets on older Windows), so the editor
// ships no icon files; where neither font exists the buttons are text-only.
#include <QIcon>
#include <QLabel>
#include <QWidget>

namespace mtb::editor {

// Glyphs from the Windows icon font (same code points in both fonts).
namespace glyph {
inline constexpr char16_t home=0xE80F,game=0xE7FC,cube=0xF158,motion=0xE805,movie=0xE714,audio=0xE8D6,
 code=0xE943,ai=0xE99A,build=0xE7B8,character=0xE77B,assets=0xE8F1,texture=0xE8B9,stage=0xE909,world=0xE774,
 voice=0xE720,clone=0xE8C8,folder=0xE8B7,save=0xE74E,eye=0xE7B3,repair=0xE90F,layout=0xE8A1,diagnostics=0xE9D9,
 backup=0xE777,engine=0xE950,check=0xE73E,settings=0xE713,blueprint=0xE8B1;
}
bool glyph_font_available();
QIcon glyph_icon(char16_t code,const QColor& color=QColor(214,222,255),int size=18);

// Hexagon "MTBX" mark painted in the brand gradient.
class LogoMark : public QWidget {
public:
 explicit LogoMark(QWidget* parent=nullptr):QWidget(parent){setFixedSize(44,44);}
protected:
 void paintEvent(QPaintEvent*)override;
};

// Rounded status pill. state: "ok" (green), "info" (purple), "warn" (amber), "off" (grey).
class Pill : public QLabel {
public:
 explicit Pill(QWidget* parent=nullptr):QLabel(parent){setObjectName("Pill");setFixedHeight(26);setAlignment(Qt::AlignCenter);}
 void set(const QString& text,const char* state,const QString& tooltip={});
 // Pills may be squeezed (clipped) so the header never forces a wide window.
 QSize minimumSizeHint()const override{return {24,26};}
};
}
