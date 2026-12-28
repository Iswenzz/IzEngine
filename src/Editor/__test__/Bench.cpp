#include "Bench.hpp"

#include "Engine/Assets/Images.hpp"
#include "Engine/Core/System/Jobs.hpp"

Bench Stage;

Session& Work()
{
	return Stage.Program->Work();
}

Viewport& View()
{
	return Stage.Program->Look().View();
}

void Picture(ImGuiTestContext* ctx, const std::string& name)
{
	ctx->Yield(12);
	Stage.Shot = name;
	ctx->Yield(2);
	IM_CHECK(Stage.Shot.empty());
}

// Between two frames: a test runs within one, whose picture has only been cleared yet.
void TakePicture()
{
	std::vector<uint8_t> pixels;
	uint32_t width = 0;
	uint32_t height = 0;
	std::string error;

	if (Stage.Shot.empty() || !Renderer::Picture(pixels, width, height))
		return;

	for (size_t i = 3; i < pixels.size(); i += 4)
		pixels[i] = 255;

	const bool blank = std::ranges::equal(std::span(pixels).subspan(4), std::span(pixels).first(pixels.size() - 4));
	if (!blank && Assets::Images::SavePng(Stage.Out / (Stage.Shot + ".png"), pixels, width, height, error))
		Stage.Shot.clear();
}

bool Settle(ImGuiTestContext* ctx, double seconds)
{
	const auto start = std::chrono::steady_clock::now();
	while (Work().IsBusy() || Jobs::IsBusy() || !Work().Renderer().IsReady())
	{
		if (std::chrono::steady_clock::now() - start > std::chrono::duration<double>(seconds))
			return false;

		ctx->Yield();
	}
	ctx->Yield(3);
	return true;
}

// For what goes by the clock, such as the camera: a number of frames can pass in no time.
void Wait(ImGuiTestContext* ctx, double seconds)
{
	const auto start = std::chrono::steady_clock::now();
	while (std::chrono::steady_clock::now() - start < std::chrono::duration<double>(seconds))
		ctx->Yield();
}

size_t Errors()
{
	return static_cast<size_t>(std::ranges::count_if(Work().Notices, &Notice::Error));
}

std::string LastError()
{
	for (const Notice& notice : std::views::reverse(Work().Notices))
	{
		if (notice.Error)
			return notice.Text;
	}
	return "";
}

void Fresh(ImGuiTestContext* ctx)
{
	ctx->PopupCloseAll();
	Work().ClearPast();
	Work().NewEmptyScene();
	Work().Handles = {};
	Work().Look = {};
	Work().GameView = Work().ShowStatistics = false;
	Work().ShowHandles = true;
	Docking::Reset({ "Viewport", "Content Browser", "Details" });
	ctx->Yield(6);
}

void Shapes(ImGuiTestContext* ctx)
{
	Fresh(ctx);
	const auto add = [](const char* shape, const char* name, const vec3& at, const vec3& scale)
	{
		Entity& entity = Work().CreateShape(shape);
		entity.Name = name;
		World::Transform place;
		place.Position = at;
		place.Scale = scale;
		entity.SetLocal(place);
	};
	add("Plane", "Floor", { 0, 0, 0 }, { 40, 1, 40 });
	add("Cube", "Box", { 0, 0.5f, 0 }, { 1, 1, 1 });
	add("Sphere", "Ball", { 2.5f, 1, 0 }, { 2, 2, 2 });
	Work().ClearPast();
	Work().Select({});
	Work().View.Position = { 1, 4, 8 };
	Work().View.LookAt({ 1, 0.5f, 0 });
	ctx->Yield(4);
}

ImVec2 On(const vec3& point)
{
	ImVec2 at;
	View().Frame().Project(point, at);
	return at;
}

void ClickAt(ImGuiTestContext* ctx, const ImVec2& at, ImGuiKeyChord held)
{
	ctx->MouseMoveToPos(at);
	if (held)
		ctx->KeyDown(held);

	ctx->MouseClick();
	if (held)
		ctx->KeyUp(held);
	ctx->Yield(2);
}

EntityId Reachable(ImVec2& at)
{
	const ViewFrame& frame = View().Frame();
	Render::ViewSetup setup;

	setup.Camera = Work().View;
	setup.Settings = Work().Look;
	setup.Width = static_cast<uint32_t>(frame.Size.x);
	setup.Height = static_cast<uint32_t>(frame.Size.y);

	for (int ring = 0; ring < 12; ring++)
	{
		for (int side = 0; side < 8; side++)
		{
			const float angle = static_cast<float>(side) * 0.785f;
			const vec2 to = vec2(std::cos(angle), std::sin(angle)) * static_cast<float>(ring) * 0.035f;
			const ImVec2 spot(std::floor(frame.Size.x * (0.5f + to.x)), std::floor(frame.Size.y * (0.55f + to.y)));
			const std::vector<EntityId> found = Work().Renderer().Pick(Work().Scene(), setup,
				{ static_cast<int>(spot.x), static_cast<int>(spot.y), 1, 1 });
			const Entity* entity = found.empty() ? nullptr : Work().Scene().Find(found.front());

			if (entity && !entity->Locked)
			{
				at = ImVec2(frame.Min.x + spot.x, frame.Min.y + spot.y);
				return entity->Id;
			}
		}
	}
	return 0;
}

std::string TextOf(const std::filesystem::path& path)
{
	std::ifstream file(path, std::ios::binary);
	return { std::istreambuf_iterator<char>(file), {} };
}

std::string Row(EntityId id)
{
	return std::format("//###Outliner/**/$${}/##row", id);
}

// By number: a search by name takes the slashes in an asset's id for the path to it.
ImGuiID Tile(const std::string& id)
{
	for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
	{
		if (window->WasActive && std::string_view(window->Name).contains("###Content Browser/##assets_"))
			return ImHashStr("##tile", 0, ImHashStr(id.c_str(), 0, window->ID));
	}
	return 0;
}

void Drop(ImGuiTestContext* ctx, ImGuiTestRef what, const ImVec2& at)
{
	ctx->MouseMove(what);
	ctx->MouseDown();
	ctx->MouseLiftDragThreshold();
	ctx->MouseMoveToPos(at);
	ctx->Yield(2);
	ctx->MouseUp();
	ctx->Yield(2);
}

void DragHandle(ImGuiTestContext* ctx, int axis, const ImVec2& delta)
{
	ctx->Yield(2);
	ctx->MouseMoveToPos(View().Grip(axis));
	ctx->Yield(2);
	ctx->MouseDragWithDelta(delta);
	ctx->Yield(2);
}

void UndoAll(ImGuiTestContext* ctx)
{
	for (int i = 0; i < 200 && Work().Past().CanUndo(); i++)
		ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Z);
	IM_CHECK(!Work().Past().CanUndo());
}
