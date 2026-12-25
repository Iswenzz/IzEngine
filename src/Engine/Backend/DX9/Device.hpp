#pragma once
#include "Buffer.hpp"
#include "StateBlock.hpp"
#include "Texture.hpp"
#include "Program.hpp"
#include "Readback.hpp"
#include "Timer.hpp"

namespace IzEngine::RHI
{
	struct DX9SavedState
	{
		DX9StateBlock Block;
		ComPtr<IDirect3DSurface9> Targets[4];
		ComPtr<IDirect3DSurface9> Depth;
		D3DVIEWPORT9 Viewport = {};
	};

	class DX9Device : public Device
	{
	public:
		uint32_t LiveTextures = 0;
		uint32_t LiveBuffers = 0;
		uint32_t LivePrograms = 0;
		uint64_t LiveTextureBytes = 0;
		uint64_t LiveBufferBytes = 0;
		std::set<DX9Volatile*> Resources;
		std::set<DX9Volatile*> Volatiles;
		// Handed to everything made here, which may outlive the device.
		std::shared_ptr<DX9Device> Self{ this, [](DX9Device*) { } };

		~DX9Device() override;
		bool Initialize(const DeviceDesc& desc);

		Ref<Texture> CreateTexture(const TextureDesc& desc, std::span<const TextureData> data) override;
		Ref<Buffer> CreateBuffer(const BufferDesc& desc, const void* data) override;
		Ref<Program> CreateProgram(const ProgramDesc& desc) override;
		void UpdateBuffer(Buffer& buffer, const void* data, uint32_t size) override;
		void UpdateTexture(Texture& texture, uint32_t mip, uint32_t layer, const TextureData& data,
			const Rect* area) override;
		void GenerateMips(Texture& texture) override;
		void Copy(Texture& target, Texture& source) override;
		Ref<Readback> Read(Texture& texture, uint32_t mip, uint32_t layer) override;

		void SetTargets(std::span<const TargetView> colors, const TargetView& depth) override;
		void ClearColor(uint32_t index, const vec4& color) override;
		void ClearDepth(float depth) override;
		void SetViewport(const Rect& rect) override;
		void SetScissor(const Rect& rect) override;

		void SetProgram(Program* program) override;
		void SetState(const RenderState& state) override;
		void SetTopology(Topology topology) override;
		void SetVertexBuffer(uint32_t slot, Buffer* buffer, uint32_t offset) override;
		void SetIndexBuffer(Buffer* buffer) override;
		void SetConstants(uint32_t slot, const void* data, uint32_t size) override;
		void SetTexture(uint32_t slot, Texture* texture, const Sampler& sampler) override;
		void SetBuffer(uint32_t slot, Buffer* buffer) override;
		void SetStorage(uint32_t slot, Texture* texture, uint32_t mip) override;
		void SetStorage(uint32_t slot, Buffer* buffer) override;

		void Draw(uint32_t vertices, uint32_t first) override;
		void DrawIndexed(uint32_t indices, uint32_t first, uint32_t instances, uint32_t firstInstance) override;
		void Dispatch(uint32_t x, uint32_t y, uint32_t z) override;

		void BeginFrame() override;
		void EndFrame() override;
		void BeginTimer(const std::string& name) override;
		void EndTimer() override;
		const std::vector<TimerResult>& Timers() const override;

		Ref<Texture> BackBuffer() override;
		void Resize(uint32_t width, uint32_t height) override;
		void Present(bool vsync) override;

		bool IsLost() const override;
		bool IsGone() const override;
		bool Restore(bool force) override;
		void BeforeReset() override;
		bool AfterReset() override;
		std::vector<std::string> Messages() override;

		void* NativeDevice() const override;
		void* NativeContext() const override;

		D3DFORMAT FormatOf(Format format, bool target) const;
		void Unbind(const DX9Texture* texture);
		IDirect3DDevice9* Get() const;
		IDirect3D9* Direct3D() const;
		const D3DPRESENT_PARAMETERS& Presentation() const;

	private:
		static constexpr size_t TimerFrames = 4;

		ComPtr<IDirect3D9> Factory;
		ComPtr<IDirect3DDevice9> Handle;
		D3DPRESENT_PARAMETERS Parameters = {};
		HWND OwnWindow = nullptr;
		bool HasWindow = false;
		bool Attached = false;
		bool InScene = false;
		DX9SavedState Saved;
		bool Lost = false;
		bool RgbaTextures = false;

		Ref<Texture> Back;
		DX9TimerFrame Frames[TimerFrames];
		size_t FrameIndex = 0;
		std::vector<TimerResult> Results;
		std::vector<size_t> OpenTimers;

		DX9Program* CurrentProgram = nullptr;
		std::optional<RenderState> CurrentState;
		DX9Texture* BoundTextures[16] = {};
		std::optional<Sampler> BoundSamplers[16];
		DX9Stream Streams[StreamSlots];
		DX9Buffer* IndexSource = nullptr;
		D3DPRIMITIVETYPE Primitive = D3DPT_TRIANGLELIST;
		uint32_t TargetCount = 0;
		std::map<std::pair<uint32_t, uint32_t>, Ref<Texture>> NullTargets;

		bool Create(const DeviceDesc& desc);
		bool Attach(IDirect3DDevice9* device);
		void WrapBackBuffer(const ComPtr<IDirect3DSurface9>& surface);
		void SaveState();
		void RestoreState();
		void Forget();
		void CollectTimers(DX9TimerFrame& frame);
	};
}
