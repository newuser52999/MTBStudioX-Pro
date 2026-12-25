#pragma once
#include <QCryptographicHash>
#include <QFile>
#include <string>

namespace mtb::editor::clone_files {

inline QByteArray digest(const QString& path) {
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file) || file.error() != QFile::NoError)
        return {};
    return hash.result().toHex();
}

// Native imports use either hexadecimal or decimal FNV-1a. The voice
// store hashes the float samples after its fixed 44-byte WAV header.
inline bool matches_fnv(const QString& path, const QByteArray& expected) {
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

// A legacy project may not have a fingerprint. When one of the supported
// fingerprints is present, a matching path alone never authorizes reuse.
inline bool matches(const QString& path, const QByteArray& sha256, const std::string& expected) {
    if (sha256.isEmpty()) return false;
    auto recorded = QByteArray::fromStdString(expected).toLower();
    if (recorded.startsWith("sha256:")) return recorded.mid(7) == sha256;
    if (recorded.startsWith("fnv1a64:")) return matches_fnv(path, recorded.mid(8));
    return recorded.size() != 64 || recorded == sha256;
}

} // namespace mtb::editor::clone_files
