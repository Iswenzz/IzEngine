#include "StateBlock.hpp"

namespace IzEngine::RHI
{
	void DX9StateBlock::Capture(IDirect3DDevice9* device)
	{
		if (!Block && FAILED(device->CreateStateBlock(D3DSBT_ALL, &Block)))
			return;

		Block->Capture();
	}

	void DX9StateBlock::Apply()
	{
		if (Block)
			Block->Apply();
	}

	void DX9StateBlock::Release()
	{
		Block.Reset();
	}
}
