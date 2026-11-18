#pragma once

#include <cstddef>
#include <chrono>
#include <string>
#include <vector>

namespace plainroot::calculator {

class CalculatorEngine final {
 public:
  enum class AngleUnit { radians, degrees };

  static constexpr std::chrono::milliseconds kGraphEvaluationBudget{350};

  struct FunctionSample {
    double x = 0.0;
    double y = 0.0;
    bool valid = false;
  };

  static constexpr std::size_t kMaximumFunctionSamples = 8193;

  ~CalculatorEngine();
  CalculatorEngine() = default;
  CalculatorEngine(const CalculatorEngine&) = delete;
  CalculatorEngine& operator=(const CalculatorEngine&) = delete;

  bool initialize(std::string* error);
  bool evaluate(const std::string& expression, std::string* result,
                std::string* error,
                AngleUnit angle_unit = AngleUnit::degrees);
  bool evaluate_real(const std::string& expression, double* result,
                     std::string* error,
                     AngleUnit angle_unit = AngleUnit::degrees);
  bool sample_function(const std::string& expression, double x_min,
                       double x_max, std::size_t sample_count,
                       std::vector<FunctionSample>* samples,
                       std::string* error,
                       AngleUnit angle_unit = AngleUnit::degrees,
                       std::chrono::steady_clock::time_point deadline = {});

 private:
  class State;
  State* state_ = nullptr;
};

}  // namespace plainroot::calculator
