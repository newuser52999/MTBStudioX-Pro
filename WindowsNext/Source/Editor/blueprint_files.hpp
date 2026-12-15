#pragma once
// Blueprint graphs are files beside the project: <project>/Blueprints/
//   <graph>.mtbbp               the graph (Core serialization)
//   <graph>.mtbbp.values        node values the runtime needs
//   <graph>.mtbbp.layout.json   canvas positions and breakpoints
// These helpers keep the three together when a project is exported, cloned or
// saved somewhere else.
#include <QString>

namespace mtb::editor {
inline QString blueprint_folder(const QString& project_folder){return project_folder+QStringLiteral("/Blueprints");}
// Copies every graph into the other project. A different graph that already
// has the same name there is never replaced: the copy becomes
// "<graph> (<conflict_name>)". Returns the number of graphs of `from` now
// present in `to`, or -1 if a file could not be copied.
int copy_blueprints(const QString& from_project,const QString& to_project,const QString& conflict_name=QStringLiteral("copy"));
// Graphs saved before the .values file existed kept node values only in the
// layout file; writes the missing .values files from it.
void upgrade_blueprint_values(const QString& project_folder);
}
