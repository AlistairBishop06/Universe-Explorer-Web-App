#pragma once

#include "engine/core/Types.hpp"

#include <limits>

namespace oc::ecs {

using Entity = u32;

inline constexpr Entity nullEntity = std::numeric_limits<Entity>::max();

struct EntityHandle {
  Entity id{nullEntity};

  explicit operator bool() const {
    return id != nullEntity;
  }
};

} // namespace oc::ecs

