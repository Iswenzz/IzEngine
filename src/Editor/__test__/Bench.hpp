#pragma once
#include "Editor/Core/App.hpp"

#include "Engine/Backend/ImGUI/Common.hpp"
#include "Engine/Renderer/Renderer.hpp"

#include <imgui_te_context.h>
#include <imgui_te_engine.h>

using namespace IzEngine;
using namespace IzEngine::Editor;
using nlohmann::json;
using World::Entity;
using World::EntityId;

struct Sample
{
	std::string Name;
	json Spec;
};

struct Bench
{
	Scope<App> Program;
	std::filesystem::path Home;
	std::filesystem::path Out;
	std::filesystem::path Answer;
	// The picture that is waited for.
	std::string Shot;
	json Report = json::object();
};

extern Bench Stage;

Session& Work();
Viewport& View();
void Picture(ImGuiTestContext* ctx, const std::string& name);
void TakePicture();
bool Settle(ImGuiTestContext* ctx, double seconds);
void Wait(ImGuiTestContext* ctx, double seconds);
size_t Errors();
std::string LastError();
void Fresh(ImGuiTestContext* ctx);
void Shapes(ImGuiTestContext* ctx);
ImVec2 On(const vec3& point);
void ClickAt(ImGuiTestContext* ctx, const ImVec2& at, ImGuiKeyChord held = 0);
EntityId Reachable(ImVec2& at);
std::string TextOf(const std::filesystem::path& path);
std::string Row(EntityId id);
ImGuiID Tile(const std::string& id);
void Drop(ImGuiTestContext* ctx, ImGuiTestRef what, const ImVec2& at);
void DragHandle(ImGuiTestContext* ctx, int axis, const ImVec2& delta);
void UndoAll(ImGuiTestContext* ctx);

void Walk(ImGuiTestContext* ctx);
void Play(ImGuiTestContext* ctx);
void RegisterControls(ImGuiTestEngine* engine);
