#pragma once
#include "editor_document.hpp"
#include "clone_file_integrity.hpp"
#include <QDateTime>
#include <QFileInfo>

namespace mtb::editor {

// The document can be closed, or its asset IDs reused, while the worker is
// looking for cuts. Compare the resolved file as well as the catalog entry.
struct CloneVideoSource {
    QString project;
    std::filesystem::path file;
    std::string hash;
    qint64 bytes = 0;
    QDateTime modified;

    static CloneVideoSource read(const EditorDocument& doc, std::uint64_t asset) {
        const auto source = doc.session().resolve_video_source(to_path(doc.folder()), asset);
        if (!source) return {};
        const QFileInfo info(from_path(source.absolute_path));
        return {doc.path(), source.absolute_path, doc.session().assets().find(asset)->content_hash,
                info.size(), info.lastModified()};
    }

    // Read on the worker. Timestamps and sizes can survive a replacement.
    bool content_matches() const {
        if (file.empty()) return false;
        const auto path = from_path(file);
        return clone_files::matches(path, clone_files::digest(path), hash);
    }

    bool operator==(const CloneVideoSource&) const = default;
};
}
