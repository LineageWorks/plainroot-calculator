#pragma once

#include <plainroot/toolkit/toolkit.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace plainroot::calculator {

class CalculatorEngine;

class CalculatorUi final {
 public:
  enum class KeyAction { insert, clear, erase, evaluate };
  struct KeyBinding {
    CalculatorUi* owner = nullptr;
    const char* token = nullptr;
    const char* accessible_name = nullptr;
    KeyAction action = KeyAction::insert;
  };

  ~CalculatorUi();
  CalculatorUi(const CalculatorUi&) = delete;
  CalculatorUi& operator=(const CalculatorUi&) = delete;
  CalculatorUi() = default;

  bool initialize(const std::string& font_path, const char* language_tag,
                  CalculatorEngine* engine, std::string* error);
  plainroot_ui_context* context() const { return context_; }

  static void evaluate_shortcut(void* user_data,
                                plainroot_toolkit_application* application,
                                plainroot_toolkit_window* window,
                                const char* action_id);

 private:
  static void key_activated(void* user_data, plainroot_ui_widget* button);
  static void expression_changed(void* user_data,
                                 plainroot_ui_widget* text_field);
  void activate(const KeyBinding& binding);
  bool build(std::string* error);
  bool append(plainroot_ui_widget* parent, plainroot_ui_widget* child,
              std::string* error);
  bool add_label(plainroot_ui_widget* parent, const char* text,
                 std::uint32_t color_role, std::uint32_t typography,
                 std::string* error);
  void calculate();
  void set_status(const char* message);

  CalculatorEngine* engine_ = nullptr;
  plainroot_ui_context* context_ = nullptr;
  plainroot_toolkit_app_bar* app_bar_ = nullptr;
  plainroot_ui_widget* expression_field_ = nullptr;
  plainroot_ui_widget* expression_form_ = nullptr;
  plainroot_ui_widget* result_label_ = nullptr;
  plainroot_ui_widget* status_label_ = nullptr;
  std::array<KeyBinding, 20> key_bindings_{};
  std::size_t key_binding_count_ = 0;
};

}  // namespace plainroot::calculator
