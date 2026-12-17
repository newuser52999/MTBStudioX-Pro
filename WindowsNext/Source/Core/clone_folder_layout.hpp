#pragma once
#include <filesystem>
#include <stdexcept>
#include <utility>

namespace mtb::clone {
// Pure layout contract; filesystem adapters must enforce containment,
// reject symlinks/reparse points and publish outputs without overwrites.
class CloneFolderLayout final {
public:
    explicit CloneFolderLayout(std::filesystem::path project_root)
        : root_(std::move(project_root)) {
        if (root_.empty() || !root_.is_absolute())
            throw std::invalid_argument("Absolute project root required");
        root_ = root_.lexically_normal() / "CloneMode";
    }
    [[nodiscard]] std::filesystem::path source_data() const {
        return root_ / "SourceData";
    }
    [[nodiscard]] std::filesystem::path working_data() const {
        return root_ / "WorkingData";
    }
    [[nodiscard]] std::filesystem::path new_clone() const {
        return root_ / "NewClone";
    }
    [[nodiscard]] std::filesystem::path reports() const {
        return root_ / "Reports";
    }
private:
    std::filesystem::path root_;
};
} // namespace mtb::clone
