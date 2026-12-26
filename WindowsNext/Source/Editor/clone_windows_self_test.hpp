#pragma once
// Shared by the Windows packaged editor self-test and editor_clone_test.
// Only touch disposable projects, even when the editor has a live project.
#ifdef _WIN32
#include "editor_document.hpp"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <windows.h>

namespace mtb::editor {

inline bool clone_windows_self_test(QString& log) {
    QTemporaryDir temp;
    EditorDocument source, target;
    auto fail = [&](const QString& step) {
        log += QStringLiteral("Clone file test failed at %1. %2 %3\n")
            .arg(step, source.last_error(), target.last_error());
        return false;
    };
    auto write = [](const QString& path, const QByteArray& bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly | QIODevice::NewOnly) &&
               file.write(bytes) == bytes.size() && file.flush();
    };
    auto read = [](const QString& path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
    };

    if (!temp.isValid()) return fail("temporary directory");
    NewProjectSpec spec;
    spec.parent_folder = temp.path();
    spec.name = QStringLiteral("Caf\u00e9 \u533a");
    if (!source.create(spec)) return fail("source");
    spec.name = "Target";
    if (!target.create(spec)) return fail("target");

    const auto wav = temp.filePath(QStringLiteral("\u8a71.wav"));
    const QByteArray bytes(300000, 'x'); // span multiple copy buffers
    std::uint64_t id = 0;
    if (!write(wav, bytes) || !source.import_asset(wav, sim_make::AssetKind::Audio, &id) ||
        !source.session().add_media_clip({1, 1, id, sim_make::MediaClipKind::Audio, 0, 0, 100, {}}) ||
        !source.save()) return fail("import");

    const QDir audio(target.folder() + "/Assets/Audio");
    const auto occupied = audio.filePath(QStringLiteral("\u8a71.WAV"));
    if (!QDir().mkpath(audio.path()) || !write(occupied, "original") ||
        !target.clone_from(source.path(), false, false, true, true) ||
        !target.save() || !target.open(target.path(), false) ||
        read(from_path(target.session().media_timeline().wav_path(id))) != bytes ||
        read(occupied) != "original") return fail("case collision and reopen");

    const auto before = target.snapshot();
    const auto files = audio.entryList(QDir::Files);
    auto unchanged = [&] {
        return !target.dirty() && target.snapshot() == before &&
               QDir(audio.path()).entryList(QDir::Files) == files;
    };
    auto missing = *source.session().assets().find(id);
    const auto path = to_path(source.absolute_asset_path(missing));
    HANDLE lock = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (lock == INVALID_HANDLE_VALUE) return fail("exclusive lock");
    const bool copied = target.clone_from(source.path(), false, false, true, true);
    CloseHandle(lock);
    if (copied || !unchanged()) return fail("locked source");

    // A later missing asset must roll back the earlier copy, even if its
    // source is read-only. Never change the source permissions to clean up.
    missing.id = id + 1;
    missing.relative_source = "Assets/Audio/missing.wav";
    missing.content_hash.clear();
    const DWORD attrs = GetFileAttributesW(path.c_str());
    if (!source.session().add_asset(missing) || !source.save() ||
        attrs == INVALID_FILE_ATTRIBUTES || !SetFileAttributesW(path.c_str(), attrs | FILE_ATTRIBUTE_READONLY))
        return fail("read-only fixture");
    const bool accepted = target.clone_from(source.path(), false, false, true, true);
    const auto after = GetFileAttributesW(path.c_str());
    if (!SetFileAttributesW(path.c_str(), attrs) || after != (attrs | FILE_ATTRIBUTE_READONLY) ||
        accepted || !target.last_error().contains("missing.wav") || !unchanged())
        return fail("read-only rollback");

    log += "Clone files passed (Unicode, case collision, exclusive lock, read-only rollback)\n";
    return true;
}
} // namespace mtb::editor
#endif
