// ImGui layout of the viewer: a sidebar and the four stream panels.
#pragma once

struct ViewerState {
    bool deviceFound = false;
};

// Draws one frame of UI filling the whole display. Call between ImGui::NewFrame and ImGui::Render.
void drawViewer(const ViewerState& state);
