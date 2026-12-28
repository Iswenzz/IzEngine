#pragma once
#include "Engine/Core/Reflection/Property.hpp"
#include "Engine/Renderer/Device/Device.hpp"

namespace IzEngine::Render
{
	class Frame;

	// One step of a frame. Reads and Writes name the pictures it takes and leaves: what nobody reads is not drawn, and a
	// "?" after a name means it can do without. One that writes nothing is always drawn. The engine's own pictures are
	// Color, Normal, Surface, Light, Velocity and Depth, Scene for the light of the frame and Output for its colours.
	class API Pass
	{
	public:
		std::string Name;
		std::vector<std::string> Reads;
		std::vector<std::string> Writes;
		bool InReflections = false; // Whether reflection probes see it too.
		bool Shakes = false;		// It wants the view moved by parts of a pixel, another way each frame.

		virtual ~Pass() = default;
		virtual bool Wanted(Frame& frame);
		virtual void Draw(Frame& frame) = 0;
		virtual void Programs(Frame& frame, std::vector<RHI::ProgramDesc>& programs);
	};

	class API PassList
	{
	public:
		std::vector<Scope<Pass>> Passes;

		PassList() = default;
		PassList(PassList&&) = default;
		PassList(const PassList&) = delete;
		PassList& operator=(PassList&&) = default;
		PassList& operator=(const PassList&) = delete;

		void Add(Scope<Pass> pass);
		void Add(const std::string& own);
		bool Before(const std::string& name, Scope<Pass> pass);
		bool After(const std::string& name, Scope<Pass> pass);
		bool Replace(const std::string& name, Scope<Pass> pass);
		bool Remove(const std::string& name);
		Pass* Find(const std::string& name) const;

	private:
		std::vector<Scope<Pass>>::iterator At(const std::string& name);
	};

	// How a whole frame is drawn. The looks named here are used where the scene names none.
	struct Pipeline
	{
		std::string Name;
		std::string Help;
		std::function<void(PassList& list)> Build;
		Pick Surface;
		Pick Lighting;
		Pick Tone;
		std::vector<Pick> Effects;
		bool Hidden = false; // Not for scenes to pick.
	};

	enum class PassPlace : int
	{
		Before,
		After,
		Instead,
	};

	// A pass put into pipelines that are there already: into every one that has the pass Of, or into one alone.
	struct PassAddition
	{
		std::string Name;
		PassPlace Place = PassPlace::After;
		std::string Of;
		std::function<Scope<Pass>()> Make;
		std::string Pipeline;
		bool Enabled = true;
	};

	class API Pipelines
	{
	public:
		static constexpr const char* Usual = "Default";

		static const Pipeline* Find(const std::string& name);
		static std::vector<std::string> Names();
		static Scope<Pass> Make(const std::string& pass);
		static std::vector<std::string> PassNames();
	};
}
