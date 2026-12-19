#pragma once

#include "calculator_engine.hpp"

#include <plainroot/toolkit/toolkit.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace plainroot::calculator {

class CalculatorGraphView;

class CalculatorUi final {
 public:
  enum class KeyAction {
    insert,
    clear,
    erase,
    evaluate,
    negate,
    toggle_angle_unit,
    memory_clear,
    memory_recall,
    memory_add,
    memory_subtract,
    memory_store,
  };

  struct KeyBinding {
    CalculatorUi* owner = nullptr;
    const char* token = nullptr;
    const char* accessible_name = nullptr;
    KeyAction action = KeyAction::insert;
  };

  ~CalculatorUi();
  CalculatorUi(const CalculatorUi&) = delete;
  CalculatorUi& operator=(const CalculatorUi&) = delete;
  CalculatorUi();

  bool initialize(const std::string& font_path, const char* language_tag,
                  CalculatorEngine* engine, std::string* error);
  plainroot_ui_context* context() const { return context_; }
  void set_window(plainroot_toolkit_window* window);
  void on_window_resize(float content_width);

  static void keyboard_shortcut(void* user_data,
                                plainroot_toolkit_application* application,
                                plainroot_toolkit_window* window,
                                const char* action_id);

 private:
  friend struct CalculatorUiTestAccess;
  enum class Workspace : std::int32_t { standard = 0, scientific = 1, graph = 2 };
  static constexpr std::size_t kHistoryLimit = 12;

  struct HistoryEntry {
    std::string expression;
    std::string result;
  };

  static void key_activated(void* user_data, plainroot_ui_widget* button);
  static void workspace_changed(void* user_data, plainroot_ui_widget* dropdown);

  void activate(const KeyBinding& binding);
  bool build(std::string* error);
  bool build_display(plainroot_ui_widget* parent, std::string* error);
  plainroot_ui_widget* build_history_view(std::string* error);
  bool build_inspector(std::string* error);
  bool prepare_inspector();
  void open_inspector();
  void dismiss_inspector();
  bool modal_open() const { return history_open_ || inspector_open_; }
  const char* result_context_text() const;
  void update_result_context();
  static plainroot_ui_result_v1 inspector_input(
      void*, plainroot_ui_widget*, const plainroot_ui_event_v1*, std::uint8_t*);
  bool append(plainroot_ui_widget* parent, plainroot_ui_widget* child,
              std::string* error);
  void calculate();
  void insert_text(const char* text, std::size_t text_length);
  void route_graph_printable(std::uint32_t codepoint);
  void clear_expression();
  void erase_character();
  void negate_expression();
  void update_expression_display();
  void update_workspace();
  void update_responsive_layout();
  void update_history_view();
  void open_history();
  void dismiss_history();
  void update_angle_button();
  void set_status(const char* message);
  void set_expression(const std::string& text);
  void set_result_display(const char* text, std::uint32_t text_length);

  CalculatorEngine* engine_ = nullptr;
  plainroot_ui_context* context_ = nullptr;
  plainroot_toolkit_window* window_ = nullptr;
  plainroot_toolkit_app_bar* app_bar_ = nullptr;
  plainroot_ui_widget* expression_display_ = nullptr;
  plainroot_ui_widget* expression_scroll_ = nullptr;
  plainroot_ui_widget* result_display_ = nullptr;
  plainroot_ui_widget* result_scroll_ = nullptr;
  plainroot_ui_widget* status_label_ = nullptr;
  plainroot_ui_widget* result_context_ = nullptr;
  plainroot_ui_widget* inspector_content_ = nullptr;
  plainroot_ui_widget* inspector_expression_block_ = nullptr;
  plainroot_ui_widget* inspector_result_block_ = nullptr;
  plainroot_ui_widget* inspector_expression_text_ = nullptr;
  plainroot_ui_widget* inspector_result_text_ = nullptr;
  plainroot_ui_widget* inspector_empty_expression_ = nullptr;
  plainroot_ui_widget* inspector_empty_result_ = nullptr;
  plainroot_ui_widget* inspector_context_ = nullptr;
  plainroot_ui_widget* page_padding_ = nullptr;
  plainroot_ui_widget* view_switcher_ = nullptr;
  plainroot_ui_widget* workspace_selector_ = nullptr;
  plainroot_ui_widget* scientific_panel_ = nullptr;
  plainroot_ui_widget* memory_button_ = nullptr;
  plainroot_ui_widget* memory_menu_ = nullptr;
  plainroot_ui_widget* angle_button_ = nullptr;
  plainroot_ui_widget* history_content_ = nullptr;
  plainroot_ui_widget* history_header_ = nullptr;
  plainroot_ui_widget* history_list_ = nullptr;
  plainroot_ui_widget* history_empty_label_ = nullptr;
  std::unique_ptr<CalculatorGraphView> graph_view_;
  std::uint32_t text_direction_ = PLAINROOT_UI_TEXT_LTR;
  std::array<KeyBinding, 96> key_bindings_{};
  std::array<plainroot_ui_widget*, kHistoryLimit> history_rows_{};
  std::array<plainroot_ui_widget*, kHistoryLimit> history_expressions_{};
  std::array<plainroot_ui_widget*, kHistoryLimit> history_results_{};
  std::size_t key_binding_count_ = 0;
  std::vector<HistoryEntry> history_;
  std::string expression_;
  std::string last_result_;
  std::string memory_value_;
  bool result_shown_ = false;
  bool has_memory_ = false;
  bool history_open_ = false;
  bool inspector_open_ = false;
  Workspace workspace_ = Workspace::standard;
  float content_width_ = 0.0F;
  CalculatorEngine::AngleUnit angle_unit_ =
      CalculatorEngine::AngleUnit::degrees;
  CalculatorEngine::AngleUnit result_angle_unit_ = CalculatorEngine::AngleUnit::degrees;
  std::string font_path_;
  std::string language_tag_ = "en";

};

}  // namespace plainroot::calculator
