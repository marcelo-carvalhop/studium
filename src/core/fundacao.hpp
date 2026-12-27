// The founding of a project: the folders of every module, its ficha (project.json, projeto.org), the bibliography
// and the agenda with the milestones asked for, and its origin (who created it and when, never changed afterwards).
// The project is made whole in a folder of its own beside the others and renamed into place at the end. It ties the
// modules together, so it sits above them: core/workspace reads and finds projects, and knows none of the modules.
#pragma once
#include "core/workspace.hpp"

namespace studium::fundacao {

Project create(const Workspace& workspace, const Draft& draft);

}  // namespace studium::fundacao
