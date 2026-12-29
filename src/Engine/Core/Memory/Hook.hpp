#pragma once
#include "Engine/Core/Base.hpp"
#include "CodeWriter.hpp"
#include "LiveDetour.hpp"

#define VTABLE(instance, index) (*reinterpret_cast<uintptr_t**>(instance))[index]

namespace IzEngine
{
	// Rehooking in place writes stale bytes over whatever chained on top of us, so Update waits until our patch is gone
	// and the prologue is back, as after a module reload.
	template <typename T>
	class Hook
	{
		using R = typename std::function<T>::result_type;

	public:
		uint64_t Address = 0;
		uint64_t Callback = 0;
		// The detour sets it before its jump goes in, so nobody comes to the callback without.
		union
		{
			uint64_t Trampoline = 0;
			T* Original;
		};
		Scope<LiveDetour> Detour = nullptr;
		bool IsEnabled = false;
		std::array<uint8_t, 8> Pristine = {};
		std::array<uint8_t, 8> Patched = {};

		Hook() = default;
		Hook(T callback) : Hook(0ull, callback) { }
		Hook(T address, T callback) : Hook(reinterpret_cast<uint64_t>(address), callback) { }
		Hook(uint64_t address, T callback) : Hook(address, reinterpret_cast<uint64_t>(callback)) { }
		Hook(uint64_t address, uint64_t callback) : Address(address), Callback(callback) { }

		~Hook()
		{
			Remove();
		}

		void Install()
		{
			IZ_ASSERT(Address, "Hook address is nullptr.");

			if (IsEnabled || !Address)
				return;

			CodeWriter::Look(Address, Pristine);

			Detour = CreateScope<LiveDetour>(Address, Callback, &Trampoline);
			if (!Detour->hook() || !Trampoline)
			{
				Log::WriteLine(Channel::Error, "Failed to hook address {:#x}.", Address);
				Detour.reset();
				Trampoline = 0;
				return;
			}
			IsEnabled = true;
			CodeWriter::Look(Address, Patched);
		}

		void Update(uintptr_t address)
		{
			if (IsEnabled && address == Address)
			{
				std::array<uint8_t, 8> current = {};
				CodeWriter::Look(Address, current);
				if (Patched == Pristine || current != Pristine)
					return;
			}
			Remove();
			Address = address;

			if (!Address)
			{
				Log::WriteLine(Channel::Error, "No address to retarget a hook to; it stays off.");
				return;
			}
			Install();
		}

		void Remove()
		{
			if (!IsEnabled)
				return;
			if (!Detour->unHook())
			{
				Log::WriteLine(Channel::Error, "Failed to unhook address {:#x}.", Address);
				return;
			}
			IsEnabled = false;

			// Kept with the way back, as a thread may still be in the callback.
			static_cast<void>(Detour.release());
		}

		template <typename... Args>
		inline R operator()(Args&&... args)
		{
			IZ_ASSERT(Original, "Calling a hook that is not installed.");
			return Original(std::forward<Args>(args)...);
		}

		inline operator bool() const
		{
			return IsEnabled;
		}
	};
}
