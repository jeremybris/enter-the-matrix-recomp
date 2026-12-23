#pragma once
// LOCAL (ETM): the game window's Vulkan surface, for gpu/vulkan.cpp; linux/window.cpp
#include <vector>

#include <vulkan/vulkan_core.h>

namespace gpu {

std::vector<const char*> WindowSurfaceExtensions();
VkSurfaceKHR CreateWindowSurface(VkInstance instance);  // null when there is none

}  // namespace gpu
