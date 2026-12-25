#include "Program.hpp"
#include "Device.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Renderer/Device/Shaders.hpp"

namespace IzEngine::RHI
{
	DX11Program::~DX11Program()
	{
		if (const auto owner = Owner.lock())
			owner->LivePrograms--;
	}

	Ref<Program> DX11Device::CreateProgram(const ProgramDesc& desc)
	{
		auto program = CreateRef<DX11Program>();
		program->Desc = desc;
		std::vector<uint8_t> code;
		std::string error;
		const auto fail = [&](const std::string& entry) -> Ref<Program>
		{
			Log::WriteLine(Channel::Error, "DX11: shader {} {} failed: {}", desc.File, entry, error);
			return nullptr;
		};

		if (!desc.Compute.empty())
		{
			if (!Shaders::Compile(desc, desc.Compute, "cs_5_0", Api::DX11, code, error)
				|| FAILED(Handle->CreateComputeShader(code.data(), code.size(), nullptr, &program->Compute)))
				return fail(desc.Compute);
		}
		else
		{
			if (!Shaders::Compile(desc, desc.Vertex, "vs_5_0", Api::DX11, code, error)
				|| FAILED(Handle->CreateVertexShader(code.data(), code.size(), nullptr, &program->Vertex)))
				return fail(desc.Vertex);

			if (!desc.Layout.empty())
			{
				std::vector<D3D11_INPUT_ELEMENT_DESC> elements;
				for (const VertexElement& element : desc.Layout)
					elements.push_back(
						{ element.Semantic, element.Index, Formats(element.Format).View, element.Slot, element.Offset,
							element.PerInstance ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA,
							element.PerInstance ? 1u : 0u });
				if (FAILED(Handle->CreateInputLayout(elements.data(), static_cast<UINT>(elements.size()), code.data(),
						code.size(), &program->Layout)))
				{
					error = "the vertex layout does not match";
					return fail(desc.Vertex);
				}
			}
			if (!desc.Pixel.empty())
			{
				if (!Shaders::Compile(desc, desc.Pixel, "ps_5_0", Api::DX11, code, error)
					|| FAILED(Handle->CreatePixelShader(code.data(), code.size(), nullptr, &program->Pixel)))
					return fail(desc.Pixel);
			}
		}
		program->Owner = Self;
		LivePrograms++;
		return program;
	}
}
