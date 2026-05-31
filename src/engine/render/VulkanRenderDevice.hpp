#pragma once

#include "engine/render/RenderDevice.hpp"

namespace oc {

std::unique_ptr<RenderDevice> createVulkanRenderDevice();

} // namespace oc

