// Exercise the actual Qt document and project files, including in Release.
#include "../../Source/Editor/clone_video_source.hpp"
#include "../../Source/Editor/clone_windows_self_test.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>

using namespace mtb;
using namespace mtb::editor;
using namespace mtb::sim_make;

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed line " << __LINE__ << ": " #expr "\n" \
    << doc.last_error().toStdString() << '\n'; return 1; } } while (false)

static bool write_file(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush();
}
static QByteArray read_file(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir root;
    EditorDocument doc, source;
    CHECK(root.isValid());
#ifdef _WIN32
    QString log;
    const bool ok = clone_windows_self_test(log);
    std::cout << log.toStdString();
    CHECK(ok);
#endif
    NewProjectSpec spec;
    spec.parent_folder = root.path();
    spec.name = "Original";
    CHECK(source.create(spec));
    spec.name = "Target";
    CHECK(doc.create(spec));
    const auto wav = root.filePath("line.wav");
    std::uint64_t id = 0;
    CHECK(write_file(wav, "source") && source.import_asset(wav, AssetKind::Audio, &id) && id == 1);
    CHECK(write_file(wav, "target") && doc.import_asset(wav, AssetKind::Audio, &id) && id == 1);
    const auto original = doc.absolute_asset_path(*doc.session().assets().find(1));
    for (auto* project : {&source, &doc}) {
        CHECK(project->session().add_media_clip({1, 1, 1, MediaClipKind::Audio, 0, 0, 1000, {}}));
        CHECK(project->session().dialogue().add({1, 0, 500, project->name().toStdString(), "en", 1}));
        CHECK(project->save());
    }
    CHECK(doc.clone_from(source.path(), true, true, true, true));
    CHECK(doc.session().assets().records().size() == 2);
    CHECK(read_file(original) == "target");
    CHECK(doc.session().media_timeline().size() == 2 && doc.session().dialogue().size() == 2);
    const auto* clip = doc.session().media_timeline().find(2);
    CHECK(clip && clip->asset_id != 1);
    CHECK(doc.session().dialogue().find(2) && doc.session().dialogue().find(2)->voice_asset_id == clip->asset_id);
    CHECK(read_file(from_path(doc.session().media_timeline().wav_path(clip->asset_id))) == "source");
    doc.undo_stack()->undo();
    CHECK(!doc.dirty() && doc.session().assets().records().size() == 1);
    CHECK(doc.session().dialogue().size() == 1 && read_file(original) == "target");
    doc.undo_stack()->redo();
    CHECK(doc.dirty() && doc.session().media_timeline().size() == 2);
    CHECK(doc.save() && doc.open(doc.path(), false));
    CHECK(read_file(from_path(doc.session().media_timeline().wav_path(2))) == "source");

    // ID, kind and relative name all match, but the target WAV is different.
    const auto before = doc.snapshot();
    CHECK(!doc.clone_from(source.path(), false, false, true, false));
    CHECK(doc.snapshot() == before && !doc.dirty() && !doc.undo_stack()->canUndo());
    CHECK(doc.last_error().contains("line.wav"));

    const auto video = root.filePath("movie.mp4");
    const auto image = root.filePath("layer.png");
    CHECK(write_file(video, "video") && source.import_asset(video, AssetKind::Video, &id) && id == 2);
    CHECK(write_file(image, "picture") && source.import_asset(image, AssetKind::Background, &id) && id == 3);
    const auto layer = source.absolute_asset_path(*source.session().assets().find(3));
    auto stage = source.session().stage_config();
    stage.layers[0].path = layer.toStdWString();
    stage.layers[1].path = L"Assets/Backgrounds/layer.png";
    CHECK(source.session().update_stage_config(stage));
    CHECK(source.session().video_scenes().add({1, 2, 0, 100, 0, "Shot", "Assets/Backgrounds/layer.png"}));
    CHECK(source.session().add_media_clip({2, 2, 2, MediaClipKind::Video, 0, 0, 100, {}}));
    CHECK(source.session().add_media_clip({3, 3, 0, MediaClipKind::Subtitle, 0, 0, 100, "Hi"}));
    CHECK(source.save());

    // Roll back even when previous files copied successfully. A matching
    // destination file must never hide missing or altered source data.
    const auto occupied = doc.folder() + "/Assets/Backgrounds/layer.png";
    CHECK(QDir().mkpath(QFileInfo(occupied).absolutePath()) && write_file(occupied, "occupied"));
    const auto videoTarget = doc.folder() + "/Assets/Videos/movie.mp4";
    CHECK(QFile::remove(layer));
    CHECK(!doc.clone_from(source.path(), true, false, true, true));
    CHECK(doc.snapshot() == before && !doc.dirty() && !QFileInfo::exists(videoTarget));
    CHECK(QDir(doc.folder() + "/Assets/Audio").entryList(QDir::Files).size() == 2);
    CHECK(write_file(layer, "changed") && !doc.clone_from(source.path(), true, false, true, true));
    CHECK(doc.snapshot() == before && !QFileInfo::exists(videoTarget));
    CHECK(read_file(occupied) == "occupied" && write_file(layer, "picture"));

    // An ID that exists in the destination cannot fill a dangling source reference.
    CHECK(source.session().dialogue().add({2, 0, 100, "invalid", "en", 2}) && source.save());
    CHECK(!doc.clone_from(source.path(), false, false, true, true) && doc.snapshot() == before);
    CHECK(source.session().dialogue().remove(2) && source.save());
    CHECK(!QFileInfo::exists(videoTarget));

    // Check both an escaping source link and a redirected destination directory.
    std::error_code ec;
    CHECK(QFile::rename(layer, layer + ".old"));
    std::filesystem::create_symlink(to_path(image), to_path(layer), ec);
    if (!ec) {
        CHECK(!doc.clone_from(source.path(), true, false, true, true));
        CHECK(QFile::remove(layer));
    }
    CHECK(QFile::rename(layer + ".old", layer));
    const auto external = root.filePath("external");
    CHECK(QDir().mkdir(external));
    std::filesystem::create_directory_symlink(to_path(external), to_path(doc.folder() + "/Assets/Videos"), ec);
    if (!ec) {
        CHECK(!doc.clone_from(source.path(), true, false, true, true));
        CHECK(!QFileInfo::exists(external + "/movie.mp4") && doc.snapshot() == before);
        CHECK(std::filesystem::remove(to_path(doc.folder() + "/Assets/Videos")));
    }

    CHECK(source.session().assets().set_import_result(1, AssetState::Imported, "fnv1a64:0000000000000000"));
    CHECK(source.save() && !doc.clone_from(source.path(), false, false, false, true));
    CHECK(doc.snapshot() == before);
    CHECK(source.session().assets().set_import_result(1, AssetState::Imported, "fnv1a64:76dbdc228f782db8"));
    CHECK(source.save() && doc.clone_from(source.path(), true, true, true, true));
    CHECK(doc.save() && doc.open(doc.path(), false));
    const auto& session = doc.session();
    const auto* shot = session.video_scenes().find(1);
    CHECK(shot && shot->source_video_asset_id != 2);
    const auto* movie = session.assets().find(shot->source_video_asset_id);
    CHECK(movie && movie->kind == AssetKind::Video && read_file(doc.absolute_asset_path(*movie)) == "video");
    CHECK(session.media_timeline().find(2) && session.media_timeline().find(2)->asset_id == 2);
    CHECK(session.media_timeline().find(3) && session.media_timeline().find(3)->asset_id == 0);
    CHECK(session.media_timeline().find(5) && session.media_timeline().find(5)->asset_id == movie->id);
    const auto clonedLayer = QString::fromStdWString(session.stage_config().layers[0].path);
    CHECK(clonedLayer == QString::fromStdWString(session.stage_config().layers[1].path));
    CHECK(session.assets().find(3) && clonedLayer == doc.absolute_asset_path(*session.assets().find(3)));
    CHECK(clonedLayer == QDir(doc.folder()).filePath(QString::fromStdString(shot->thumbnail_relative_path)));
    CHECK(read_file(clonedLayer) == "picture" && read_file(occupied) == "occupied");

    const auto merged = doc.path();

    // The wizard and Duplicate both create independent, reopenable projects.
    spec.name = "Wizard";
    spec.input = InputSource::Clone;
    spec.input_path = source.path();
    CHECK(doc.create(spec));
    CHECK(doc.session().assets().records().size() == 3 && doc.session().video_scenes().find(1));
    // Equal files at the same path are insufficient when they disagree with
    // the catalog. Stage layers and thumbnails store paths instead of IDs.
    const auto wizardLayer = doc.absolute_asset_path(*doc.session().assets().find(3));
    const auto partialBefore = doc.snapshot();
    CHECK(write_file(layer, "altered") && write_file(wizardLayer, "altered"));
    CHECK(!doc.clone_from(source.path(), true, false, false, false));
    CHECK(doc.last_error().contains("layer.png"));
    CHECK(!doc.clone_from(source.path(), false, false, true, false));
    CHECK(doc.last_error().contains("layer.png"));
    CHECK(doc.snapshot() == partialBefore && !doc.dirty() && !doc.undo_stack()->canUndo());
    CHECK(write_file(layer, "picture") && write_file(wizardLayer, "picture"));
    const auto fingerprint = doc.session().assets().find(3)->content_hash;
    CHECK(doc.session().assets().set_import_result(3, AssetState::Imported, std::string(64, '0')));
    CHECK(!doc.clone_from(source.path(), true, false, false, false));
    CHECK(doc.last_error().contains(wizardLayer));
    CHECK(doc.session().assets().set_import_result(3, AssetState::Imported, fingerprint));
    CHECK(doc.snapshot() == partialBefore && !doc.dirty() && !doc.undo_stack()->canUndo());
    CHECK(doc.clone_from(source.path(), true, false, false, false));
    CHECK(QString::fromStdWString(doc.session().stage_config().layers[0].path) == wizardLayer);
    CHECK(doc.clone_from(source.path(), false, false, true, false));
    CHECK(doc.session().video_scenes().find(2) && doc.session().video_scenes().find(2)->source_video_asset_id == 2);
    CHECK(doc.session().assets().records().size() == 3);
#ifndef _WIN32
    // A Windows catalog can have backslash separators. The timeline on
    // POSIX would interpret these as literal characters in the filename.
    const auto windowsPath = R"(Assets\Audio\line.wav)";
    CHECK(source.session().assets().rename(1, "line", windowsPath) && source.save());
    CHECK(doc.session().assets().rename(1, "line", windowsPath));
    const auto windowsBefore = doc.snapshot();
    CHECK(!doc.clone_from(source.path(), false, false, true, false));
    CHECK(doc.snapshot() == windowsBefore && doc.last_error().contains("line.wav"));
    CHECK(doc.session().assets().rename(1, "line", "Assets/Audio/line.wav"));
    CHECK(source.session().assets().rename(1, "line", "Assets/Audio/line.wav") && source.save());
#endif
    // A scan finishing after a project switch or file replacement must
    // not treat the same numeric video ID as proof of identity.
    const auto scan = CloneVideoSource::read(doc, 2);
    CHECK(!scan.file.empty() && scan == CloneVideoSource::read(doc, 2));
    CHECK(scan != CloneVideoSource::read(source, 2));
    CHECK(scan.content_matches() && write_file(from_path(scan.file), "other"));
    QFile replacement(from_path(scan.file));
    CHECK(replacement.open(QIODevice::ReadWrite | QIODevice::ExistingOnly));
    CHECK(replacement.setFileTime(scan.modified, QFileDevice::FileModificationTime));
    replacement.close();
    CHECK(!scan.content_matches());
    CHECK(scan == CloneVideoSource::read(doc, 2));
    CHECK(write_file(from_path(scan.file), "new video") && scan != CloneVideoSource::read(doc, 2));
    CHECK(write_file(from_path(scan.file), "video") && scan.content_matches());
    const auto wizard = doc.folder();
    const auto path = doc.path();
    const auto snapshot = doc.snapshot();
    CHECK(!doc.duplicate_to(path) && doc.path() == path && doc.snapshot() == snapshot && doc.dirty());
    const auto duplicate = root.filePath("Copy/Copy.mtbx");
    CHECK(QDir().mkpath(root.filePath("Copy/Assets/Audio")));
    const auto collision = root.filePath("Copy/Assets/Audio/line.wav");
    CHECK(write_file(collision, "unrelated"));
    CHECK(doc.duplicate_to(duplicate) && !doc.dirty() && !doc.undo_stack()->canUndo());
    CHECK(read_file(from_path(doc.session().media_timeline().wav_path(1))) == "source");
    CHECK(QDir().rename(source.folder(), source.folder() + "-moved"));
    for (const auto& project : {path, merged, duplicate}) {
        CHECK(doc.open(project, false));
        const auto& reopened = doc.session();
        const auto* scene = reopened.video_scenes().find(1);
        CHECK(scene && reopened.assets().find(scene->source_video_asset_id));
        CHECK(read_file(doc.absolute_asset_path(*reopened.assets().find(scene->source_video_asset_id))) == "video");
        const auto* voice = reopened.dialogue().find(project == merged ? 2 : 1);
        CHECK(voice && read_file(from_path(reopened.media_timeline().wav_path(voice->voice_asset_id))) == "source");
        CHECK(read_file(QDir(doc.folder()).filePath(QString::fromStdString(scene->thumbnail_relative_path))) == "picture");
        CHECK(read_file(QString::fromStdWString(reopened.stage_config().layers[0].path)) == "picture");
    }
    CHECK(QDir().rename(wizard, wizard + "-moved"));
    CHECK(doc.open(duplicate, false));
    CHECK(doc.session().video_scenes().scenes().size() == 2);
    CHECK(read_file(QString::fromStdWString(doc.session().stage_config().layers[0].path)) == "picture");
    CHECK(read_file(from_path(doc.session().media_timeline().wav_path(1))) == "source");
    CHECK(read_file(collision) == "unrelated");

    // A missing second source must not be satisfied by the first file's
    // collision rename during a same-folder duplicate.
    auto missing = *doc.session().assets().find(2);
    missing.id = 99;
    missing.relative_source = "Assets/Videos/2_movie.mp4";
    missing.content_hash.clear();
    CHECK(doc.session().add_asset(missing));
    CHECK(!doc.duplicate_to(root.filePath("Copy/Sibling.mtbx")));
    CHECK(!QFileInfo::exists(root.filePath("Copy/Assets/Videos/2_movie.mp4")));
    CHECK(doc.session().assets().remove(99));

    const auto intact = doc.snapshot();
    spec.name = "Broken";
    CHECK(!doc.create(spec) && doc.snapshot() == intact && doc.path() == duplicate);
    CHECK(!QFileInfo::exists(root.filePath("Broken/Broken.mtbx")));
    CHECK(QFile::remove(doc.absolute_asset_path(*doc.session().assets().find(3))));
    const auto failed = root.filePath("Broken/Failed.mtbx");
    CHECK(!doc.duplicate_to(failed) && doc.path() == duplicate && doc.snapshot() == intact);
    CHECK(!QFileInfo::exists(failed) && !QFileInfo::exists(failed + ".editor.json"));
    CHECK(!QFileInfo::exists(root.filePath("Broken/Assets")));
    return 0;
}
