#pragma once
// Minimal ZIP support for Build Studio: writes a folder as a standard ZIP
// (deflate via Qt's zlib, stored when deflate does not help) and reads the
// central directory back to verify it. No ZIP64: refuses >= 4 GB entries or
// more than 65,535 files rather than writing a broken archive.
#include <QString>
#include <QStringList>
#include <functional>

namespace mtb::editor {
struct ZipEntryInfo { QString name; quint32 crc=0; quint64 size=0,compressed=0; };

// progress(done,total) is called after each file; return false to cancel.
bool write_zip(const QString& folder,const QString& zip_file,QString* error=nullptr,
               const std::function<bool(int,int)>& progress={});
bool read_zip_directory(const QString& zip_file,QList<ZipEntryInfo>& entries,QString* error=nullptr);
quint32 crc32(const QByteArray& data,quint32 crc=0);
}
