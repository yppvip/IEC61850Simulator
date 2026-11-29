#include "SclEditSession.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QMutexLocker>
#include <QSaveFile>
#include <QTemporaryFile>
#include <stdexcept>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace iec61850sim {
namespace {
void Require(bool yes,const QString& reason) { if(!yes) throw std::runtime_error(reason.toUtf8().constData()); }
QString Absolute(const QString& path) { return QDir::cleanPath(QFileInfo(path).absoluteFilePath()); }
bool Exists(const QString& path) { const QFileInfo f(path); return f.exists() || f.isSymLink(); }
bool Same(const QString& a,const QString& b) { return a.compare(b,Qt::CaseInsensitive)==0; }
void PhysicalPathOnly(const QString& path)
{
#ifdef Q_OS_WIN
    auto current=Absolute(path);
    Require(current.size()<=240 && current.size()>=3 && current.mid(1,2)==":/"
        && current[0].toUpper()>='A' && current[0].toUpper()<='Z' && !current.mid(3).contains(':'),
        "原型仅支持本地普通驱动器路径，不支持 UNC、设备路径、流或长路径");
    const auto root=current.left(3); wchar_t fileSystem[32]{};
    Require(GetDriveTypeW(reinterpret_cast<LPCWSTR>(root.utf16()))==DRIVE_FIXED
        && GetVolumeInformationW(reinterpret_cast<LPCWSTR>(root.utf16()),nullptr,0,nullptr,nullptr,nullptr,fileSystem,32)
        && QString::fromWCharArray(fileSystem).compare("NTFS",Qt::CaseInsensitive)==0,
        "当前原子发布原型仅验证了 Windows 本地固定 NTFS 卷");
    for(;;) {
        const auto attributes=GetFileAttributesW(reinterpret_cast<LPCWSTR>(current.utf16()));
        Require(attributes==INVALID_FILE_ATTRIBUTES || !(attributes&FILE_ATTRIBUTE_REPARSE_POINT),
            "本原型不支持重解析路径（符号链接、junction 或其他重解析点）");
        const auto parent=QFileInfo(current).absolutePath(); if(Same(parent,current)) break; current=parent;
    }
#else
    Q_UNUSED(path)
#endif
}
void NewDestination(const QString& path,const QString& source = {})
{
    Require(!path.isEmpty(),"需要明确的新输出路径");
    PhysicalPathOnly(path); if(!source.isEmpty()) PhysicalPathOnly(source);
    Require(!Exists(path),"输出目标已存在或为链接；禁止覆盖");
    const QFileInfo target(path), origin(source);
    Require(QFileInfo(target.absolutePath()).isDir(),"输出目录不存在");
    if(!source.isEmpty()) {
        Require(!Same(Absolute(path),Absolute(source)),"禁止覆盖源文件别名");
        Require(!Same(QFileInfo(target.absolutePath()).canonicalFilePath(),QFileInfo(origin.absolutePath()).canonicalFilePath()),
            "输出必须使用独立目录，不能落入源样本目录");
    }
}
void Probe(const SclEditIoProbe& io,SclEditIoProbe::Stage stage)
{ if(io.proceed) Require(io.proceed(stage),"I/O 故障注入或提交取消"); }
class StagedFile {
public:
    QString path;
    ~StagedFile() { if(!path.isEmpty()) QFile::remove(path); }
    void Write(const QString& target,const QByteArray& bytes,const SclEditIoProbe& io = {}) {
        // Reserve a fresh name exclusively before taking cleanup ownership.
        {
            QTemporaryFile reservation(QFileInfo(target).absolutePath()+"/.scl-unit-XXXXXX.stage");
            Require(reservation.open(),"不能独占创建临时文件");
            path=reservation.fileName(); reservation.setAutoRemove(false);
        } // QTemporaryFile::close alone can retain the Windows native handle.
        Probe(io,SclEditIoProbe::BeforeStageWrite);
        QSaveFile file(path); file.setDirectWriteFallback(false);
        Require(file.open(QIODevice::WriteOnly),file.errorString());
        const auto half=bytes.size()/2;
        Require(file.write(bytes.constData(),half)==half,"临时文件部分写入失败"); Probe(io,SclEditIoProbe::DuringStageWrite);
        Require(file.write(bytes.constData()+half,bytes.size()-half)==bytes.size()-half,"临时文件写入不完整");
        if(!file.commit()) Require(false,"临时文件原子写入失败："+file.errorString());
        Probe(io,SclEditIoProbe::AfterStageWrite);
    }
    void Publish(const QString& target) {
#ifdef Q_OS_WIN
        // QSaveFile replaces an existing destination. Its atomic staging is
        // followed by a same-directory, atomic Windows no-replace publication.
        const bool published=MoveFileExW(reinterpret_cast<LPCWSTR>(path.utf16()),reinterpret_cast<LPCWSTR>(Absolute(target).utf16()),
            MOVEFILE_WRITE_THROUGH)!=0;
        const auto error=published ? ERROR_SUCCESS : GetLastError();
        Require(published,QStringLiteral("新文件原子提交失败（目标竞争或权限错误 %1）").arg(error));
        path.clear();
#else
        Q_UNUSED(target)
        Require(false,"本原型尚未验证当前平台的新文件原子发布；禁止降级");
#endif
    }
};
class SourceReadLease {
public:
#ifdef Q_OS_WIN
    HANDLE file=INVALID_HANDLE_VALUE;
    ~SourceReadLease() { if(file!=INVALID_HANDLE_VALUE) CloseHandle(file); }
#endif
    QByteArray Hash(const QString& path,Scl::TaskControl* task) {
#ifdef Q_OS_WIN
        file=CreateFileW(reinterpret_cast<LPCWSTR>(Absolute(path).utf16()),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,nullptr);
        Require(file!=INVALID_HANDLE_VALUE,"源文件无法锁定只读；可能被写入或替换");
        LARGE_INTEGER size{};
        Require(GetFileSizeEx(file,&size)!=0 && size.QuadPart<=256*1024*1024,"源文件回读超过 Reader 文件预算");
        QCryptographicHash hash(QCryptographicHash::Sha256); QByteArray block(65536,Qt::Uninitialized); DWORD count=0;
        do { Scl::checkpoint(task); Require(ReadFile(file,block.data(),DWORD(block.size()),&count,nullptr)!=0,"源文件回读失败");
            if(count) hash.addData(QByteArrayView(block.constData(),count));
        } while(count);
        return hash.result().toHex();
#else
        Q_UNUSED(path) Q_UNUSED(task)
        throw std::runtime_error("Source read locking is not validated on this platform");
#endif
    }
};
QByteArray FileHash(const QString& path)
{
    QFile file(path); Require(file.open(QIODevice::ReadOnly),"输出文件回读失败");
    QCryptographicHash hash(QCryptographicHash::Sha256); Require(hash.addData(&file),"输出文件校验失败"); return hash.result().toHex();
}
}

bool SaveSclUnitProposal(const QString& path,const QJsonObject& proposal,QString& error)
{
    try {
        Require(QFileInfo(path).suffix().compare("json",Qt::CaseInsensitive)==0,"提案必须为 JSON，不能冒充 SCL");
        NewDestination(path); StagedFile file; file.Write(path,QJsonDocument(proposal).toJson(QJsonDocument::Indented));
        file.Publish(path); return true;
    } catch(const std::exception& e) { error=QString::fromUtf8(e.what()); return false; }
}
SclEditExport ExportSclUnitEdit(const std::shared_ptr<const SclSnapshot>& source,const SclEditPreview& preview,
    const SclEditDeviceConstraints& constraints,const std::shared_ptr<SclEditLease>& lease,
    const QString& sclPath,const QString& recordPath,Scl::TaskControl* task,const SclEditIoProbe& io)
{
    QElapsedTimer timer; timer.start(); SclEditExport out; out.revision=preview.revision;
    try {
        Scl::checkpoint(task); Require(source && lease && preview.validated && preview.changed && preview.draft,"没有同版本的已验证草稿");
        { QMutexLocker guard(&lease->mutex); Require(!lease->cancelled,"editRevision 已失效"); }
        const auto candidate=BuildSclUnitEdit(source,preview.command,constraints,preview.revision,task);
        Require(candidate.validated && candidate.draft && candidate.draft->analysis.sha256==preview.draft->analysis.sha256,
            "提交前重新验证失败");
        Require(candidate.proposal.value("target")==preview.proposal.value("target"),"提交目标身份不一致");
        Require(QStringList{"scd","icd","cid","ccd"}.contains(QFileInfo(source->path).suffix().toLower()),"源文件扩展名不属于 SCL 白名单");
        Require(QFileInfo(sclPath).suffix().compare(QFileInfo(source->path).suffix(),Qt::CaseInsensitive)==0,"副本必须保留源 SCL 扩展名");
        Require(!recordPath.isEmpty() && QFileInfo(recordPath).suffix().compare("json",Qt::CaseInsensitive)==0,"需要独立 JSON 变更记录路径");
        Require(!Same(Absolute(sclPath),Absolute(recordPath)),"副本和记录不能共用目标");
        NewDestination(sclPath,source->path); NewDestination(recordPath,source->path);
        StagedFile staged; staged.Write(sclPath,candidate.draft->analysis.source->bytes(),io);
        Probe(io,SclEditIoProbe::BeforeSourceCheck);
        SourceReadLease disk; Require(disk.Hash(source->path,task)==source->analysis.sha256,"源文件 SHA-256 已改变，需要重新加载");
        Probe(io,SclEditIoProbe::BeforePublish);
        {
            QMutexLocker guard(&lease->mutex);
            Scl::checkpoint(task); Require(!lease->cancelled,"提交前 editRevision 已失效");
            NewDestination(sclPath,source->path); Probe(io,SclEditIoProbe::AfterDestinationCheck);
            staged.Publish(sclPath); out.sclWritten=true;
        }
        out.sha256=FileHash(sclPath); Require(out.sha256==candidate.draft->analysis.sha256,"副本回读指纹不符，不能报告成功");
        Probe(io,SclEditIoProbe::BeforeRecord);
        auto record=candidate.proposal; record.insert("status","副本已导出，仅通过当前局部检查");
        record.insert("outputSha256",QString::fromLatin1(out.sha256));
        record.insert("deviceConstraintEvidence",constraints.evidence);
        QString error; Require(SaveSclUnitProposal(recordPath,record,error),"副本已提交，但变更记录失败："+error);
        out.recordWritten=true;
    } catch(const Scl::TaskCancelled&) { out.error=QStringLiteral("已取消，未提交的临时文件已清理"); }
    catch(const std::exception& e) { out.error=QString::fromUtf8(e.what()); }
    out.workerUs=timer.nsecsElapsed()/1000; return out;
}
}
