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

  static void keyboard_shortcut(void* user_data,
                                plainroot_toolkit_application* application,
                                plainroot_toolkit_window* window,
                                const char* action_id);

 private:
  static void key_activated(void* user_data, plainroot_ui_widget* button);
  void activate(const KeyBinding& binding);
  bool build(std::string* error);
  bool append(plainroot_ui_widget* parent, plainroot_ui_widget* child,
              std::string* error);
  void calculate();
  void set_status(const char* message);
  void set_expression_display();
  void set_result_display(const char* text, std::uint32_t text_length);

  CalculatorEngine* engine_ = nullptr;
  plainroot_ui_context* context_ = nullptr;
  plainroot_toolkit_app_bar* app_bar_ = nullptr;
  plainroot_ui_widget* expression_display_ = nullptr;
  plainroot_ui_widget* result_display_ = nullptr;
  plainroot_ui_widget* status_label_ = nullptr;
  std::string expression_;
  std::string last_result_;
  bool result_shown_ = false;
  std::array<KeyBinding, 20> key_bindings_{};
  std::size_t key_binding_count_ = 0;
};

}  // namespace plainroot::calculator
