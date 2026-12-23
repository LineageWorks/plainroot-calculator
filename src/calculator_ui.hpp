#pragma once

#include "calculator_engine.hpp"

#include <plainroot/toolkit/toolkit.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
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
    bool scientific_only = false;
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
  enum class Workspace : std::int32_t { standard = 0, graph = 2 };
  static constexpr std::size_t kHistoryLimit = 12;

  struct HistoryEntry {
    std::string expression;
    std::string result;
    std::uint64_t id = 0;
    CalculatorEngine::AngleUnit angle = CalculatorEngine::AngleUnit::degrees;
  };

  enum class HistoryTransfer { expression, result, reevaluate };
  struct PendingHistoryTransfer {
    HistoryTransfer action;
    std::uint64_t record_id;
    Workspace origin;
    bool scientific_origin;
    plainroot_toolkit_window* window;
    std::uint64_t window_id;
    std::string payload;
  };

  static void key_activated(void* user_data, plainroot_ui_widget* button);
  static void workspace_changed(void* user_data, plainroot_ui_widget* dropdown);
  static void scientific_activated(void* user_data, plainroot_ui_widget* chip);

  void activate(const KeyBinding& binding);
  bool build(std::string* error);
  bool build_display(plainroot_ui_widget* parent, std::string* error);
  plainroot_ui_widget* build_history_view(std::string* error);
  bool build_inspector(std::string* error);
  bool prepare_inspector();
  void open_inspector();
  void dismiss_inspector();
  bool modal_open() const;
  static bool set_rich_value(plainroot_ui_widget*, std::string_view);
  bool build_readonly_value(plainroot_ui_widget* parent, const char* name,
      const char* viewport, const char* complete, const char* absent,
      plainroot_ui_widget*& block, plainroot_ui_widget*& text,
      plainroot_ui_widget*& empty, std::string* error);
  bool build_memory_inspector(std::string* error);
  bool prepare_memory();
  void open_memory();
  void update_memory_presence();
  void select_history(std::size_t index);
  const HistoryEntry* selected_history() const;
  void reset_history_presentation();
  void inspect_history();
  void back_to_history();
  void confirm_history_clear();
  void cancel_history_clear();
  void clear_history();
  void stage_history_transfer(HistoryTransfer);
  void history_dismissed(plainroot_toolkit_window*, plainroot_toolkit_sheet_dismiss_reason_v1);
  void complete_history_transfer(plainroot_toolkit_window*,
      plainroot_toolkit_sheet_dismiss_reason_v1, const plainroot_toolkit_window_state_v1&);

  bool history_transfer_eligible() const;
  void update_history_actions();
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
  plainroot_ui_widget* scientific_toggle_ = nullptr;
  plainroot_ui_widget* scientific_panel_ = nullptr;
  plainroot_ui_widget* inspect_action_ = nullptr;
  plainroot_ui_widget* memory_button_ = nullptr;
  plainroot_ui_widget* memory_menu_ = nullptr;
  plainroot_ui_widget* memory_presence_ = nullptr;
  plainroot_ui_widget* memory_content_ = nullptr;
  plainroot_ui_widget* memory_block_ = nullptr;
  plainroot_ui_widget* memory_text_ = nullptr;
  plainroot_ui_widget* memory_empty_ = nullptr;
  plainroot_ui_widget* angle_button_ = nullptr;
  plainroot_ui_widget* history_content_ = nullptr;
  plainroot_ui_widget* history_header_ = nullptr;
  plainroot_ui_widget* history_list_ = nullptr;
  plainroot_ui_widget* history_empty_label_ = nullptr;
  plainroot_ui_widget* history_scroll_ = nullptr;
  plainroot_ui_widget* history_overview_ = nullptr;
  plainroot_ui_widget* history_detail_ = nullptr;
  plainroot_ui_widget* history_confirm_ = nullptr;
  plainroot_ui_widget* history_close_ = nullptr;
  plainroot_ui_widget* history_inspect_ = nullptr;
  plainroot_ui_widget* history_clear_ = nullptr;
  plainroot_ui_widget* history_confirm_clear_ = nullptr;
  plainroot_ui_widget* history_cancel_clear_ = nullptr;
  plainroot_ui_widget* history_back_ = nullptr;
  plainroot_ui_widget* history_expression_block_ = nullptr;
  plainroot_ui_widget* history_result_block_ = nullptr;
  plainroot_ui_widget* history_expression_text_ = nullptr;
  plainroot_ui_widget* history_result_text_ = nullptr;
  plainroot_ui_widget* history_empty_expression_ = nullptr;
  plainroot_ui_widget* history_empty_result_ = nullptr;
  plainroot_ui_widget* history_context_ = nullptr;
  plainroot_ui_widget* history_transfer_note_ = nullptr;
  std::array<plainroot_ui_widget*, 3> history_transfer_buttons_{};
  std::array<plainroot_ui_widget*, kHistoryLimit> history_selectors_{};
  std::unique_ptr<CalculatorGraphView> graph_view_;
  std::uint32_t text_direction_ = PLAINROOT_UI_TEXT_LTR;
  std::array<KeyBinding, 96> key_bindings_{};
  std::array<plainroot_ui_widget*, kHistoryLimit> history_rows_{};
  std::array<plainroot_ui_widget*, kHistoryLimit> history_expressions_{};
  std::array<plainroot_ui_widget*, kHistoryLimit> history_results_{};
  std::size_t key_binding_count_ = 0;
  std::vector<HistoryEntry> history_;
  std::uint64_t next_history_id_ = 1;
  std::uint64_t selected_history_id_ = 0;
  float history_selected_offset_ = 0.0F;
  std::optional<PendingHistoryTransfer> pending_history_transfer_;
  std::string expression_;
  std::string last_result_;
  std::string memory_value_;
  bool result_shown_ = false;
  bool has_memory_ = false;
  bool history_open_ = false;
  bool history_confirming_ = false;
  bool history_dismiss_requested_ = false;
  bool inspector_open_ = false;
  bool memory_open_ = false;
  Workspace workspace_ = Workspace::standard;
  bool scientific_enabled_ = false;
  float content_width_ = 0.0F;
  CalculatorEngine::AngleUnit angle_unit_ =
      CalculatorEngine::AngleUnit::degrees;
  CalculatorEngine::AngleUnit result_angle_unit_ = CalculatorEngine::AngleUnit::degrees;
  std::string font_path_;
  std::string language_tag_ = "en";

};

}  // namespace plainroot::calculator
