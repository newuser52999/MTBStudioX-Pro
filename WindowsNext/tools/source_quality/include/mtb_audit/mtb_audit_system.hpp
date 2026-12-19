#pragma once
// MTBStudioX Pro Source Quality System — umbrella header.
// Claude's verified version (2026-12-18). Development tool only; never
// include this from Source/ (SourceQuality.cmake fails the build if a
// shipping target does).
//
//  0  mtb_audit_common.hpp        shared foundation
//  1  mtb_dup_detector.hpp        duplicate code
//  2  mtb_source_auditor.hpp      per-file source rules
//  3  mtb_include_analyzer.hpp    includes
//  4  mtb_dependency_graph.hpp    dependency graph
//  5  mtb_dead_code.hpp           dead code (advisory)
//  6  mtb_symbol_conflicts.hpp    symbol conflicts
//  7  mtb_asset_duplicates.hpp    asset duplicates (read only)
//  8  mtb_build_performance.hpp   build performance
//  9  mtb_audit_dashboard.hpp     unified dashboard and reports
#include "mtb_audit_common.hpp"
#include "mtb_dup_detector.hpp"
#include "mtb_source_auditor.hpp"
#include "mtb_include_analyzer.hpp"
#include "mtb_dependency_graph.hpp"
#include "mtb_dead_code.hpp"
#include "mtb_symbol_conflicts.hpp"
#include "mtb_asset_duplicates.hpp"
#include "mtb_build_performance.hpp"
#include "mtb_audit_dashboard.hpp"
