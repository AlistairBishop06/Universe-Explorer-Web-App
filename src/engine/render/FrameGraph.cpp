#include "engine/render/FrameGraph.hpp"

namespace oc {

void FrameGraph::addPass(std::string name, std::function<void()> execute) {
  passes_.push_back({std::move(name), std::move(execute)});
}

void FrameGraph::clear() {
  passes_.clear();
}

void FrameGraph::execute() const {
  for (const FramePass& pass : passes_) {
    if (pass.execute) {
      pass.execute();
    }
  }
}

} // namespace oc

