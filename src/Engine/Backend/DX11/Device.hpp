#pragma once
#include "Buffer.hpp"
#include "Program.hpp"
#include "Readback.hpp"
#include "Texture.hpp"
#include "Timer.hpp"

namespace IzEngine::RHI
{
	class DX11Device : public Device
	{
	public:
		// Counted from any thread a resource is made or let go on.
		std::atomic<uint32_t> LiveTextures = 0;
		std::atomic<uint32_t> LiveBuffers = 0;
		std::atomic<uint32_t> LivePrograms = 0;
		std::atomic<uint64_t> LiveTextureBytes = 0;
		std::atomic<uint64_t> LiveBufferBytes = 0;
		// Handed to everything made here, which may outlive the device.
		std::shared_ptr<DX11Device> Self{ this, [](DX11Device*) { } };

		~DX11Device() override;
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

		static DX11Formats Formats(Format format);
		static void NameObject(ID3D11DeviceChild* object, const std::string& name);

	private:
		static constexpr size_t TimerFrames = 4;
		static constexpr uint32_t StorageSlots = 8;

		Com<ID3D11Device> Handle;
		Com<ID3D11DeviceContext> Context;
		Com<IDXGISwapChain1> Chain;
		Com<ID3D11InfoQueue> Queue;
		Ref<Texture> Back;

		std::unordered_map<uint64_t, Com<ID3D11RasterizerState>> Rasterizers;
		std::unordered_map<uint64_t, Com<ID3D11DepthStencilState>> DepthStates;
		std::unordered_map<uint32_t, Com<ID3D11BlendState>> Blends;
		std::unordered_map<uint32_t, Com<ID3D11SamplerState>> Samplers;
		Com<ID3D11Buffer> Constants[ConstantSlots];

		DX11TimerFrame Frames[TimerFrames];
		size_t FrameIndex = 0;
		bool IsTiming = false;
		std::vector<TimerResult> Results;
		std::vector<size_t> OpenTimers;

		DX11Program* CurrentProgram = nullptr;
		std::optional<RenderState> CurrentState;
		ID3D11ShaderResourceView* BoundViews[TextureSlots] = {};
		// Owned: a texture may go away between being named and the draw that would have read it.
		Com<ID3D11ShaderResourceView> WantedViews[TextureSlots];
		ID3D11Resource* BoundStorage[StorageSlots] = {};
		ID3D11SamplerState* BoundSamplers[SamplerSlots] = {};
		ID3D11RenderTargetView* BoundTargets[8] = {};
		uint32_t BoundTargetCount = 0;
		ID3D11DepthStencilView* BoundDepth = nullptr;
		D3D11_PRIMITIVE_TOPOLOGY BoundTopology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;

		void CreateBackBuffer();
		void BindViews(bool compute);
		void BindStorage(uint32_t slot, ID3D11Resource* resource, ID3D11UnorderedAccessView* view);
		void ApplyView(uint32_t slot, ID3D11ShaderResourceView* view);
		void Unbind(ID3D11Resource* resource);
		void Forget();
		void CollectTimers(DX11TimerFrame& frame);
		ID3D11RasterizerState* Rasterizer(const RenderState& state);
		ID3D11DepthStencilState* DepthState(const RenderState& state);
		ID3D11BlendState* Blend(const RenderState& state);
		ID3D11SamplerState* SamplerState(const Sampler& sampler);
	};
}
