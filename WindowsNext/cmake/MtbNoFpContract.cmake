# Fighting replays compare state hashes across hosts, so the Core simulation
# must be built without FMA contraction. Sets MTB_NO_FP_CONTRACT to the flag
# spelling for the current compiler (empty for MSVC, whose /fp:precise does not
# contract). Never add /fp:contract or /fp:fast to these targets.
#   MSVC               -> (none)
#   clang-cl           -> /clang:-ffp-contract=off  (clang-cl ignores -ffp-contract=off;
#                                                    its /fp:precise contracts)
#   GCC, Clang, others -> -ffp-contract=off
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
 set(MTB_NO_FP_CONTRACT "")
elseif(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
 set(MTB_NO_FP_CONTRACT "/clang:-ffp-contract=off")
else()
 set(MTB_NO_FP_CONTRACT "-ffp-contract=off")
endif()
