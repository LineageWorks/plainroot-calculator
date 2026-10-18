#pragma once

#include <string>

namespace plainroot::calculator {

class CalculatorEngine final {
 public:
  ~CalculatorEngine();
  CalculatorEngine() = default;
  CalculatorEngine(const CalculatorEngine&) = delete;
  CalculatorEngine& operator=(const CalculatorEngine&) = delete;

  bool initialize(std::string* error);
  bool evaluate(const std::string& expression, std::string* result,
                std::string* error);

 private:
  class State;
  State* state_ = nullptr;
};

}  // namespace plainroot::calculator
