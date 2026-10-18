#pragma once

#include <string>

namespace plainroot::calculator {

class CalculatorEngine final {
 public:
  enum class AngleUnit { radians, degrees };

  ~CalculatorEngine();
  CalculatorEngine() = default;
  CalculatorEngine(const CalculatorEngine&) = delete;
  CalculatorEngine& operator=(const CalculatorEngine&) = delete;

  bool initialize(std::string* error);
  bool evaluate(const std::string& expression, std::string* result,
                std::string* error,
                AngleUnit angle_unit = AngleUnit::degrees);

 private:
  class State;
  State* state_ = nullptr;
};

}  // namespace plainroot::calculator
