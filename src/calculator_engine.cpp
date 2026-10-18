#include "calculator_engine.hpp"

#include <plainroot/i18n/i18n.h>
#include <libqalculate/Calculator.h>

#include <new>

namespace plainroot::calculator {
namespace {
#define _(message) plainroot_i18n_gettext_v1("plainroot-calculator", message)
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
  auto evaluation_options = default_user_evaluation_options;
  evaluation_options.parse_options.angle_unit =
      angle_unit == AngleUnit::degrees ? ANGLE_UNIT_DEGREES
                                        : ANGLE_UNIT_RADIANS;
  *result = calculator.calculateAndPrint(
      calculator.unlocalizeExpression(expression), 3000,
      evaluation_options);
  for (auto* message = calculator.message(); message != nullptr;
       message = calculator.nextMessage()) {
    if (message->type() == MESSAGE_ERROR) {
      if (error != nullptr) *error = message->message();
      return false;
    }
  }
  if (result->empty()) {
    if (error != nullptr) *error = _("No result was produced.");
    return false;
  }
  return true;
}

}  // namespace plainroot::calculator
