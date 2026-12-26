#include "Engine/Common.hpp"

#include "Engine/Core/Tests/Base.hpp"

using namespace IzEngine;

constexpr int Side = 128;

class FramesTest : public testing::TestWithParam<RHI::Api>
{
protected:
	HWND Hidden = nullptr;
	std::vector<uint8_t> Pixels;
	RHI::Format Order = RHI::Format::Unknown;

	void SetUp() override
	{
		Hidden = CreateWindowExA(0, "STATIC", "Frames", WS_POPUP, 0, 0, Side, Side, nullptr, nullptr, nullptr, nullptr);
		Window::Swap(Hidden);
		ASSERT_EQ(Window::Size, vec2(Side));
	}

	void TearDown() override
	{
		OnEvent = nullptr;
		if (Renderer::Active)
			Renderer::Shutdown();
		if (Hidden)
			DestroyWindow(Hidden);
	}

	bool Start()
	{
		return Renderer::Initialize({ .Api = GetParam(), .Software = GetParam() == RHI::Api::DX11, .Debug = true },
			{ .Persist = false });
	}

	void Draw(const std::function<void()>& draw)
	{
		Pixels.clear();
		OnEvent = [&](Event&)
		{
			draw();
			Draw2D::End();

			const Ref<RHI::Texture> back = Renderer::Device()->BackBuffer();
			const Ref<RHI::Readback> read = back ? Renderer::Device()->Read(*back) : nullptr;

			if (read && read->Read(Pixels, true))
				Order = read->Format;
			Draw2D::Begin(Window::Size);
		};
		Renderer::Frame();
		OnEvent = nullptr;
	}

	vec3 At(int x, int y, int width = Side) const
	{
		const uint8_t* pixel = &Pixels[(static_cast<size_t>(y) * width + x) * 4];
		const bool swapped = Order == RHI::Format::BGRA8;
		return vec3(pixel[swapped ? 2 : 0], pixel[1], pixel[swapped ? 0 : 2]);
	}
};

static std::vector<RHI::Api> Apis()
{
	std::vector<RHI::Api> apis;
#ifdef GRAPHICS_API_DX9
	apis.push_back(RHI::Api::DX9);
#endif
#ifdef GRAPHICS_API_DX11
	apis.push_back(RHI::Api::DX11);
#endif
	return apis;
}

INSTANTIATE_TEST_SUITE_P(Apis, FramesTest, testing::ValuesIn(Apis()),
	[](const auto& info) { return info.param == RHI::Api::DX9 ? "DX9" : "DX11"; });

TEST_P(FramesTest, DrawsShapesOnBlack)
{
	if (!Start())
		GTEST_SKIP() << "no such device here";

	for (int i = 0; i < 3; i++)
	{
		Draw([] { Draw2D::DrawQuad(vec3(16, 16, 0), vec2(32), vec4(1.0f, 0.5f, 0.0f, 1.0f)); });
		ASSERT_EQ(Pixels.size(), Side * Side * 4u);
		EXPECT_EQ(At(8, 8), vec3(0.0f));
		EXPECT_EQ(At(20, 20).x, 255.0f);
		EXPECT_EQ(At(20, 20).z, 0.0f);
	}
	EXPECT_TRUE(Renderer::Device()->Messages().empty());
}

TEST_P(FramesTest, FollowsTheWindowsSize)
{
	if (!Start())
		GTEST_SKIP() << "no such device here";

	Draw([] { });
	SetWindowPos(Hidden, nullptr, 0, 0, 200, 100, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	Window::Update(Hidden, WM_SIZE, SIZE_RESTORED, MAKELPARAM(200, 100));
	Draw([] { Draw2D::DrawQuad(vec3(190, 90, 0), vec2(10), vec4(1.0f)); });
	ASSERT_EQ(Pixels.size(), 200u * 100 * 4);
	EXPECT_EQ(At(195, 95, 200), vec3(255.0f));
	EXPECT_EQ(UI::Screen.Size, vec2(200, 100));
	EXPECT_EQ(UI::Size, 100.0f / SCREEN_HEIGHT);

	Window::Update(Hidden, WM_SIZE, SIZE_MINIMIZED, 0);
	Draw([] { });
	EXPECT_TRUE(Pixels.empty()) << "nothing is drawn while there is no window to see";
	Window::Update(Hidden, WM_SIZE, SIZE_RESTORED, MAKELPARAM(200, 100));
	Draw([] { });
	EXPECT_FALSE(Pixels.empty());
	EXPECT_TRUE(Renderer::Device()->Messages().empty());
}

TEST_P(FramesTest, StartsAgain)
{
	for (int i = 0; i < 2; i++)
	{
		if (!Start())
			GTEST_SKIP() << "no such device here";

		EXPECT_TRUE(UI::Active);
		Draw([] { Draw2D::DrawQuad(vec3(0), vec2(Side), vec4(1.0f)); });
		ASSERT_FALSE(Pixels.empty());
		EXPECT_EQ(At(64, 64), vec3(255.0f));
		Renderer::Shutdown();
		EXPECT_FALSE(Renderer::Device());
		EXPECT_FALSE(UI::Active);
		Renderer::Frame();
	}
}

TEST_P(FramesTest, GoesOnWithAnotherDevice)
{
	if (!Start())
		GTEST_SKIP() << "no such device here";

	const auto add = []
	{
		constexpr uint32_t green = 0xFF00FF00;
		const RHI::TextureData pixel = { &green, 4, 4 };
		const Ref<RHI::Texture> texture = Renderer::Device()->CreateTexture({ .Name = "Green" }, { &pixel, 1 });

		Textures::Add("green", texture);
		return texture;
	};
	HUD hud("green", 0, 0, 1, 0.5f, vec4(1.0f));

	hud.SetSizing(Sizing::Percent, Sizing::Percent);
	Text text("Text", FONT_OPENSANS, 0, 240, 6, vec4(1.0f));
	const auto draw = [&]
	{
		hud.Render();
		text.Render();
	};
	const Ref<RHI::Texture> first = add();

	Draw(draw);
	ASSERT_FALSE(Pixels.empty());
	EXPECT_EQ(At(64, 8), vec3(0.0f, 255.0f, 0.0f));

	const std::vector<uint8_t> before = Pixels;
	for (int i = 0; i < 3; i++)
	{
		ASSERT_TRUE(Renderer::Restart());
		EXPECT_FALSE(first->IsAlive());
		EXPECT_TRUE(add()->IsAlive());
		Draw(draw);
		EXPECT_TRUE(Pixels == before) << "device " << i + 2;
	}
	EXPECT_TRUE(Renderer::Device()->Messages().empty());
}

#ifdef GRAPHICS_API_DX9
	#include "Engine/Backend/DX9/Base.hpp"

using Microsoft::WRL::ComPtr;

static ComPtr<IDirect3DDevice9> CreateGame(HWND window, D3DPRESENT_PARAMETERS& parameters)
{
	ComPtr<IDirect3D9> factory;
	factory.Attach(Direct3DCreate9(D3D_SDK_VERSION));
	parameters = {};
	parameters.BackBufferWidth = parameters.BackBufferHeight = Side;
	parameters.BackBufferFormat = D3DFMT_X8R8G8B8;
	parameters.SwapEffect = D3DSWAPEFFECT_COPY;
	parameters.hDeviceWindow = window;
	parameters.Windowed = TRUE;

	ComPtr<IDirect3DDevice9> game;
	if (factory)
		factory->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING,
			&parameters, &game);
	return game;
}

static void DrawOverGame()
{
	Draw2D::DrawQuad(vec3(0), vec2(64), vec4(1.0f, 0.0f, 0.0f, 1.0f));
	ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(32, 32), ImVec2(96, 96), IM_COL32(0, 255, 0, 255));
}

static void ExpectDrawnOver(IDirect3DDevice9* game)
{
	ComPtr<IDirect3DSurface9> back;
	ComPtr<IDirect3DSurface9> copy;

	game->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
	game->CreateOffscreenPlainSurface(Side, Side, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr);
	ASSERT_EQ(game->GetRenderTargetData(back.Get(), copy.Get()), D3D_OK);

	D3DLOCKED_RECT locked = {};
	ASSERT_EQ(copy->LockRect(&locked, nullptr, D3DLOCK_READONLY), D3D_OK);
	const auto at = [&](int x, int y)
	{
		return *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(locked.pBits) + y * locked.Pitch + x * 4)
			& 0xFFFFFF;
	};
	EXPECT_EQ(at(120, 4), 0x0000C8u) << "the game's own picture";
	EXPECT_EQ(at(4, 60), 0xFF0000u) << "the 2D drawing over it";
	EXPECT_EQ(at(40, 40), 0x00FF00u) << "the interface over that";
	copy->UnlockRect();
}

TEST_P(FramesTest, DrawsOverAGame)
{
	if (GetParam() != RHI::Api::DX9)
		GTEST_SKIP() << "only DX9 draws through a device of somebody else's";

	D3DPRESENT_PARAMETERS parameters;
	const ComPtr<IDirect3DDevice9> game = CreateGame(Hidden, parameters);
	if (!game)
		GTEST_SKIP() << "no Direct3D 9 card here";

	ASSERT_TRUE(Renderer::Initialize({ .Api = RHI::Api::DX9, .Native = game.Get() }, { .Persist = false }));

	const auto frame = [&]
	{
		game->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 0, 200), 1.0f, 0);
		game->BeginScene();
		OnEvent = [](Event&) { DrawOverGame(); };
		Renderer::Frame();
		OnEvent = nullptr;
		EXPECT_EQ(game->EndScene(), D3D_OK);
		ExpectDrawnOver(game.Get());
	};
	frame();
	Renderer::BeforeReset();
	ASSERT_EQ(game->Reset(&parameters), D3D_OK) << "something was not let go of";
	EXPECT_TRUE(Renderer::AfterReset());
	frame();
	Renderer::Shutdown();
	game->AddRef();
	EXPECT_EQ(game->Release(), 1u);
}

using EndScene = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*);
static EndScene GameEndScene = nullptr;

static int HookCalls = 0;

static HRESULT STDMETHODCALLTYPE HookedEndScene(IDirect3DDevice9* game)
{
	HookCalls++;
	Renderer::Frame();
	return GameEndScene(game);
}

static EndScene SwapEndScene(IDirect3DDevice9* game, EndScene function)
{
	EndScene* entry = &(*reinterpret_cast<EndScene**>(game))[42];
	DWORD access = 0;

	VirtualProtect(entry, sizeof(EndScene), PAGE_EXECUTE_READWRITE, &access);
	const EndScene before = std::exchange(*entry, function);
	VirtualProtect(entry, sizeof(EndScene), access, &access);
	return before;
}

// A game client draws from a hook on EndScene, which the game also calls outside of a scene.
TEST_P(FramesTest, DrawsFromAHookOnEndScene)
{
	if (GetParam() != RHI::Api::DX9)
		GTEST_SKIP() << "only DX9 draws through a device of somebody else's";

	D3DPRESENT_PARAMETERS parameters;
	const ComPtr<IDirect3DDevice9> game = CreateGame(Hidden, parameters);
	if (!game)
		GTEST_SKIP() << "no Direct3D 9 card here";

	ASSERT_TRUE(Renderer::Initialize({ .Api = RHI::Api::DX9, .Native = game.Get() }, { .Persist = false }));
	GameEndScene = SwapEndScene(game.Get(), HookedEndScene);

	int drawn = 0;
	OnEvent = [&](Event&)
	{
		drawn++;
		DrawOverGame();
	};
	for (const bool inScene : { true, false, true })
	{
		game->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 0, 200), 1.0f, 0);
		if (inScene)
			game->BeginScene();

		drawn = HookCalls = 0;
		game->EndScene();
		EXPECT_EQ(drawn, 1);
		EXPECT_EQ(HookCalls, 1);
		ExpectDrawnOver(game.Get());
	}
	OnEvent = nullptr;
	SwapEndScene(game.Get(), GameEndScene);
}
#endif
