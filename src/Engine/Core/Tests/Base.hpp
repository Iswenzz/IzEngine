#pragma once
#include "Engine/Core/Base.hpp"

#include "Engine/Core/Communication/Event.hpp"

#include <gtest/gtest.h>

inline std::function<void(IzEngine::Event& event)> OnEvent;
