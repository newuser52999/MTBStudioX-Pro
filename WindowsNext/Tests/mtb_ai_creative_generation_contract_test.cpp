#include "../Source/Core/mtb_ai_creative_generation_contract.hpp"

static mtb::ai::creative::GenerationJob make_job() {
    using namespace mtb::ai::creative;
    GenerationJob job;
    job.job_id = "GEN-001";
    job.project_id = "MTB-Project";
    job.source_revision = "rev-creative";
    job.studio = Studio::Asset3D;
    job.output = OutputKind::Character;
    job.mode = GenerationMode::Hybrid;
    job.deterministic_seed = 123456;
    job.budget = {512u * 1024u * 1024u, 64u * 1024u * 1024u, 300, 4};
    job.constraints.push_back({"target", "humanoid character"});
    job.backends.push_back({BackendKind::NativeAlgorithm, "MTBProceduralCharacter", "1", "Project", true});
    job.backends.push_back({BackendKind::LocalModel, "LocalCharacterModel", "2", "Apache-2.0", true});
    return job;
}

int main() {
    using namespace mtb::ai::creative;
    auto job = make_job();
    std::vector<std::string> errors;
    if (!GenerationContract::validate_job(job, errors) || !errors.empty()) return 1;

    auto external = job;
    external.backends.push_back({BackendKind::ExternalService, "RemoteModel", "1", "Commercial", false});
    if (GenerationContract::validate_job(external, errors)) return 2;
    external.backends.back().user_approved = true;
    external.internet_permitted = true;
    if (GenerationContract::validate_job(external, errors)) return 3;
    external.external_data_upload_permitted = true;
    if (!GenerationContract::validate_job(external, errors)) return 4;

    auto incomplete_hybrid = job;
    incomplete_hybrid.backends.pop_back();
    if (GenerationContract::validate_job(incomplete_hybrid, errors)) return 16;

    auto native_only = job;
    native_only.mode = GenerationMode::LocalNative;
    native_only.backends.resize(1);
    if (!GenerationContract::validate_job(native_only, errors)) return 5;
    native_only.backends.push_back(job.backends.back());
    if (GenerationContract::validate_job(native_only, errors)) return 6;

    auto local_only = job;
    local_only.mode = GenerationMode::LocalAI;
    local_only.backends.erase(local_only.backends.begin());
    if (!GenerationContract::validate_job(local_only, errors)) return 7;

    auto bad_budget = job;
    bad_budget.budget.max_variants = 0;
    if (GenerationContract::validate_job(bad_budget, errors)) return 8;

    GenerationResult result;
    result.job_id = job.job_id;
    result.source_revision = job.source_revision;
    result.state = JobState::Succeeded;
    result.artifacts.push_back({"char-001", OutputKind::Character,
        "Assets/Characters/hero.glb", "sha256:artifact", job.source_revision,
        1024u * 1024u, 0});
    result.validations.push_back({ValidationKind::Schema, true, "schema-v1", "sha256:schema", "Valid schema."});
    result.validations.push_back({ValidationKind::Rig, true, "rig-v1", "sha256:rig", "Rig mapped."});
    auto report = GenerationContract::validate_result(job, result);
    if (!report.valid || !report.production_eligible || report.artifacts != 1 ||
        report.passed_validators != 2) return 9;

    auto wrong_revision = result;
    wrong_revision.source_revision = "old-revision";
    if (GenerationContract::validate_result(job, wrong_revision).production_eligible) return 10;

    auto unsafe_path = result;
    unsafe_path.artifacts[0].relative_path = "../outside.glb";
    if (GenerationContract::validate_result(job, unsafe_path).production_eligible) return 11;

    auto failed_validation = result;
    failed_validation.validations[1].passed = false;
    report = GenerationContract::validate_result(job, failed_validation);
    if (report.production_eligible || report.failed_validators != 1) return 12;

    auto failed_job = result;
    failed_job.state = JobState::Partial;
    if (GenerationContract::validate_result(job, failed_job).production_eligible) return 13;

    auto over_budget = result;
    over_budget.artifacts[0].byte_size = job.budget.max_output_bytes + 1;
    if (GenerationContract::validate_result(job, over_budget).production_eligible) return 14;

    auto duplicate = result;
    duplicate.artifacts.push_back(duplicate.artifacts.front());
    if (GenerationContract::validate_result(job, duplicate).production_eligible) return 15;
    return 0;
}
