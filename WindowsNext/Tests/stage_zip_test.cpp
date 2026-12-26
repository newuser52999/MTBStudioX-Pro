#include "../Source/Core/stage_zip.hpp"

#include <chrono>
#include <sstream>
#include <string>

int main()
{
    namespace fs = std::filesystem;

    const auto root = fs::temp_directory_path() /
        ("mtb_zip_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));

    if (!fs::create_directory(root)) {
        return 1;
    }

    struct Cleanup {
        fs::path path;
        ~Cleanup()
        {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{root};

    {
        std::ofstream file(root / "a.txt", std::ios::binary);
        file << "123456789";
        if (!file) {
            return 2;
        }
    }

    std::ostringstream out(std::ios::binary | std::ios::out);
    if (!mtb::stage::write_stage_zip(root, out)) {
        return 3;
    }

    const auto archive = out.str();
    const auto read = [&archive](std::size_t position, unsigned byte_count) {
        std::uint32_t value = 0;
        for (unsigned i = 0; i < byte_count; ++i) {
            value |= static_cast<std::uint32_t>(
                static_cast<unsigned char>(archive.at(position + i))) << (8U * i);
        }
        return value;
    };

    if (archive.size() != 117U) {
        return 4;
    }
    if (read(0, 4) != 0x04034b50U ||
        read(14, 4) != 0xcbf43926U ||
        read(18, 4) != 9U ||
        archive.substr(35, 9) != "123456789") {
        return 5;
    }
    if (read(44, 4) != 0x02014b50U ||
        read(60, 4) != 0xcbf43926U ||
        read(86, 4) != 0U) {
        return 6;
    }
    if (read(95, 4) != 0x06054b50U ||
        read(105, 2) != 1U ||
        read(107, 4) != 51U ||
        read(111, 4) != 44U) {
        return 7;
    }

    std::ostringstream bad;
    if (mtb::stage::write_stage_zip(root / "missing", bad)) {
        return 8;
    }

    // Regression: UTF-8 path encoding must remain correct with both
    // pre-C++20 char paths and C++20 char8_t filesystem APIs.
    const auto unicode_root = root / "unicode";
    if (!fs::create_directory(unicode_root)) {
        return 9;
    }

    const std::string utf8_name = "caf\xc3\xa9.txt";
    {
        std::ofstream file(unicode_root / mtb::utf8_path(utf8_name),
                           std::ios::binary);
        file << "utf8";
        if (!file) {
            return 10;
        }
    }

    std::ostringstream unicode_out(std::ios::binary | std::ios::out);
    if (!mtb::stage::write_stage_zip(unicode_root, unicode_out)) {
        return 11;
    }

    const auto unicode_archive = unicode_out.str();
    const auto read_unicode = [&unicode_archive](
        std::size_t position, unsigned byte_count) {
        std::uint32_t value = 0;
        for (unsigned i = 0; i < byte_count; ++i) {
            value |= static_cast<std::uint32_t>(
                static_cast<unsigned char>(
                    unicode_archive.at(position + i))) << (8U * i);
        }
        return value;
    };

    if (read_unicode(0, 4) != 0x04034b50U ||
        read_unicode(6, 2) != 0x0800U ||
        read_unicode(26, 2) != utf8_name.size() ||
        unicode_archive.substr(30, utf8_name.size()) != utf8_name) {
        return 12;
    }

    return 0;
}
