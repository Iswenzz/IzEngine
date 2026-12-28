#include "Base.hpp"

#include "Engine/Core/Input/Mouse.hpp"
#include "Engine/Core/System/Dialog.hpp"
#include "Engine/Core/System/Window.hpp"
#include "Unicode.hpp"

#include <shobjidl.h>
#include <wrl/client.h>

namespace IzEngine
{
	using Microsoft::WRL::ComPtr;

	static void OpenAt(IFileDialog& dialog, const std::filesystem::path& start)
	{
		std::error_code code;
		const bool folder = std::filesystem::is_directory(start, code);
		const std::filesystem::path at =
			std::filesystem::absolute(folder ? start : start.parent_path(), code).make_preferred();

		ComPtr<IShellItem> item;
		if (SUCCEEDED(SHCreateItemFromParsingName(at.c_str(), nullptr, IID_PPV_ARGS(&item))))
			dialog.SetFolder(item.Get());
		if (!folder)
			dialog.SetFileName(start.filename().c_str());
	}

	static void SetKinds(IFileDialog& dialog, const FileKinds& kinds, bool save)
	{
		std::vector<std::pair<std::wstring, std::wstring>> names;
		for (const auto& [label, pattern] : kinds)
			names.emplace_back(Unicode::Widen(label), Unicode::Widen(pattern));

		std::vector<COMDLG_FILTERSPEC> filters;
		for (const auto& [label, pattern] : names)
			filters.push_back({ label.c_str(), pattern.c_str() });
		if (filters.empty())
			return;

		dialog.SetFileTypes(static_cast<UINT>(filters.size()), filters.data());

		const std::wstring first = names.front().second.substr(0, names.front().second.find(L';'));
		if (save && first.size() > 2)
			dialog.SetDefaultExtension(first.c_str() + 2);
	}

	static std::filesystem::path Ask(const CLSID& kind, DWORD extra, const std::string& title, const FileKinds& kinds,
		const std::filesystem::path& start)
	{
		if (Window::IsHidden)
			return {};

		Mouse::Hold(false);
		CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

		ComPtr<IFileDialog> dialog;
		if (FAILED(CoCreateInstance(kind, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
			return {};

		DWORD options = 0;
		dialog->GetOptions(&options);
		dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | extra);
		dialog->SetTitle(Unicode::Widen(title).c_str());
		SetKinds(*dialog.Get(), kinds, kind == CLSID_FileSaveDialog);

		if (!start.empty())
			OpenAt(*dialog.Get(), start);

		ComPtr<IShellItem> chosen;
		PWSTR path = nullptr;

		if (dialog->Show(static_cast<HWND>(Window::Handle)) != S_OK || FAILED(dialog->GetResult(&chosen))
			|| FAILED(chosen->GetDisplayName(SIGDN_FILESYSPATH, &path)))
			return {};

		std::filesystem::path result(path);
		CoTaskMemFree(path);
		return result;
	}

	std::filesystem::path Dialog::Open(const std::string& title, const FileKinds& kinds,
		const std::filesystem::path& start)
	{
		return Ask(CLSID_FileOpenDialog, 0, title, kinds, start);
	}

	std::filesystem::path Dialog::Save(const std::string& title, const FileKinds& kinds,
		const std::filesystem::path& start)
	{
		return Ask(CLSID_FileSaveDialog, 0, title, kinds, start);
	}

	std::filesystem::path Dialog::Folder(const std::string& title, const std::filesystem::path& start)
	{
		return Ask(CLSID_FileOpenDialog, FOS_PICKFOLDERS, title, {}, start);
	}

	// Also before there is a window.
	void Dialog::Message(const std::string& title, const std::string& text)
	{
		if (!Window::IsHidden)
			MessageBoxW(static_cast<HWND>(Window::Handle), Unicode::Widen(text).c_str(), Unicode::Widen(title).c_str(),
				MB_OK | MB_ICONINFORMATION);
	}
}
