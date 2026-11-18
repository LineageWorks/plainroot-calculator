#include "calculator_engine.hpp"

#include <plainroot/i18n/i18n.h>
#include <libqalculate/Calculator.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <new>
#include <utility>
#include <vector>

namespace plainroot::calculator {
namespace {
#define _(message) plainroot_i18n_gettext_v1("plainroot-calculator", message)

constexpr std::size_t kMaximumGraphExpressionBytes = 256;

EvaluationOptions options_for_angle(CalculatorEngine::AngleUnit angle_unit) {
  auto options = default_user_evaluation_options;
  options.approximation = APPROXIMATION_APPROXIMATE;
  options.parse_options.angle_unit =
      angle_unit == CalculatorEngine::AngleUnit::degrees ? ANGLE_UNIT_DEGREES
                                                         : ANGLE_UNIT_RADIANS;
  return options;
}

bool copy_error_message(Calculator& calculator, std::string* error) {
  for (auto* message = calculator.message(); message != nullptr;
       message = calculator.nextMessage()) {
    if (message->type() != MESSAGE_ERROR) continue;
    if (error != nullptr) *error = message->message();
    return true;
  }
  return false;
}

void use_real_odd_root_powers(MathStructure* expression) {
  if (expression == nullptr) return;
  for (std::size_t index = 0; index < expression->countChildren(); ++index)
    use_real_odd_root_powers(&(*expression)[index]);

  if (!expression->isPower()) return;
  const MathStructure* base = expression->base();
  const MathStructure* exponent = expression->exponent();
  if (base == nullptr || exponent == nullptr || !base->isNumber() ||
      !exponent->isNumber())
    return;

  const Number& base_number = base->number();
  const Number& exponent_number = exponent->number();
  if (!base_number.isReal() || !base_number.isNegative() ||
      base_number.isInfinite() || !exponent_number.isRational() ||
      exponent_number.denominatorIsEven())
    return;

  double value = std::pow(std::abs(base_number.floatValue()),
                          exponent_number.floatValue());
  if (!exponent_number.numeratorIsEven()) value = -value;
  if (std::isfinite(value)) expression->set(value);
}

class ScopedCalculatorControl final {
 public:
  ScopedCalculatorControl(Calculator& calculator, int timeout_milliseconds)
      : calculator_(calculator) {
    calculator_.startControl(timeout_milliseconds);
  }

  ~ScopedCalculatorControl() { calculator_.stopControl(); }

  ScopedCalculatorControl(const ScopedCalculatorControl&) = delete;
  ScopedCalculatorControl& operator=(const ScopedCalculatorControl&) = delete;

 private:
  Calculator& calculator_;
};
}

class CalculatorEngine::State final {
 public:
  Calculator calculator;
};

CalculatorEngine::~CalculatorEngine() { delete state_; }

bool CalculatorEngine::initialize(std::string* error) {
  if (state_ != nullptr) return true;
  try {
    state_ = new State;
  } catch (const std::bad_alloc&) {
    if (error != nullptr) *error = _("Not enough memory to initialize the calculator.");
    return false;
  }

  // Keep the keypad and parsed expression syntax stable across UI locales.
  state_->calculator.useDecimalPoint(true);
  if (!state_->calculator.loadGlobalDefinitions()) {
    if (error != nullptr) *error = _("Unable to load calculator definitions.");
    delete state_;
    state_ = nullptr;
    return false;
  }
  (void)state_->calculator.loadLocalDefinitions();
  return true;
}

bool CalculatorEngine::evaluate(const std::string& expression,
                                std::string* result, std::string* error,
                                AngleUnit angle_unit) {
  if (state_ == nullptr || result == nullptr) {
    if (error != nullptr) *error = _("The calculator is not initialized.");
    return false;
  }
  if (expression.empty()) {
    if (error != nullptr) *error = _("Enter an expression first.");
    return false;
  }

  auto& calculator = state_->calculator;
  calculator.clearMessages();
  const auto evaluation_options = options_for_angle(angle_unit);
  *result = calculator.calculateAndPrint(
      calculator.unlocalizeExpression(expression), 3000,
      evaluation_options);
  if (copy_error_message(calculator, error)) return false;
  if (result->empty()) {
    if (error != nullptr) *error = _("No result was produced.");
    return false;
  }
  return true;
}

bool CalculatorEngine::evaluate_real(const std::string& expression,
                                     double* result, std::string* error,
                                     AngleUnit angle_unit) {
  if (state_ == nullptr || result == nullptr) {
    if (error != nullptr) *error = _("The calculator is not initialized.");
    return false;
  }
  if (expression.empty() || expression.size() > kMaximumGraphExpressionBytes) {
    if (error != nullptr) *error = _("Enter a valid real number.");
    return false;
  }

  auto& calculator = state_->calculator;
  calculator.clearMessages();
  const auto options = options_for_angle(angle_unit);
  MathStructure value;
  if (!calculator.calculate(&value, calculator.unlocalizeExpression(expression),
                            100, options)) {
    if (!copy_error_message(calculator, error) && error != nullptr)
      *error = _("Unable to evaluate the number.");
    return false;
  }
  if (copy_error_message(calculator, error)) return false;
  if (!value.isNumber() || !value.number().isReal() ||
      value.number().isInfinite()) {
    if (error != nullptr) *error = _("Enter a finite real number.");
    return false;
  }

  const double numeric_value = value.number().floatValue();
  if (!std::isfinite(numeric_value)) {
    if (error != nullptr) *error = _("Enter a finite real number.");
    return false;
  }
  *result = numeric_value;
  return true;
}

bool CalculatorEngine::sample_function(
    const std::string& expression, double x_min, double x_max,
    std::size_t sample_count, std::vector<FunctionSample>* samples,
    std::string* error, AngleUnit angle_unit,
    std::chrono::steady_clock::time_point deadline) {
  if (state_ == nullptr || samples == nullptr) {
    if (error != nullptr) *error = _("The calculator is not initialized.");
    return false;
  }
  if (expression.empty() || expression.size() > kMaximumGraphExpressionBytes ||
      !std::isfinite(x_min) || !std::isfinite(x_max) || x_min >= x_max ||
      !std::isfinite(x_max - x_min) || sample_count < 2 ||
      sample_count > kMaximumFunctionSamples) {
    if (error != nullptr) *error = _("Enter a valid function and x range.");
    return false;
  }

  auto& calculator = state_->calculator;
  calculator.clearMessages();
  const auto now = std::chrono::steady_clock::now();
  if (deadline == std::chrono::steady_clock::time_point{})
    deadline = now + kGraphEvaluationBudget;
  if (now >= deadline) {
    if (error != nullptr)
      *error = _("Function plotting exceeded its time limit.");
    return false;
  }

  const auto timeout = std::chrono::duration_cast<std::chrono::milliseconds>(
                           deadline - now)
                           .count();
  if (timeout <= 0) {
    if (error != nullptr)
      *error = _("Function plotting exceeded its time limit.");
    return false;
  }
  ScopedCalculatorControl evaluation_control(
      calculator,
      static_cast<int>(std::min<std::int64_t>(
          timeout, std::numeric_limits<int>::max())));
  const auto options = options_for_angle(angle_unit);
  MathStructure parsed_expression = calculator.parse(
      calculator.unlocalizeExpression(expression), options.parse_options);
  if (calculator.aborted() || std::chrono::steady_clock::now() >= deadline) {
    if (error != nullptr)
      *error = _("Function plotting exceeded its time limit.");
    return false;
  }
  if (copy_error_message(calculator, error)) return false;
  Variable* x_variable = calculator.getVariable("x");
  if (x_variable == nullptr) {
    if (error != nullptr) *error = _("The function must use the variable x.");
    return false;
  }

  std::vector<FunctionSample> candidate;
  try {
    candidate.resize(sample_count);
  } catch (const std::bad_alloc&) {
    if (error != nullptr) *error = _("Not enough memory to sample the function.");
    return false;
  }

  std::size_t valid_sample_count = 0;
  const double x_span = x_max - x_min;
  for (std::size_t index = 0; index < sample_count; ++index) {
    const auto now = std::chrono::steady_clock::now();
    const auto remaining =
        std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now);
    if (remaining.count() <= 0) {
      if (error != nullptr)
        *error = _("Function plotting exceeded its time limit.");
      return false;
    }

    const double fraction = static_cast<double>(index) /
                            static_cast<double>(sample_count - 1);
    const double x_value = x_min + x_span * fraction;
    FunctionSample sample{x_value, 0.0, false};
    MathStructure substituted = parsed_expression;
    (void)substituted.replace(x_variable, MathStructure(x_value));
    use_real_odd_root_powers(&substituted);

    calculator.clearMessages();
    substituted.eval(options);
    const bool aborted = calculator.aborted();
    const auto sample_finished = std::chrono::steady_clock::now();
    if (aborted || sample_finished >= deadline) {
      if (error != nullptr)
        *error = _("Function plotting exceeded its time limit.");
      return false;
    }

    std::string sample_error;
    const bool has_sample_error =
        copy_error_message(calculator, &sample_error);
    if (has_sample_error) {
      candidate[index] = sample;
      continue;
    }

    if (substituted.isNumber() && substituted.number().isReal() &&
        !substituted.number().isInfinite()) {
      const double y_value = substituted.number().floatValue();
      if (std::isfinite(y_value)) {
        sample.y = y_value;
        sample.valid = true;
        ++valid_sample_count;
      }
    }
    candidate[index] = sample;
  }

  if (valid_sample_count == 0) {
    if (error != nullptr)
      *error = _("The function has no real values in this x range.");
    return false;
  }
  samples->swap(candidate);
  return true;
}

}  // namespace plainroot::calculator
