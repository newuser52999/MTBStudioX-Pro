#pragma once
#include <QLabel>
#include <memory>
namespace mtb::editor {
class EditorDocument;
class MoviePicture final:public QLabel {
 struct Decoder;
 std::unique_ptr<Decoder> decoder;
public:
 explicit MoviePicture(QWidget* parent);
 ~MoviePicture()override;
 void position(EditorDocument& doc,quint64 ms,bool seek);
 void reset();
};
}
