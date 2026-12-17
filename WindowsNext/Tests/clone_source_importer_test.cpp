#include "../Source/Core/clone_source_importer.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <vector>

using namespace mtb::clone;

int main()
{
    const std::vector<ImportCandidate> files{
        {"game/src/main.cpp", 4096U, true, false},
        {"game/assets/hero.glb", 8192U, true, false},
        {"game/audio/theme.wav", 16384U, true, false},
        {"game/video/intro.mp4", 32768U, true, false},
        {"game/stage/forest.png", 2048U, true, false},
        {"game/readme.md", 512U, true, false},
        {"game/data/custom.bin", 128U, true, false}
    };

    const auto plan = CloneSourceImporter::plan(files);
    assert(plan);
    assert(plan.files.size() == files.size());
    assert(plan.total_bytes == 64128U);
    assert(plan.files[0].kind == ImportedFileKind::SourceCode);
    assert(plan.files[1].kind == ImportedFileKind::ThreeDModel);
    assert(plan.files[2].kind == ImportedFileKind::Audio);
    assert(plan.files[3].kind == ImportedFileKind::Video);
    assert(plan.files[4].kind == ImportedFileKind::StageOrImage);
    assert(plan.files[5].kind == ImportedFileKind::Document);
    assert(plan.files[6].kind == ImportedFileKind::Unknown);

    assert(CloneSourceImporter::validate_relative_path("assets/model.glb") ==
           ImportError::None);
    assert(CloneSourceImporter::validate_relative_path("../secret.txt") ==
           ImportError::TraversalPath);
    assert(CloneSourceImporter::validate_relative_path("assets/../../secret") ==
           ImportError::TraversalPath);
    assert(CloneSourceImporter::validate_relative_path("C:/secret.txt") ==
           ImportError::AbsolutePath);
    assert(CloneSourceImporter::validate_relative_path("/etc/passwd") ==
           ImportError::AbsolutePath);
    assert(CloneSourceImporter::validate_relative_path("assets\\..\\secret") ==
           ImportError::TraversalPath);
    assert(CloneSourceImporter::validate_relative_path("assets//model.glb") ==
           ImportError::InvalidPathCharacter);
    assert(CloneSourceImporter::validate_relative_path("assets/model?.glb") ==
           ImportError::InvalidPathCharacter);

    for (const auto* invalid : {"NUL.txt", "assets/COM1.bin",
                                "assets/dir. /model.glb", "assets/file. ",
                                "assets/PRN", "assets/LPT9.txt"}) {
        assert(CloneSourceImporter::validate_relative_path(invalid) ==
               ImportError::InvalidPathCharacter);
    }
    const std::vector<ImportCandidate> conflict{
        {"assets/model", 1U, true, false},
        {"ASSETS/model/mesh.glb", 2U, true, false}};
    const auto rejected = CloneSourceImporter::plan(conflict);
    assert(rejected.error == ImportError::DuplicatePath);
    assert(rejected.files.empty() && rejected.total_bytes == 0U);
    auto reverse = conflict;
    std::reverse(reverse.begin(), reverse.end());
    assert(CloneSourceImporter::plan(reverse).error ==
           ImportError::DuplicatePath);

    auto duplicate = files;
    duplicate.push_back({"GAME\\SRC\\MAIN.CPP", 1U, true, false});
    assert(CloneSourceImporter::plan(duplicate).error ==
           ImportError::DuplicatePath);

    auto unauthorised = files;
    unauthorised[0].user_authorised = false;
    assert(CloneSourceImporter::plan(unauthorised).error ==
           ImportError::UnauthorisedSource);

    auto symlink = files;
    symlink[0].symbolic_link = true;
    assert(CloneSourceImporter::plan(symlink).error ==
           ImportError::SymbolicLinkRejected);

    ImportPolicy limits;
    limits.max_files = 2U;
    assert(CloneSourceImporter::plan(files, limits).error ==
           ImportError::TooManyFiles);

    limits = {};
    limits.max_file_bytes = 100U;
    assert(CloneSourceImporter::plan(files, limits).error ==
           ImportError::FileTooLarge);

    limits = {};
    limits.max_total_bytes = 100U;
    assert(CloneSourceImporter::plan(files, limits).error ==
           ImportError::BatchTooLarge);

    assert(CloneSourceImporter::plan({}).error == ImportError::EmptyBatch);
    assert(CloneSourceImporter::validate_relative_path("") ==
           ImportError::EmptyPath);

    ImportPolicy permissive;
    permissive.require_authorisation = false;
    permissive.reject_symbolic_links = false;
    auto untrusted = files;
    untrusted[0].user_authorised = false;
    untrusted[0].symbolic_link = true;
    const auto allowed_by_policy =
        CloneSourceImporter::plan(untrusted, permissive);
    assert(allowed_by_policy);

    return 0;
}
