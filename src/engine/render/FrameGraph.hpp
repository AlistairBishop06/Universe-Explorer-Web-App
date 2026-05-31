#pragma once

#include <functional>
#include <string>
#include <vector>

namespace oc {

struct FramePass {
  std::string name;
  std::function<void()> execute;
};

class FrameGraph {
public:
  void addPass(std::string name, std::function<void()> execute = {});
  void clear();
  void execute() const;

  const std::vector<FramePass>& passes() const {
    return passes_;
  }

private:
  std::vector<FramePass> passes_;
};

} // namespace oc

