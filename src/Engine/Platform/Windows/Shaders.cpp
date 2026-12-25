#include "Base.hpp"

#include "Engine/Renderer/Device/Shaders.hpp"

#include <d3dcompiler.h>
#include <wrl/client.h>

namespace IzEngine::RHI
{
	using Microsoft::WRL::ComPtr;

	bool Shaders::Translate(const std::string& text, const std::string& file, const std::string& entry,
		const char* profile, Api api, std::vector<uint8_t>& code, std::string& error)
	{
		ComPtr<ID3DBlob> blob;
		ComPtr<ID3DBlob> messages;
		UINT flags = D3DCOMPILE_OPTIMIZATION_LEVEL3;

		if (api == Api::DX9)
			flags |= D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY;

		const HRESULT result = D3DCompile(text.data(), text.size(), file.c_str(), nullptr, nullptr, entry.c_str(),
			profile, flags, 0, &blob, &messages);
		if (FAILED(result))
		{
			error = messages
				? std::string(static_cast<const char*>(messages->GetBufferPointer()), messages->GetBufferSize())
				: std::format("error {:#x}", static_cast<uint32_t>(result));
			while (!error.empty() && (error.back() == '\0' || error.back() == '\n'))
				error.pop_back();
			return false;
		}
		const auto* bytes = static_cast<const uint8_t*>(blob->GetBufferPointer());
		code.assign(bytes, bytes + blob->GetBufferSize());
		return true;
	}
}
