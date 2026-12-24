#pragma once
// One transaction for the wizard, Clone Mode and Duplicate. Keep files after
// commit (including undo, so redo still works). Never overwrite another file.
#include "editor_document.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <optional>
#include <unordered_map>
#include <unordered_set>

namespace mtb::editor {

class ProjectClone {
    using Session = sim_make::HybridProjectSession;
    using Id = std::uint64_t;
    using Kind = sim_make::AssetKind;
    struct Copy { QString relative; QByteArray sha256; };

    QDir source_, target_;
    QStringList created_, directories_;
    QHash<QString, Copy> copies_;
    QSet<QString> reserved_, written_;
    std::unordered_map<Id, Id> assets_;
    QString error_;

    static QString tr(const char* text) { return EditorDocument::tr(text); }
    bool fail(const QString& message) { error_ = message; return false; }

    static bool inside(const QDir& root, const QString& canonical) {
        return !canonical.isEmpty() && path_is_within(to_path(canonical), to_path(root.canonicalPath()));
    }

    static QByteArray digest(const QString& path) {
        QFile file(path);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file) || file.error() != QFile::NoError)
            return {};
        return hash.result().toHex();
    }

    // QFile::copy also copies the Windows read-only attribute, which prevents
    // rollback after a later failure. Create a fresh file with inherited target
    // permissions instead. Track it before the first write, including short writes.
    bool copy_file(const QString& from, const QString& to, QByteArray& hash) {
        QFile input(from), output(to);
        if (!input.open(QIODevice::ReadOnly)) return fail(tr("Cannot read %1.").arg(from));
        if (!output.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return fail(tr("Cannot create %1.").arg(to));
        created_.prepend(to);
        QCryptographicHash sourceHash(QCryptographicHash::Sha256);
        QByteArray buffer(256 * 1024, Qt::Uninitialized);
        for (;;) {
            const auto size = input.read(buffer.data(), buffer.size());
            if (size < 0) return fail(tr("Cannot read %1.").arg(from));
            if (!size) break;
            if (output.write(buffer.constData(), size) != size)
                return fail(tr("Cannot write %1.").arg(to));
            sourceHash.addData(QByteArrayView(buffer.constData(), size));
        }
        if (!output.flush()) return fail(tr("Cannot finish writing %1.").arg(to));
        output.close();
        hash = sourceHash.result().toHex();
        if (digest(to) != hash) return fail(tr("Copy verification failed for %1.").arg(to));
        written_.insert(QFileInfo(to).canonicalFilePath());
        return true;
    }

    // Native imports use either hexadecimal or decimal FNV-1a. The voice
    // store hashes the float samples after its fixed 44-byte WAV header.
    static bool matches_fnv(const QString& path, const QByteArray& expected) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return false;
        quint64 hash = 14695981039346656037ULL, samples = hash;
        const auto header = file.peek(44);
        const bool voice = path.contains("/Assets/Audio/Voice/") && header.startsWith("RIFF") &&
            header.mid(8, 8) == "WAVEfmt " && header.mid(20, 2) == QByteArray("\x03\0", 2) &&
            header.mid(36, 4) == "data";
        QByteArray block(65536, Qt::Uninitialized);
        qint64 offset = 0;
        while (true) {
            const auto n = file.read(block.data(), block.size());
            if (n < 0) return false;
            if (!n) break;
            for (qint64 i = 0; i < n; ++i, ++offset) {
                const auto byte = static_cast<unsigned char>(block[i]);
                hash = (hash ^ byte) * 1099511628211ULL;
                if (voice && offset >= 44) samples = (samples ^ byte) * 1099511628211ULL;
            }
        }
        return expected == QByteArray::number(hash, 16).rightJustified(16, '0') ||
               expected == QByteArray::number(hash) ||
               (voice && expected == QByteArray::number(samples, 16).rightJustified(16, '0'));
    }

    // Check each parent before creating its children. A single mkpath could
    // otherwise write through a symlink or Windows junction outside the project.
    bool ensure_directory(const QString& relative) {
        QDir dir = target_;
        for (const auto& part : relative.split('/')) {
            const QString path = dir.absoluteFilePath(part);
            const QFileInfo info(path);
            if (part.isEmpty() || part == "." || part == ".." || part.endsWith(' ') ||
                part.endsWith('.') || info.isSymbolicLink() || info.isJunction()) return false;
            if (!info.exists()) {
                if (!dir.mkdir(part)) return false;
                directories_.prepend(path);
            }
            if (!dir.cd(part) || !inside(target_, dir.canonicalPath())) return false;
        }
        return true;
    }

    bool transfer_relative(const std::string& path, bool copy, QString& result, const std::string& expected = {}) {
        const auto text = QString::fromStdString(path);
        if (text.toStdString() != path || QDir::isAbsolutePath(text))
            return fail(tr("Invalid relative file path: %1").arg(text));
        return transfer(text, copy, result, expected);
    }

    bool transfer(QString path, bool copy, QString& result, const std::string& expected = {}) {
        path.replace('\\', '/');
        const QFileInfo file(source_, path);
        const QString from = file.canonicalFilePath();
        // A same-folder duplicate must not "recover" a missing source from
        // a file written earlier by this very operation.
        if (!file.isFile() || !inside(source_, from) || written_.contains(from))
            return fail(tr("Missing or outside the source project: %1").arg(file.absoluteFilePath()));

        // Two source aliases can have distinct counterparts when asset copying
        // is disabled. Validate each destination path separately in that case.
        const auto key = copy ? from : file.absoluteFilePath();
        if (!copies_.contains(key)) {
            QByteArray hash;
            QString relative = source_.relativeFilePath(file.absoluteFilePath());
            if (relative.startsWith("../") || relative.contains(':') || relative.contains(QChar::Null) ||
                QDir::isAbsolutePath(relative) || relative.endsWith('.') || relative.endsWith(' '))
                return fail(tr("Invalid project file path: %1").arg(path));
            if (!copy) {
                hash = digest(from);
                if (hash.isEmpty()) return fail(tr("Cannot read %1.").arg(from));
                const QFileInfo existing(target_, relative);
                if (!existing.isFile() || !inside(target_, existing.canonicalFilePath()) ||
                    digest(existing.absoluteFilePath()) != hash)
                    return fail(tr("Select Asset catalog and files to copy %1.").arg(relative));
            } else {
                if (!relative.startsWith("Assets/", Qt::CaseInsensitive))
                    relative.prepend("Assets/Cloned/");
                const auto parent = QFileInfo(relative).path();
                if (!ensure_directory(parent))
                    return fail(tr("Cannot safely create the asset folder %1.").arg(parent));
                const auto name = QFileInfo(relative).fileName();
                for (int n = 2; ; ++n) {
                    const QFileInfo dest(target_, relative);
                    if (!dest.exists() && !dest.isSymbolicLink() && !reserved_.contains(relative.toCaseFolded())) break;
                    relative = parent + "/" + QString::number(n) + "_" + name;
                }
                const auto to = target_.absoluteFilePath(relative);
                if (!copy_file(from, to, hash)) return false;
                reserved_.insert(relative.toCaseFolded());
            }
            copies_.insert(key, {relative, hash});
        }
        const auto item = copies_.value(key);
        // The Qt importer stores SHA-256. Legacy fingerprints may describe
        // decoded data, so always verify the actual file copy independently.
        auto recorded = QByteArray::fromStdString(expected).toLower();
        const bool sha = recorded.startsWith("sha256:");
        if (sha) recorded.remove(0, 7);
        if (((sha || recorded.size() == 64) && recorded != item.sha256) ||
            (recorded.startsWith("fnv1a64:") && !matches_fnv(from, recorded.mid(8))))
            return fail(tr("The file has changed since import: %1").arg(from));
        result = item.relative;
        return true;
    }

    // Keep IDs where possible. On a collision don't take an ID belonging
    // to a later source record, even when IDs are sparse or include UINT64_MAX.
    struct Ids {
        std::unordered_set<Id> taken, incoming;
        Id next = 1;
        Ids(const auto& existing, const auto& source) {
            for (const auto& item : existing) taken.insert(item.id);
            for (const auto& item : source) incoming.insert(item.id);
        }
        Id allocate(Id requested) {
            if (taken.insert(requested).second) return requested;
            while (taken.contains(next) || incoming.contains(next)) ++next;
            taken.insert(next);
            return next++;
        }
    };

public:
    ProjectClone(const QString& from, const QString& to) : source_(from), target_(to) {}
    ProjectClone(const ProjectClone&) = delete;
    ProjectClone& operator=(const ProjectClone&) = delete;
    ~ProjectClone() {
        for (const auto& path : created_) QFile::remove(path);
        for (const auto& dir : directories_) QDir().rmdir(dir);
    }
    void commit() { created_.clear(); directories_.clear(); }
    QString error() const { return error_; }

    bool merge(const Session& source, Session& dest, bool stage, bool timeline, bool files) {
        if (!source_.exists() || !target_.exists()) return fail(tr("A project folder is unavailable."));
        if (files) {
            Ids ids(dest.assets().records(), source.assets().records());
            // Missing target files and dangling references still own their names and IDs.
            for (const auto& record : dest.assets().records())
                reserved_.insert(QString::fromStdString(record.relative_source).replace('\\', '/').toCaseFolded());
            for (const auto& cue : dest.dialogue().cues()) ids.taken.insert(cue.voice_asset_id);
            for (const auto& scene : dest.video_scenes().scenes()) {
                ids.taken.insert(scene.source_video_asset_id);
                reserved_.insert(QString::fromStdString(scene.thumbnail_relative_path).replace('\\', '/').toCaseFolded());
            }
            for (const auto& layer : dest.stage_config().layers) {
                if (layer.path.empty()) continue;
                auto path = QString::fromStdWString(layer.path).replace('\\', '/');
                reserved_.insert(target_.relativeFilePath(path).toCaseFolded());
            }
            for (auto record : source.assets().records()) {
                QString path;
                if (!transfer_relative(record.relative_source, true, path, record.content_hash)) return false;
                record.relative_source = path.toStdString();
                const auto old = record.id;
                record.id = ids.allocate(old);
                record.engine = dest.setup().engine;
                if (!dest.add_asset(record)) return fail(tr("Cannot register %1.").arg(path));
                assets_.emplace(old, record.id);
            }
        }
        if (stage) {
            auto config = source.stage_config();
            for (auto& layer : config.layers) {
                if (layer.path.empty()) continue;
                QString path;
                if (!transfer(QString::fromStdWString(layer.path), files, path)) return false;
                layer.path = target_.absoluteFilePath(path).toStdWString();
            }
            if (!dest.restore_stage_state(source.stage_objects(), source.stage_checkpoints()) ||
                !dest.restore_stage_config(config)) return fail(tr("The stage could not be cloned."));
        }
        if (!timeline) return true;

        auto remap = [&](Id& id, std::optional<Kind> kind = {}) {
            const auto* record = source.assets().find(id);
            if (!record || record->state != sim_make::AssetState::Imported || (kind && record->kind != *kind))
                return fail(tr("Invalid source asset %1.").arg(id));
            if (!files && !assets_.contains(id)) {
                // Matching numbers alone never establish file identity.
                const auto* existing = dest.assets().find(id);
                if (!existing || existing->state != sim_make::AssetState::Imported ||
                    existing->kind != record->kind || existing->relative_source != record->relative_source)
                    return fail(tr("Select Asset catalog and files to copy asset %1.").arg(id));
                QString path;
                if (!transfer_relative(record->relative_source, false, path, record->content_hash) ||
                    !transfer_relative(record->relative_source, false, path, existing->content_hash)) return false;
                assets_.emplace(id, id);
            }
            id = assets_.at(id);
            return true;
        };

        Ids clips(dest.media_timeline().clips(), source.media_timeline().clips());
        for (auto clip : source.media_timeline().clips()) {
            if (clip.asset_id && !remap(clip.asset_id)) return false;
            clip.id = clips.allocate(clip.id);
            if (!dest.add_media_clip(clip)) return fail(tr("Cannot add clip %1.").arg(clip.id));
        }
        Ids cues(dest.dialogue().cues(), source.dialogue().cues());
        for (auto cue : source.dialogue().cues()) {
            if (cue.voice_asset_id && !remap(cue.voice_asset_id, Kind::Audio)) return false;
            cue.id = cues.allocate(cue.id);
            if (dest.dialogue().size() >= sim_make::kMaxDialogueCues || !dest.dialogue().add(cue))
                return fail(tr("Cannot add dialogue line %1.").arg(cue.id));
        }
        Ids scenes(dest.video_scenes().scenes(), source.video_scenes().scenes());
        for (auto scene : source.video_scenes().scenes()) {
            if (!remap(scene.source_video_asset_id, Kind::Video)) return false;
            scene.id = scenes.allocate(scene.id);
            if (!scene.thumbnail_relative_path.empty()) {
                QString path;
                if (!transfer_relative(scene.thumbnail_relative_path, files, path)) return false;
                scene.thumbnail_relative_path = path.toStdString();
            }
            if (!dest.video_scenes().add(scene)) return fail(tr("Cannot add video scene %1.").arg(scene.id));
        }
        return true;
    }
};
} // namespace mtb::editor
