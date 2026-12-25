#include "Example.hpp"

#include "Engine/Assets/Images.hpp"
#include "Engine/Assets/Shapes.hpp"

Example::Example(const RHI::DeviceDesc& device) : Device(device) { }

// With the name of a picture nothing is shown: some frames are drawn and the last is saved there.
int Example::Run(const std::string& picture)
{
	Environment::Binary();
	UI::PersistLayout = picture.empty();

	const std::string title = std::format("IzEngine {}", Device.Api == RHI::Api::DX9 ? "DX9" : "DX11");
	if (!Window::Initialize({ .Title = title, .Width = 1280, .Height = 720, .Hidden = !picture.empty() }))
		return 1;
	if (!Renderer::Initialize(Device))
	{
		Window::Shutdown();
		return 1;
	}
	Painter = CreateScope<Render::Renderer>(*Renderer::Device());
	Build();
	Application::Listen([this](Event& event) { Frame(); UI::Dispatch(event); });

	int code = 0;
	if (picture.empty())
	{
		while (Window::Frame())
		{
			Renderer::Frame();
			Input::Reset();
		}
	}
	else
	{
		code = Save(picture);
	}
	Targets = {};
	Painter = nullptr;
	Renderer::Shutdown();
	Window::Shutdown();
	return code;
}

void Example::Build()
{
	const auto material = [this](const std::string& id, const vec4& color, float roughness, float metallic)
	{
		const Ref<Assets::Material> made = Assets::Material::Create();
		made->Id = id;
		made->Color = color;
		made->Roughness = roughness;
		made->Metallic = metallic;
		Scene.Library.Add(made);
	};
	material("ground", vec4(0.35f, 0.38f, 0.42f, 1.0f), 0.9f, 0.0f);
	material("blue", vec4(0.1f, 0.35f, 0.9f, 1.0f), 0.4f, 0.0f);
	material("metal", vec4(0.9f, 0.75f, 0.5f, 1.0f), 0.2f, 1.0f);
	Scene.Library.Add(Assets::Shapes::Plane("plane", 40.0f, "ground"));
	Scene.Library.Add(Assets::Shapes::Cube("cube", 1.0f, "blue"));
	Scene.Library.Add(Assets::Shapes::Sphere("sphere", 0.5f, 32, "metal"));

	const auto place = [this](const std::string& mesh, const vec3& position)
	{
		World::Entity& entity = Scene.Create(mesh);
		entity.Add<World::MeshComponent>()->Mesh = mesh;
		entity.SetLocal({ .Position = position });
	};
	Scene.Create("Environment").Add<World::EnvironmentComponent>();
	place("plane", vec3(0.0f));
	place("cube", vec3(-0.9f, 0.5f, 0.0f));
	place("sphere", vec3(0.9f, 0.5f, 0.0f));

	View.Position = vec3(0.0f, 1.8f, 4.5f);
	View.LookAt(vec3(0.0f, 0.6f, 0.0f));
}

void Example::Frame()
{
	DrawScene();
	DrawHUD();
}

void Example::DrawScene()
{
	World::Entity* cube = Scene.FindByName("cube");
	World::Transform turned = cube->Local();

	turned.Rotation = glm::angleAxis(static_cast<float>(UI::Time()), vec3(0.0f, 1.0f, 0.0f));
	cube->SetLocal(turned);

	if (!UI::Open)
		Controls.Update(View, UI::DeltaTime());

	Painter->Render(Scene, Targets,
		{ .Camera = View,
			.Width = static_cast<uint32_t>(Window::Size.x),
			.Height = static_cast<uint32_t>(Window::Size.y),
			.Time = static_cast<float>(UI::Time()),
			.Delta = UI::DeltaTime() });
	const Ref<RHI::Texture>& output = Targets.Flat[Targets.OutputAt];
	Draw2D::DrawQuad(vec3(0.0f), Window::Size, output, vec4(1.0f));
}

void Example::DrawHUD()
{
	static Text title("IzEngine", FONT_SPACERANGER, 0, 40, 3, vec4(1.0f));
	title.SetAnchor(Anchors::Top);
	static HUD bar("", 0, -40, 200, 4, vec4(0.2f, 0.6f, 1.0f, 1.0f));
	bar.SetAnchor(Anchors::Bottom, Anchors::Top);

	title.Render();
	bar.Render();
	Draw2D::DrawRect(vec3(20, 20, 0), Window::Size - 40.0f, vec4(1.0f, 1.0f, 1.0f, 0.25f));
}

int Example::Save(const std::string& picture)
{
	// Shaders and textures arrive over several frames.
	Painter->Prepare(true);
	for (int i = 0; i < 30; i++)
		Renderer::Frame();

	std::vector<uint8_t> pixels;
	uint32_t width = 0;
	uint32_t height = 0;
	std::string error;

	if (!Renderer::Picture(pixels, width, height))
		return 1;
	return Assets::Images::SavePng(picture, pixels, width, height, error) ? 0 : 1;
}
