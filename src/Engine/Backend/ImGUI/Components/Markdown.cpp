#include "Components.hpp"

#include "Engine/Core/System/System.hpp"

namespace ImGui
{
	MarkdownConfig MarkConfig;

	static void OpenLink(MarkdownLinkCallbackData data)
	{
		std::string url(data.link, data.linkLength);
		if (!data.isImage)
			IzEngine::System::Shell(url);
	}

	static MarkdownImageData ShowImage(MarkdownLinkCallbackData data)
	{
		ImTextureRef image = GetIO().Fonts->TexID;
		MarkdownImageData imageData;

		imageData.isValid = true;
		imageData.useLinkCallback = false;
		imageData.user_texture_id = image.GetTexID();
		imageData.size = { 40.0f, 20.0f };

		const auto contentSize = GetContentRegionAvail();
		if (imageData.size.x > contentSize.x)
		{
			const float ratio = imageData.size.y / imageData.size.x;
			imageData.size.x = contentSize.x;
			imageData.size.y = contentSize.x * ratio;
		}
		return imageData;
	}

	static void Format(const MarkdownFormatInfo& info, bool start)
	{
		defaultMarkdownFormatCallback(info, start);

		switch (info.type)
		{
		case MarkdownFormatType::LINK:
			start ? PushStyleColor(ImGuiCol_Text, GetStyle().Colors[ImGuiCol_ButtonActive]) : PopStyleColor();
			break;
		}
	}

	void InitializeMarkdown()
	{
		MarkConfig = {};
		MarkConfig.linkIcon = ICON_FA_LINK;
		MarkConfig.linkCallback = OpenLink;
		MarkConfig.imageCallback = ShowImage;
		MarkConfig.formatCallback = Format;
		MarkConfig.headingFormats[0] = { H1, true };
		MarkConfig.headingFormats[1] = { H2, true };
		MarkConfig.headingFormats[2] = { H3, false };
	}

	void Markdown(const std::string& markdown)
	{
		Markdown(markdown.c_str(), markdown.size(), MarkConfig);
	}
}
