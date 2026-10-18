#pragma once

#include "calculator_engine.hpp"

#include <plainroot/toolkit/toolkit.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace plainroot::calculator {

class CalculatorUi final {
 public:
  enum class KeyAction {
    insert,
    clear,
    erase,
    evaluate,
    toggle_angle_unit,
    memory_clear,
    memory_recall,
    memory_add,
    memory_subtract,
    memory_store,
    history_clear,
  };

  struct KeyBinding {
    CalculatorUi* owner = nullptr;
    const char* token = nullptr;
    const char* accessible_name = nullptr;
    KeyAction action = KeyAction::insert;
  };

  struct HistoryBinding {
    CalculatorUi* owner = nullptr;
    std::size_t row = 0;
  };

  ~CalculatorUi();
  CalculatorUi(const CalculatorUi&) = delete;
  CalculatorUi& operator=(const CalculatorUi&) = delete;
  CalculatorUi() = default;

  bool initialize(const std::string& font_path, const char* language_tag,
                  CalculatorEngine* engine, std::string* error);
  plainroot_ui_context* context() const { return context_; }
  bool focus_expression();

  static void keyboard_shortcut(void* user_data,
                                plainroot_toolkit_application* application,
                                plainroot_toolkit_window* window,
                                const char* action_id);

 private:
  struct HistoryEntry {
    std::string expression;
    std::string result;
  };

  static void key_activated(void* user_data, plainroot_ui_widget* button);
  static void expression_changed(void* user_data,
                                 plainroot_ui_widget* text_field);
  static void history_activated(void* user_data,
                                plainroot_ui_widget* button);

  void activate(const KeyBinding& binding);
  void activate_history(std::size_t row);
  bool build(std::string* error);
  bool append(plainroot_ui_widget* parent, plainroot_ui_widget* child,
              std::string* error);
  void calculate();
  void insert_text(const char* text, std::size_t text_length);
  void clear_expression();
  void erase_character();
  void update_expression_from_field();
  void update_history_view();
  void update_angle_button();
  void update_memory_status();
  void update_after_field_edit();
  void set_status(const char* message);
  void set_expression(const std::string& text);
  void set_result_display(const char* text, std::uint32_t text_length);

  CalculatorEngine* engine_ = nullptr;
  plainroot_ui_context* context_ = nullptr;
  plainroot_toolkit_app_bar* app_bar_ = nullptr;
  plainroot_ui_widget* expression_field_ = nullptr;
  plainroot_ui_widget* result_display_ = nullptr;
  plainroot_ui_widget* status_label_ = nullptr;
  plainroot_ui_widget* angle_button_ = nullptr;
  plainroot_ui_widget* memory_status_ = nullptr;
  plainroot_ui_widget* history_empty_label_ = nullptr;
  std::uint32_t text_direction_ = PLAINROOT_UI_TEXT_LTR;
  std::array<plainroot_ui_widget*, 12> history_rows_{};
  std::array<plainroot_ui_widget*, 12> history_items_{};
  std::array<KeyBinding, 96> key_bindings_{};
  std::array<HistoryBinding, 12> history_bindings_{};
  std::size_t key_binding_count_ = 0;
  std::vector<HistoryEntry> history_;
  std::string expression_;
  std::string last_result_;
  std::string memory_value_;
  bool result_shown_ = false;
  bool has_memory_ = false;
  CalculatorEngine::AngleUnit angle_unit_ =
      CalculatorEngine::AngleUnit::degrees;
};

}  // namespace plainroot::calculator
