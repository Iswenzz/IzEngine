#pragma once
#include "Graphics.hpp"

namespace IzEngine
{
	// In the tracking space the frame is submitted in.
	struct XRView
	{
		XrPosef Pose{ { 0, 0, 0, 1 }, { 0, 0, 0 } };
		XrFovf Fov{};
	};

	struct XRSwapchain
	{
		XrSwapchain Handle = XR_NULL_HANDLE;
		std::vector<uint64_t> Images;
		int Width = 0;
		int Height = 0;
	};

	// The panel is held in front of the head, or stands in the tracking space at PanelPose. An opaque one
	// ignores its alpha.
	struct XRLayers
	{
		bool Eyes = false;
		XRView Views[2];
		bool Panel = false;
		float PanelDistance = 1.5f;
		vec2 PanelSize{ 1.0f, 1.0f };
		std::optional<XrPosef> PanelPose;
		bool PanelAlpha = true;
	};

	// One binding the interaction profile does not have fails the whole suggestion.
	struct XRBinding
	{
		XrAction Action = XR_NULL_HANDLE;
		const char* Path = nullptr;
	};

	class API OpenXR
	{
	public:
		static inline XRSwapchain EyeSwapchains[2];
		static inline XRSwapchain PanelSwapchain;
		static inline bool Swizzle = false;
		static inline bool PreferSteamVR = false;
		static inline bool WaitForHeadset = false;
		static inline std::function<void(XrSessionState)> OnStateChanged;
		static inline std::function<void()> OnRecentered;

		static bool Initialize(XRGraphics& graphics, std::string& error);
		static void Shutdown();
		static void RequestExtension(const char* name);
		static bool HasExtension(const char* name);
		static bool CreateSession(const glm::ivec2& eyeSize, const glm::ivec2& panelSize, std::string& error);
		static void DestroySession();

		static XrAction CreateAction(const char* name, const char* localized, XrActionType type);
		static void SuggestBindings(const char* profile, std::initializer_list<XRBinding> bindings);
		static void SuggestBindings(const char* profile, std::span<const XRBinding> bindings);
		static bool GetBoolean(XrAction action);
		static float GetFloat(XrAction action);
		static vec2 GetVector2(XrAction action);
		static bool GetPose(XrAction action, XrPosef& pose);
		static bool FloorHeight(float& height);

		static void PollEvents();
		static bool BeginFrame();
		static void EndFrame(const XRLayers& layers);
		static uint64_t Acquire(XRSwapchain& swapchain);
		static void Release(XRSwapchain& swapchain);

		static bool Ended();
		static bool Running();
		static bool Focused();
		static bool FrameOpen();
		static bool ShouldRender();
		static bool Located();
		static const XRView& View(int eye);
		static const XrPosef& Head();
		static glm::ivec2 RecommendedSize();
		static glm::ivec2 MaximumSize();
		static const std::string& RuntimeName();
		static const std::string& SystemName();
		static const char* StateName(XrSessionState state);
		static PFN_xrVoidFunction Function(const char* name);

	private:
		static inline XrInstance Instance = XR_NULL_HANDLE;
		static inline XrSystemId System = XR_NULL_SYSTEM_ID;
		static inline XrSession Session = XR_NULL_HANDLE;
		static inline XrSpace LocalSpace = XR_NULL_HANDLE;
		static inline XrSpace ViewSpace = XR_NULL_HANDLE;
		static inline XrSpace StageSpace = XR_NULL_HANDLE;
		static inline XrSessionState State = XR_SESSION_STATE_UNKNOWN;
		static inline XrEnvironmentBlendMode BlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
		static inline XrViewConfigurationView Configurations[2] = {};
		static inline XRGraphics* Graphics = nullptr;
		static inline XrActionSet Actions = XR_NULL_HANDLE;
		static inline std::vector<std::pair<XrAction, XrSpace>> PoseSpaces;
		static inline std::string Runtime;
		static inline std::string Headset;
		static inline std::vector<std::string> Requested;
		static inline std::vector<std::string> Enabled;
		static inline bool Redirected = false;

		static inline bool Started = false;
		static inline bool Exiting = false;
		static inline bool Open = false;
		static inline bool Synced = false;
		static inline XrFrameState Frame{ XR_TYPE_FRAME_STATE };
		static inline XRView Views[2];
		static inline XrPosef HeadPose{ { 0, 0, 0, 1 }, { 0, 0, 0 } };
		static inline bool HasPose = false;

		static bool SelectRuntime(std::string& error);
		static bool CreateInstance(XRGraphics& graphics, std::string& error);
		static bool CreateSwapchain(XRSwapchain& swapchain, int64_t format, const glm::ivec2& size);
		static void DestroySwapchain(XRSwapchain& swapchain);
		static void Locate();
		static void SyncActions();
		static XrPath Path(const char* path);
		static bool Check(XrResult result, const char* what);
	};
}
