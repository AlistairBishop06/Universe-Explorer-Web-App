#pragma once

#include "engine/ecs/Entity.hpp"

#include <memory>
#include <stdexcept>
#include <typeindex>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace oc::ecs {

class Registry {
public:
  Entity create() {
    if (!freeList_.empty()) {
      const Entity entity = freeList_.back();
      freeList_.pop_back();
      alive_[entity] = true;
      return entity;
    }

    const Entity entity = static_cast<Entity>(alive_.size());
    alive_.push_back(true);
    return entity;
  }

  void destroy(Entity entity) {
    if (!isAlive(entity)) {
      return;
    }

    for (auto& [_, storage] : storages_) {
      storage->erase(entity);
    }
    alive_[entity] = false;
    freeList_.push_back(entity);
  }

  bool isAlive(Entity entity) const {
    return entity < alive_.size() && alive_[entity];
  }

  template <typename Component, typename... Args>
  Component& emplace(Entity entity, Args&&... args) {
    requireAlive(entity);
    auto& storage = storageFor<Component>();
    auto [it, inserted] = storage.components.try_emplace(entity, Component{std::forward<Args>(args)...});
    if (!inserted) {
      it->second = Component{std::forward<Args>(args)...};
    }
    return it->second;
  }

  template <typename Component>
  Component* tryGet(Entity entity) {
    auto* storage = tryStorage<Component>();
    if (!storage) {
      return nullptr;
    }
    const auto it = storage->components.find(entity);
    return it == storage->components.end() ? nullptr : &it->second;
  }

  template <typename Component>
  const Component* tryGet(Entity entity) const {
    const auto* storage = tryStorage<Component>();
    if (!storage) {
      return nullptr;
    }
    const auto it = storage->components.find(entity);
    return it == storage->components.end() ? nullptr : &it->second;
  }

  template <typename Component>
  bool has(Entity entity) const {
    return tryGet<Component>(entity) != nullptr;
  }

  template <typename Component, typename Fn>
  void each(Fn&& fn) {
    auto* storage = tryStorage<Component>();
    if (!storage) {
      return;
    }
    for (auto& [entity, component] : storage->components) {
      if (isAlive(entity)) {
        fn(entity, component);
      }
    }
  }

  std::size_t aliveCount() const {
    return alive_.size() - freeList_.size();
  }

private:
  struct IStorage {
    virtual ~IStorage() = default;
    virtual void erase(Entity entity) = 0;
  };

  template <typename Component>
  struct Storage final : IStorage {
    std::unordered_map<Entity, Component> components;

    void erase(Entity entity) override {
      components.erase(entity);
    }
  };

  void requireAlive(Entity entity) const {
    if (!isAlive(entity)) {
      throw std::runtime_error("attempted to use an invalid ECS entity");
    }
  }

  template <typename Component>
  Storage<Component>& storageFor() {
    const std::type_index type = std::type_index(typeid(Component));
    auto it = storages_.find(type);
    if (it == storages_.end()) {
      it = storages_.emplace(type, std::make_unique<Storage<Component>>()).first;
    }
    return static_cast<Storage<Component>&>(*it->second);
  }

  template <typename Component>
  Storage<Component>* tryStorage() {
    const std::type_index type = std::type_index(typeid(Component));
    const auto it = storages_.find(type);
    return it == storages_.end() ? nullptr : static_cast<Storage<Component>*>(it->second.get());
  }

  template <typename Component>
  const Storage<Component>* tryStorage() const {
    const std::type_index type = std::type_index(typeid(Component));
    const auto it = storages_.find(type);
    return it == storages_.end() ? nullptr : static_cast<const Storage<Component>*>(it->second.get());
  }

  std::vector<bool> alive_;
  std::vector<Entity> freeList_;
  std::unordered_map<std::type_index, std::unique_ptr<IStorage>> storages_;
};

} // namespace oc::ecs

