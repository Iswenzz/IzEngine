#include "Engine/Core/Common.hpp"

#include "Engine/Assets/Shapes.hpp"
#include "Engine/Backend/DX9/Base.hpp"
#include "Engine/Renderer/3D/SceneRenderer.hpp"

#include <gtest/gtest.h>

using namespace IzEngine;
using Microsoft::WRL::ComPtr;

class AttachTest : public testing::Test
{
protected:
	ComPtr<IDirect3D9> Factory;
	ComPtr<IDirect3DDevice9> Game;
	D3DPRESENT_PARAMETERS Parameters = {};
	HWND Window = nullptr;

	void SetUp() override
	{
		Factory.Attach(Direct3DCreate9(D3D_SDK_VERSION));
		if (!Factory)
			GTEST_SKIP() << "no Direct3D 9 here";

		Window = CreateWindowExA(0, "STATIC", "Game", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
		Parameters.BackBufferWidth = 64;
		Parameters.BackBufferHeight = 64;
		Parameters.BackBufferFormat = D3DFMT_X8R8G8B8;
		Parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
		Parameters.hDeviceWindow = Window;
		Parameters.Windowed = TRUE;

		if (FAILED(Factory->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, Window,
				D3DCREATE_HARDWARE_VERTEXPROCESSING, &Parameters, &Game)))
			GTEST_SKIP() << "no Direct3D 9 card here";

		Game->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
		Game->SetRenderState(D3DRS_ZFUNC, D3DCMP_NOTEQUAL);
		Game->SetSamplerState(3, D3DSAMP_ADDRESSU, D3DTADDRESS_MIRROR);
	}

	void TearDown() override
	{
		Game.Reset();
		if (Window)
			DestroyWindow(Window);
	}

	Scope<RHI::Device> Attach() const
	{
		return RHI::Device::Create({ .Api = RHI::Api::DX9, .Native = Game.Get() });
	}

	static std::vector<uint8_t> Draw(RHI::Device& device)
	{
		World::Scene scene;
		const Ref<Assets::Texture> squares = Assets::Texture::Create();

		squares->Id = "squares";
		squares->Width = squares->Height = 64;
		squares->Mips = 7;

		for (uint32_t side = 64; side; side /= 2)
		{
			for (uint32_t i = 0; i < side * side; i++)
			{
				const auto shade = static_cast<uint8_t>((i / side + i % side) % 2 ? 60 : 90 + side);
				squares->Data.insert(squares->Data.end(), { shade, 128, static_cast<uint8_t>(255 - shade), 255 });
			}
		}
		scene.Library.Add(squares);
		for (const char* name : { "wall", "pane" })
		{
			const Ref<Assets::Material> look = Assets::Material::Create();
			look->Id = name;
			look->ColorMap = "squares";
			look->Blending = static_cast<int>(name[0] == 'p' ? Assets::Blending::Alpha : Assets::Blending::Opaque);
			look->Color = vec4(1.0f, 1.0f, 1.0f, name[0] == 'p' ? 0.5f : 1.0f);
			scene.Library.Add(look);
			scene.Library.Add(Assets::Shapes::Cube(std::string(name) + " mesh", 1.0f, name));

			World::Entity& entity = scene.Create(name);
			entity.SetLocal({ .Position = vec3(0.0f, 0.0f, name[0] == 'p' ? 1.0f : -1.0f) });
			entity.Add<World::MeshComponent>()->Mesh = std::string(name) + " mesh";
		}
		scene.Create("Lamp").Add<World::LightComponent>();
		Render::ViewSetup setup;
		setup.Width = setup.Height = 64;
		setup.Camera.Position = vec3(1.0f, 1.0f, 4.0f);
		setup.Camera.LookAt(vec3(0.0f));

		std::vector<uint8_t> pixels;
		RHI::Format format = RHI::Format::Unknown;
		Render::SceneRenderer renderer(device);

		if (!renderer.Shoot(scene, setup, pixels, format))
			pixels.clear();
		return pixels;
	}

	void ExpectUntouched() const
	{
		DWORD value = 0;
		Game->GetRenderState(D3DRS_CULLMODE, &value);
		EXPECT_EQ(value, static_cast<DWORD>(D3DCULL_CCW));
		Game->GetRenderState(D3DRS_ZFUNC, &value);
		EXPECT_EQ(value, static_cast<DWORD>(D3DCMP_NOTEQUAL));
		Game->GetSamplerState(3, D3DSAMP_ADDRESSU, &value);
		EXPECT_EQ(value, static_cast<DWORD>(D3DTADDRESS_MIRROR));

		ComPtr<IDirect3DSurface9> target;
		ComPtr<IDirect3DSurface9> back;

		Game->GetRenderTarget(0, &target);
		Game->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
		EXPECT_EQ(target.Get(), back.Get());
	}
};

TEST_F(AttachTest, LeavesTheGamesStateAlone)
{
	const Scope<RHI::Device> device = Attach();
	ASSERT_TRUE(device);
	EXPECT_FALSE(Draw(*device).empty());
	ExpectUntouched();
}

TEST_F(AttachTest, DrawsAsIfTheGameHadSetNothing)
{
	const Scope<RHI::Device> device = Attach();
	ASSERT_TRUE(device);
	const std::vector<uint8_t> clean = Draw(*device);
	ASSERT_FALSE(clean.empty());
	ASSERT_EQ(Draw(*device), clean) << "no two pictures are the same anyway";

	const auto sampler = [&](D3DSAMPLERSTATETYPE state, DWORD value)
	{
		for (DWORD slot = 0; slot < 16; slot++)
			Game->SetSamplerState(slot, state, value);
	};
	const float behind[] = { 0.0f, 0.0f, 0.0f, -1.0f };
	const RECT corner = { 0, 0, 1, 1 };
	const std::pair<const char*, std::function<void()>> habits[] = {
		{ "blend operation", [&] { Game->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_MAX); } },
		{ "clip plane",
			[&]
			{
				Game->SetClipPlane(0, behind);
				Game->SetRenderState(D3DRS_CLIPPLANEENABLE, 1);
			} },
		{ "sRGB textures", [&] { sampler(D3DSAMP_SRGBTEXTURE, TRUE); } },
		{ "mip bias", [&] { sampler(D3DSAMP_MIPMAPLODBIAS, std::bit_cast<DWORD>(3.0f)); } },
		{ "highest mip", [&] { sampler(D3DSAMP_MAXMIPLEVEL, 4); } },
		{ "scissors",
			[&]
			{
				Game->SetScissorRect(&corner);
				Game->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
			} },
		{ "colour mask", [&] { Game->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_ALPHA); } },
		{ "wrapping", [&] { Game->SetRenderState(D3DRS_WRAP0, D3DWRAP_U | D3DWRAP_V); } },
	};
	for (const auto& [name, set] : habits)
	{
		ComPtr<IDirect3DStateBlock9> before;
		ASSERT_EQ(Game->CreateStateBlock(D3DSBT_ALL, &before), D3D_OK);
		set();
		EXPECT_TRUE(Draw(*device) == clean) << name;
		before->Apply();
	}
}

TEST_F(AttachTest, DrawsInsideTheGamesOwnScene)
{
	const Scope<RHI::Device> device = Attach();
	ASSERT_TRUE(device);
	ASSERT_EQ(Game->BeginScene(), D3D_OK);
	EXPECT_FALSE(Draw(*device).empty());
	EXPECT_EQ(Game->EndScene(), D3D_OK) << "the game's scene was ended for it";
}

TEST_F(AttachTest, LetsTheGameReset)
{
	const Scope<RHI::Device> device = Attach();
	ASSERT_TRUE(device);
	EXPECT_FALSE(Draw(*device).empty());

	const Ref<RHI::Texture> kept =
		device->CreateTexture({ .Name = "Kept", .Width = 32, .Height = 32, .Use = RHI::TextureUse_Target });
	ASSERT_TRUE(kept);

	EXPECT_NE(Game->Reset(&Parameters), D3D_OK) << "nothing of ours stood in the way, so this proves nothing";
	device->BeforeReset();
	ASSERT_EQ(Game->Reset(&Parameters), D3D_OK);
	EXPECT_TRUE(device->AfterReset());
	EXPECT_FALSE(Draw(*device).empty());
}

TEST_F(AttachTest, DrawsIntoWhatTheGameHasBound)
{
	const Scope<RHI::Device> device = Attach();
	ASSERT_TRUE(device);
	EXPECT_FALSE(device->BackBuffer()) << "outside of a frame there is none";

	ComPtr<IDirect3DTexture9> picture;
	ComPtr<IDirect3DSurface9> surface;

	ASSERT_EQ(
		Game->CreateTexture(32, 16, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &picture, nullptr),
		D3D_OK);
	picture->GetSurfaceLevel(0, &surface);
	Game->SetRenderTarget(0, surface.Get());

	device->BeginFrame();
	{
		const Ref<RHI::Texture> back = device->BackBuffer();
		ASSERT_TRUE(back);
		EXPECT_EQ(back->Desc.Width, 32u);
		EXPECT_EQ(back->Desc.Height, 16u);

		const RHI::TargetView target = { back.get() };
		device->SetTargets({ &target, 1 });
		device->ClearColor(0, vec4(1.0f, 0.0f, 0.0f, 1.0f));

		const Ref<RHI::Texture> other =
			device->CreateTexture({ .Name = "Other", .Width = 8, .Height = 8, .Use = RHI::TextureUse_Target });
		const RHI::TargetView elsewhere = { other.get() };
		device->SetTargets({ &elsewhere, 1 });
	}
	device->EndFrame();

	ComPtr<IDirect3DSurface9> bound;
	Game->GetRenderTarget(0, &bound);
	EXPECT_EQ(bound.Get(), surface.Get());

	ComPtr<IDirect3DSurface9> copy;
	Game->CreateOffscreenPlainSurface(32, 16, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr);
	ASSERT_EQ(Game->GetRenderTargetData(surface.Get(), copy.Get()), D3D_OK);

	D3DLOCKED_RECT locked = {};
	ASSERT_EQ(copy->LockRect(&locked, nullptr, D3DLOCK_READONLY), D3D_OK);
	EXPECT_EQ(*static_cast<const uint32_t*>(locked.pBits), 0xFFFF0000u);
	copy->UnlockRect();
}

TEST_F(AttachTest, TexturesMayOutliveTheirDevice)
{
	Scope<RHI::Device> device = Attach();
	ASSERT_TRUE(device);
	Ref<RHI::Texture> target =
		device->CreateTexture({ .Name = "Kept", .Width = 32, .Height = 32, .Use = RHI::TextureUse_Target });
	Ref<RHI::Buffer> buffer = device->CreateBuffer({ .Name = "Kept", .Size = 64, .Stride = 16, .Dynamic = true });
	Ref<RHI::Texture> plain = device->CreateTexture({ .Name = "Plain", .Width = 32, .Height = 32 });
	Ref<RHI::Buffer> fixed = device->CreateBuffer({ .Name = "Fixed", .Size = 64, .Stride = 16 });
	Ref<RHI::Program> program = device->CreateProgram({ .File = "Draw2D.hlsl",
		.Vertex = "VS",
		.Pixel = "PS",
		.Layout = { { "POSITION", 0, RHI::Format::RGB32F, 0 }, { "TEXCOORD", 0, RHI::Format::RG32F, 12 },
			{ "COLOR", 0, RHI::Format::RGBA32F, 20 } } });

	ASSERT_TRUE(target && buffer && plain && fixed && program);
	EXPECT_TRUE(plain->IsAlive());
	device.reset();
	Game->AddRef();
	EXPECT_EQ(Game->Release(), 1u) << "what is still held keeps the game's device alive";
	EXPECT_FALSE(plain->IsAlive());
	EXPECT_FALSE(plain->Native());
}

TEST_F(AttachTest, LettingGoOfATextureLeavesTheGamesBound)
{
	Scope<RHI::Device> device = Attach();
	ASSERT_TRUE(device);
	Ref<RHI::Texture> texture = device->CreateTexture({ .Name = "Ours", .Width = 4, .Height = 4 });
	device->BeginFrame();
	device->SetTexture(0, texture.get(), {});
	device->EndFrame();

	ComPtr<IDirect3DTexture9> own;
	ASSERT_EQ(Game->CreateTexture(4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &own, nullptr), D3D_OK);
	Game->SetTexture(0, own.Get());
	texture.reset();

	ComPtr<IDirect3DBaseTexture9> bound;
	Game->GetTexture(0, &bound);
	EXPECT_EQ(bound.Get(), own.Get());
	Game->SetTexture(0, nullptr);
}

TEST_F(AttachTest, GivesTheDeviceBack)
{
	Attach().reset();
	Game->AddRef();
	EXPECT_EQ(Game->Release(), 1u);
}
