#include "te/debugui/debug_ui.hpp"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

namespace te::debugui {

DebugUi::DebugUi(platform::Window& window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.IniFilename = "imgui.ini";
    ImGui::StyleColorsDark();

    ImGui_ImplGlfw_InitForOpenGL(window.nativeHandle(), true); // chains our callbacks
    ImGui_ImplOpenGL3_Init("#version 450");
}

DebugUi::~DebugUi() {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}

void DebugUi::beginFrame() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void DebugUi::endFrame() {
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool DebugUi::wantsKeyboard() const { return ImGui::GetIO().WantCaptureKeyboard; }
bool DebugUi::wantsMouse() const { return ImGui::GetIO().WantCaptureMouse; }

} // namespace te::debugui
