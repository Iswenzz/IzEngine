#pragma once
#include "Editor/Interface/Interface.hpp"

#include "Engine/Core/System/Window.hpp"

namespace IzEngine::Editor
{
	struct AppOptions
	{
		WindowDesc Window = {
			.Title = "IzEngine Editor", .Width = 1600, .Height = 900, .MinWidth = 800, .MinHeight = 500
		};
		RHI::DeviceDesc Device;
		std::filesystem::path Project;
		std::filesystem::path File;
		std::vector<std::filesystem::path> Plugins;
		bool Safe = false; // Starts without plugins, for when one of them keeps the Editor from starting.
	};

	// The window with its device and interface, closed after everything that uses them.
	class Screen
	{
	public:
		Screen(const WindowDesc& window, RHI::DeviceDesc device);
		~Screen();

	private:
		static bool Open(const WindowDesc& window, const RHI::DeviceDesc& device);
	};

	class Service;

	class App
	{
	public:
		explicit App(const AppOptions& options);
		~App();

		static int Run(const std::vector<std::string>& arguments);
		static void Help(std::ostream& out);

		void Begin(std::filesystem::path file = {});
		bool Frame();
		Session& Work();
		Interface& Look();
		static std::filesystem::path Folder();
		static void FindResources();

		bool IsListening() const;
		void Listen(bool on);

	private:
		Scope<Screen> Shown;
		Scope<Session> Scene;
		Scope<Interface> Front;
		Scope<Service> Answers;
		bool Wanted = false;

		void Switch();
		std::chrono::steady_clock::time_point Last = std::chrono::steady_clock::now();
	};
}
