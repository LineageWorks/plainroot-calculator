#include "calculator_engine.hpp"

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using plainroot::calculator::CalculatorEngine;
using Sample = CalculatorEngine::FunctionSample;

bool expect(bool condition, const char *message,
            const std::string &error = {}) {
  if (condition)
    return true;
  std::fprintf(stderr, "calculator graph sampling: %s", message);
  if (!error.empty())
    std::fprintf(stderr, ": %s", error.c_str());
  std::fprintf(stderr, "\n");
  return false;
}

bool same_samples(const std::vector<Sample> &left,
                  const std::vector<Sample> &right) {
  if (left.size() != right.size())
    return false;
  for (std::size_t index = 0; index < left.size(); ++index) {
    if (left[index].x != right[index].x || left[index].y != right[index].y ||
        left[index].valid != right[index].valid)
      return false;
  }
  return true;
}

} // namespace

int main() {
  CalculatorEngine engine;
  std::string error;
  if (!expect(engine.initialize(&error), "initializes the calculator", error))
    return 1;

  std::vector<Sample> samples{{99.0, 99.0, true}};
  if (!expect(engine.sample_function("x^2", -2.0, 2.0, 5, &samples, &error,
                                     CalculatorEngine::AngleUnit::radians),
              "samples a finite function", error))
    return 2;
  if (!expect(samples.size() == 5 && samples[0].x == -2.0 &&
                  samples[0].y == 4.0 && samples[0].valid &&
                  samples[2].x == 0.0 && samples[2].y == 0.0 &&
                  samples[2].valid && samples[4].x == 2.0 &&
                  samples[4].y == 4.0 && samples[4].valid,
              "returns ordered values at the requested sample positions"))
    return 3;

  const auto previous_samples = samples;
  const auto expired_deadline = std::chrono::steady_clock::now() -
                                std::chrono::milliseconds(1);
  if (!expect(!engine.sample_function(
                  "x", -1.0, 1.0, 5, &samples, &error,
                  CalculatorEngine::AngleUnit::radians, expired_deadline),
              "rejects an expired shared graph deadline", error) ||
      !expect(same_samples(samples, previous_samples),
              "preserves prior samples when the graph deadline has expired"))
    return 4;

  if (!expect(!engine.sample_function(
                  "x", -1.0, 1.0,
                  CalculatorEngine::kMaximumFunctionSamples + 1U, &samples,
                  &error),
              "rejects a request above the sample ceiling", error) ||
      !expect(same_samples(samples, previous_samples),
              "preserves the previous plot after a rejected request"))
    return 5;

  if (!expect(!engine.sample_function("x", 2.0, -2.0, 5, &samples, &error),
              "rejects a reversed domain", error) ||
      !expect(same_samples(samples, previous_samples),
              "preserves the previous plot after an invalid domain"))
    return 6;

  if (!expect(engine.sample_function("1/x", -1.0, 1.0, 5, &samples, &error,
                                     CalculatorEngine::AngleUnit::radians),
              "keeps valid samples around a singularity", error) ||
      !expect(samples.size() == 5 && samples[0].valid && samples[1].valid &&
                  !samples[2].valid && samples[3].valid && samples[4].valid,
              "represents the singularity as an explicit gap"))
    return 7;

  if (!expect(engine.sample_function(
                  "x", -1.0, 1.0, CalculatorEngine::kMaximumFunctionSamples,
                  &samples, &error, CalculatorEngine::AngleUnit::radians),
              "accepts the maximum bounded sample count", error) ||
      !expect(samples.size() == CalculatorEngine::kMaximumFunctionSamples &&
                  samples.front().x == -1.0 && samples.back().x == 1.0,
              "covers the complete requested domain at the limit"))
    return 8;

  return 0;
}
