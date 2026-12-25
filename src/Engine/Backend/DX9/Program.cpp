#include "Program.hpp"
#include "Device.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Renderer/Device/Shaders.hpp"

namespace IzEngine::RHI
{
	DX9Program::~DX9Program()
	{
		const auto owner = Owner.lock();
		if (!owner)
			return;

		owner->Resources.erase(this);
		owner->LivePrograms--;
	}

	void DX9Program::Release()
	{
		Vertex.Reset();
		Pixel.Reset();
		Layout.Reset();
	}

	// Shaders live through a reset.
	bool DX9Program::Recreate()
	{
		return true;
	}

	static BYTE DeclarationType(Format format)
	{
		switch (format)
		{
		case Format::RG32F:
			return D3DDECLTYPE_FLOAT2;
		case Format::RGB32F:
			return D3DDECLTYPE_FLOAT3;
		case Format::RGBA32F:
			return D3DDECLTYPE_FLOAT4;
		case Format::RGBA8:
			return D3DDECLTYPE_UBYTE4N;
		case Format::RGBA8U:
			return D3DDECLTYPE_UBYTE4;
		case Format::RGBA16F:
			return D3DDECLTYPE_FLOAT16_4;
		case Format::RG16F:
			return D3DDECLTYPE_FLOAT16_2;
		default:
			return D3DDECLTYPE_FLOAT1;
		}
	}

	static BYTE DeclarationUsage(std::string_view semantic)
	{
		if (semantic == "POSITION")
			return D3DDECLUSAGE_POSITION;
		if (semantic == "NORMAL")
			return D3DDECLUSAGE_NORMAL;
		if (semantic == "TANGENT")
			return D3DDECLUSAGE_TANGENT;
		if (semantic == "COLOR")
			return D3DDECLUSAGE_COLOR;
		return D3DDECLUSAGE_TEXCOORD;
	}

	Ref<Program> DX9Device::CreateProgram(const ProgramDesc& desc)
	{
		auto program = CreateRef<DX9Program>();
		program->Desc = desc;
		std::vector<uint8_t> code;
		std::string error;
		const auto fail = [&](const std::string& entry) -> Ref<Program>
		{
			Log::WriteLine(Channel::Error, "DX9: shader {} {} failed: {}", desc.File, entry, error);
			return nullptr;
		};
		if (!desc.Compute.empty())
			return nullptr;
		if (!Shaders::Compile(desc, desc.Vertex, "vs_3_0", Api::DX9, code, error)
			|| FAILED(Handle->CreateVertexShader(reinterpret_cast<const DWORD*>(code.data()), &program->Vertex)))
			return fail(desc.Vertex);
		if (!desc.Pixel.empty()
			&& (!Shaders::Compile(desc, desc.Pixel, "ps_3_0", Api::DX9, code, error)
				|| FAILED(Handle->CreatePixelShader(reinterpret_cast<const DWORD*>(code.data()), &program->Pixel))))
			return fail(desc.Pixel);

		if (!desc.Layout.empty())
		{
			std::vector<D3DVERTEXELEMENT9> elements;
			for (const VertexElement& element : desc.Layout)
				elements.push_back({ static_cast<WORD>(element.Slot), static_cast<WORD>(element.Offset),
					DeclarationType(element.Format), D3DDECLMETHOD_DEFAULT, DeclarationUsage(element.Semantic),
					static_cast<BYTE>(element.Index) });

			std::ranges::stable_sort(elements, [](const D3DVERTEXELEMENT9& a, const D3DVERTEXELEMENT9& b)
				{ return std::pair(a.Stream, a.Offset) < std::pair(b.Stream, b.Offset); });
			elements.push_back(D3DDECL_END());

			if (FAILED(Handle->CreateVertexDeclaration(elements.data(), &program->Layout)))
			{
				error = "the vertex layout was refused";
				return fail(desc.Vertex);
			}
		}
		program->Owner = Self;
		Resources.insert(program.get());
		LivePrograms++;
		return program;
	}
}
