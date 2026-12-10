#pragma once

class App;

void UiInit(float dpiScale);    // fonts (call after ImGui::CreateContext)
void UiPreFrame(App& app);      // apply theme/scale changes (call before ImGui::NewFrame)
bool UiWantsButton();           // settings is waiting for a button to remap
void UiCaptureButton(App& app, int button);
void UiHandleKeys(App& app);    // keyboard shortcuts
void UiDraw(App& app, double now);
void UiTakeMouse(bool& active, double& delta); // mouse-scratch input gathered this frame
void UiOpenSettings(App& app, int tab = 0);
