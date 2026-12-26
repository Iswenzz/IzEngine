#include "Engine/Common.hpp"

#include "Engine/Assets/Shapes.hpp"
#include "Engine/Renderer/3D/SceneRenderer.hpp"

// A small scene to fly through. F10 opens the interface.
class Example
{
public:
	Example();

	void Render();

private:
	World::Scene Scene;
	Render::SceneRenderer Painter{ *Renderer::Device() };
	Render::ViewTargets Targets;
	Camera View;
	CameraController Controls;
	Text Title{ "IzEngine", FONT_SPACERANGER, 0, 40, 3, vec4(1.0f) };

	void Add(const Ref<Assets::Mesh>& mesh, const vec3& position);
};

Example::Example()
{
	const Ref<Assets::Material> blue = Assets::Material::Create();
	blue->Id = "blue";
	blue->Color = vec4(0.1f, 0.35f, 0.9f, 1.0f);
	Scene.Library.Add(blue);

	Scene.Create("Environment").Add<World::EnvironmentComponent>();
	Add(Assets::Shapes::Plane("plane", 40.0f), vec3(0.0f));
	Add(Assets::Shapes::Cube("cube", 1.0f, "blue"), vec3(-0.9f, 0.5f, 0.0f));
	Add(Assets::Shapes::Sphere("sphere"), vec3(0.9f, 0.5f, 0.0f));

	View.Position = vec3(0.0f, 1.8f, 4.5f);
	View.LookAt(vec3(0.0f, 0.6f, 0.0f));
	Title.SetAnchor(Anchors::Top);
}

void Example::Add(const Ref<Assets::Mesh>& mesh, const vec3& position)
{
	Scene.Library.Add(mesh);
	World::Entity& entity = Scene.Create(mesh->Id);
	entity.Add<World::MeshComponent>()->Mesh = mesh->Id;
	entity.SetLocal({ .Position = position });
}

void Example::Render()
{
	if (!UI::Open)
		Controls.Update(View, UI::DeltaTime());

	Painter.Render(Scene, Targets,
		{ .Camera = View,
			.Width = static_cast<uint32_t>(Window::Size.x),
			.Height = static_cast<uint32_t>(Window::Size.y),
			.Time = static_cast<float>(UI::Time()),
			.Delta = UI::DeltaTime() });
	Draw2D::DrawQuad(vec3(0.0f), Window::Size, Targets.Flat[Targets.OutputAt], vec4(1.0f));
	Title.Render();
}

int APIENTRY WinMain(HINSTANCE, HINSTANCE, PSTR, int)
{
	if (!Window::Initialize({ .Title = "IzEngine", .Width = 1280, .Height = 720 })
		|| !Renderer::Initialize({ .Api = RHI::Api::EXAMPLE_API, .VSync = true, .ReadableDepth = true }))
		return 1;

	auto example = CreateScope<Example>();
	Application::Listen(
		[&](Event& event)
		{
			example->Render();
			UI::Dispatch(event);
		});

	while (Window::Frame())
	{
		Renderer::Frame();
		Input::Reset();
	}
	example = nullptr;
	Renderer::Shutdown();
	Window::Shutdown();
	return 0;
}
