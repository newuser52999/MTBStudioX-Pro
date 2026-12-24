#include "creative_studio_validation_adapters.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>

using namespace mtb::ai::repair;
using namespace mtb::ai::repair::studio;

namespace {
int failures = 0;
void check(bool condition, const char* message) {
  if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
}

int main() {
  const auto character_descriptor = character_adapter_descriptor();
  const auto stage_descriptor = stage_adapter_descriptor();
  check(adapter_descriptor_valid(character_descriptor),
        "Character adapter descriptor is valid and read-only");
  check(adapter_descriptor_valid(stage_descriptor),
        "Stage adapter descriptor is valid and read-only");

  characters::Skeleton skeleton;
  check(inspect_character_skeleton(skeleton, "character:hero", "rev:1").size() == 1,
        "Empty character skeleton produces a diagnostic finding");

  std::vector<characters::Bone> bones;
  characters::Bone root;
  root.name = "root";
  root.parent = -1;
  bones.push_back(root);
  characters::Bone spine;
  spine.name = "spine";
  spine.parent = 0;
  bones.push_back(spine);
  check(skeleton.assign(bones), "Existing skeleton validator accepts valid hierarchy");
  check(inspect_character_skeleton(skeleton, "character:hero", "rev:2").empty(),
        "Valid character skeleton produces no findings");

  bones[1].parent = 1;
  characters::Skeleton invalid_skeleton;
  check(!invalid_skeleton.assign(bones),
        "Existing skeleton API rejects self-parenting hierarchy");

  stage::StageConfig config;
  check(inspect_stage_config(config, "stage:level01", "rev:1").empty(),
        "Default valid stage configuration produces no findings");

  config.zoom = std::numeric_limits<double>::infinity();
  const auto stage_findings =
      inspect_stage_config(config, "stage:level01", "rev:2");
  check(stage_findings.size() == 1,
        "Invalid stage camera settings produce a diagnostic finding");
  if (!stage_findings.empty()) {
    check(stage_findings.front().domain == CreativeDomain::StageEnvironment,
          "Stage finding is assigned to stage domain");
    check(stage_findings.front().defect_code == "STAGE_CONFIG_INVALID",
          "Stage finding carries stable defect code");
    check(!valid_finding(stage_findings.front()),
          "Finding contract currently requires all evidence metadata");
  }

  check(inspect_stage_config(config, "", "rev:3").empty(),
        "Missing artifact identity does not create an untraceable finding");
  check(inspect_character_skeleton(skeleton, "character:hero", "").empty(),
        "Missing revision does not create an untraceable finding");

  if (failures != 0) return EXIT_FAILURE;
  std::cout << "creative studio validation adapter tests passed\n";
  return EXIT_SUCCESS;
}
