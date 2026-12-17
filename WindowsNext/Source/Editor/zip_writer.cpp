#include "zip_writer.hpp"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QSaveFile>
#include <array>

namespace mtb::editor {
namespace {
bool fail(QString* e,const QString& t){if(e)*e=t;return false;}
void put16(QByteArray& b,quint16 v){b.append(char(v&0xFF));b.append(char(v>>8));}
void put32(QByteArray& b,quint32 v){for(int i=0;i<4;++i)b.append(char((v>>(8*i))&0xFF));}
quint16 get16(const char* p){return quint16(quint8(p[0])|(quint8(p[1])<<8));}
quint32 get32(const char* p){return quint32(quint8(p[0]))|(quint32(quint8(p[1]))<<8)|(quint32(quint8(p[2]))<<16)|(quint32(quint8(p[3]))<<24);}
void dos_time(const QDateTime& t,quint16& time,quint16& date){
 const QDateTime l=t.toLocalTime();
 const int year=std::max(1980,l.date().year());
 time=quint16((l.time().hour()<<11)|(l.time().minute()<<5)|(l.time().second()/2));
 date=quint16(((year-1980)<<9)|(l.date().month()<<5)|l.date().day());
}
}

quint32 crc32(const QByteArray& data,quint32 crc){
 static const auto table=[]{
  std::array<quint32,256> t{};
  for(quint32 i=0;i<256;++i){quint32 c=i;for(int k=0;k<8;++k)c=(c&1)?0xEDB88320u^(c>>1):c>>1;t[i]=c;}
  return t;
 }();
 crc=~crc;
 for(const char ch:data)crc=table[(crc^quint8(ch))&0xFF]^(crc>>8);
 return ~crc;
}

bool write_zip(const QString& folder,const QString& zip_file,QString* error,const std::function<bool(int,int)>& progress){
 const QDir root(folder);
 if(!root.exists())return fail(error,QObject::tr("%1 does not exist.").arg(folder));
 QStringList files;
 for(QDirIterator it(folder,QDir::Files|QDir::Hidden|QDir::NoSymLinks,QDirIterator::Subdirectories);it.hasNext();){
  const QString f=it.next();
  if(QFileInfo(f).absoluteFilePath()!=QFileInfo(zip_file).absoluteFilePath())files<<f;
 }
 files.sort();
 if(files.size()>65535)return fail(error,QObject::tr("Too many files for a ZIP (%1).").arg(files.size()));
 QSaveFile out(zip_file);
 if(!out.open(QIODevice::WriteOnly))return fail(error,QObject::tr("Cannot write %1.").arg(zip_file));
 QByteArray central;quint64 offset=0;int done=0;
 const QString top=root.dirName();
 for(const auto& f:files){
  QFile in(f);
  if(!in.open(QIODevice::ReadOnly))return fail(error,QObject::tr("Cannot read %1.").arg(f));
  if(in.size()>=qint64(0xFFFFFFFFLL))return fail(error,QObject::tr("%1 is 4 GB or larger; ZIP64 is not supported.").arg(f));
  const QByteArray data=in.readAll();
  const QByteArray name=(top+"/"+root.relativeFilePath(f)).toUtf8();
  const quint32 crc=crc32(data);
  // qCompress = 4-byte size + zlib (2-byte header, raw deflate, 4-byte adler32).
  QByteArray body=qCompress(data,6);
  quint16 method=8;
  if(body.size()<=10||body.size()-10>=data.size()){body=data;method=0;}
  else body=body.mid(6,body.size()-10);
  quint16 time,date;dos_time(QFileInfo(f).lastModified(),time,date);
  QByteArray local;
  put32(local,0x04034b50);put16(local,20);put16(local,0x0800);put16(local,method);put16(local,time);put16(local,date);
  put32(local,crc);put32(local,quint32(body.size()));put32(local,quint32(data.size()));put16(local,quint16(name.size()));put16(local,0);
  local.append(name);
  if(offset+quint64(local.size())+quint64(body.size())>=0xFFFFFFFFull)return fail(error,QObject::tr("The archive would be 4 GB or larger; ZIP64 is not supported."));
  if(out.write(local)!=local.size()||out.write(body)!=body.size())return fail(error,QObject::tr("Writing %1 failed (disk full?).").arg(zip_file));
  put32(central,0x02014b50);put16(central,20);put16(central,20);put16(central,0x0800);put16(central,method);put16(central,time);put16(central,date);
  put32(central,crc);put32(central,quint32(body.size()));put32(central,quint32(data.size()));put16(central,quint16(name.size()));
  put16(central,0);put16(central,0);put16(central,0);put16(central,0);put32(central,0);put32(central,quint32(offset));
  central.append(name);
  offset+=quint64(local.size())+quint64(body.size());
  if(progress&&!progress(++done,int(files.size()))){out.cancelWriting();return fail(error,QObject::tr("Cancelled."));}
 }
 QByteArray end;
 put32(end,0x06054b50);put16(end,0);put16(end,0);put16(end,quint16(files.size()));put16(end,quint16(files.size()));
 put32(end,quint32(central.size()));put32(end,quint32(offset));put16(end,0);
 if(out.write(central)!=central.size()||out.write(end)!=end.size()||!out.commit())return fail(error,QObject::tr("Writing %1 failed (disk full?).").arg(zip_file));
 return true;
}

bool read_zip_directory(const QString& zip_file,QList<ZipEntryInfo>& entries,QString* error){
 entries.clear();
 QFile f(zip_file);
 if(!f.open(QIODevice::ReadOnly)||f.size()<22)return fail(error,QObject::tr("%1 is not a ZIP file.").arg(zip_file));
 const qint64 tail=std::min<qint64>(f.size(),22+65535);
 f.seek(f.size()-tail);
 const QByteArray end=f.read(tail);
 int at=-1;
 for(int i=end.size()-22;i>=0;--i)if(get32(end.constData()+i)==0x06054b50){at=i;break;}
 if(at<0)return fail(error,QObject::tr("%1 has no ZIP directory.").arg(zip_file));
 const quint16 count=get16(end.constData()+at+10);
 const quint32 size=get32(end.constData()+at+12),offset=get32(end.constData()+at+16);
 if(quint64(offset)+size>quint64(f.size()))return fail(error,QObject::tr("%1 has a damaged ZIP directory.").arg(zip_file));
 f.seek(offset);
 const QByteArray dir=f.read(size);
 int p=0;
 for(int i=0;i<count;++i){
  if(p+46>dir.size()||get32(dir.constData()+p)!=0x02014b50)return fail(error,QObject::tr("%1 has a damaged ZIP directory.").arg(zip_file));
  ZipEntryInfo e;
  e.crc=get32(dir.constData()+p+16);e.compressed=get32(dir.constData()+p+20);e.size=get32(dir.constData()+p+24);
  const int n=get16(dir.constData()+p+28),x=get16(dir.constData()+p+30),c=get16(dir.constData()+p+32);
  if(p+46+n+x+c>dir.size())return fail(error,QObject::tr("%1 has a damaged ZIP directory.").arg(zip_file));
  e.name=QString::fromUtf8(dir.constData()+p+46,n);
  entries<<e;p+=46+n+x+c;
 }
 return true;
}
}
