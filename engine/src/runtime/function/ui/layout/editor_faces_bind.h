#pragma once

class MainEditorWindow;
class FloatingPanelWindow;
namespace BlunderPm {
class ProjectManagerWindow;
}

namespace Blunder {

void installEditorFaces(MainEditorWindow& ui);
void installEditorFaces(FloatingPanelWindow& ui);
void installEditorFaces(BlunderPm::ProjectManagerWindow& ui);

}  // namespace Blunder
