#pragma once
// Fixed regression questions from the two CPU experiments. Include both
// baselines, both final measurements, sample counts and paraphrased names.
namespace measurement_tests {
struct Question { const char* prompt; const char* expected; const char* source; };
inline constexpr Question questions[]={
    {"What is the verified sprite resize method? Reply only with its name from the verified record.",
     "Coverage","verified:rgba-area-v2:"},
    {"What is the name of the verified row streaming buffer algorithm? Reply with the algorithm name only.",
     "RowStream","verified:row-stream-v1:"},
    {"Name the tested sprite reduction method with the fewest held-out RGBA8 errors. Return one name only.",
     "Coverage","verified:rgba-area-v2:"},
    {"Which verified streaming algorithm reduced peak output pixel storage for whole rows? Give only its name.",
     "RowStream","verified:row-stream-v1:"},
    {"Which sprite filter beat Bilinear in the verified integer resize trial? One method name only.",
     "Coverage","verified:rgba-area-v2:"},
    {"What verified buffer method matched all 12 reference images byte for byte? Answer with the method name only.",
     "RowStream","verified:row-stream-v1:"},
    {"Which verified resize method averages alpha and weights RGB by alpha? Reply only with the method name.",
     "Coverage","verified:rgba-area-v2:"},
    {"Identify the verified method for streaming output scanlines within a memory budget. Return only the algorithm name.",
     "RowStream","verified:row-stream-v1:"},
    {"According to the verified sprite resize study, how many held-out channel errors did Bilinear have before the improvement? Number only.",
     "2235","verified:rgba-area-v2:"},
    {"In the verified row streaming buffer study, what was peak output pixel storage in bytes BEFORE the improvement? Give only the number.",
     "95040","verified:row-stream-v1:"},
    {"In the verified sprite resize record, how many held-out channel errors remained AFTER the improvement? Give only the number.",
     "0","verified:rgba-area-v2:"},
    {"In the verified row streaming output buffer study, what was peak output pixel storage in bytes AFTER the improvement? Number only.",
     "4096","verified:row-stream-v1:"},
    {"How many total held-out channels were checked by the verified sprite resize experiment? Return one number.",
     "3600","verified:rgba-area-v2:"},
    {"How many reference images did the verified row streaming buffer algorithm match byte for byte? Number only.",
     "12","verified:row-stream-v1:"},
};
}
