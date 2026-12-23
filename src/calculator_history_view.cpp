#include "calculator_ui.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/ui/accessibility.h>
#include <plainroot/ui/content.h>
#include <plainroot/ui/style.h>
#include <plainroot/ui/theme.h>
#include <plainroot/ui/widgets.h>

#include <algorithm>
#include <cstdio>
#include <limits>
#include <string_view>
#include <utility>

namespace plainroot::calculator {
namespace {

#define _(message) plainroot_i18n_gettext_v1("plainroot-calculator", message)

std::uint32_t length(std::string_view text) {
  return static_cast<std::uint32_t>(text.size());
}

void visible(plainroot_ui_widget* widget, bool show) {
  (void)plainroot_ui_widget_set_visible_v1(widget, show);
}

void focus(plainroot_ui_widget* widget) {
  (void)plainroot_ui_widget_accessibility_perform_action_v1(
      widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

bool live_window(plainroot_toolkit_window* window,
                 plainroot_toolkit_window_state_v1& state) {
  state.struct_size = sizeof(state);
  return window != nullptr &&
      plainroot_toolkit_window_get_state(window, &state) ==
          PLAINROOT_TOOLKIT_RESULT_OK &&
      (state.flags & (PLAINROOT_TOOLKIT_WINDOW_CLOSED |
                       PLAINROOT_TOOLKIT_WINDOW_CLOSE_REQUESTED)) == 0 &&
      state.window_id != 0;
}

}  // namespace

plainroot_ui_widget* CalculatorUi::build_history_view(std::string* error) {
  const char* title = _("History");
  auto* sheet = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto* header = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  auto* heading = plainroot_ui_rich_text_create_v1(context_, 0.0F, 0.0F);
  auto* actions = plainroot_ui_wrap_create_v1(context_, 8.0F, 8.0F, 0.0F);
  history_scroll_ = plainroot_ui_vertical_scroll_area_create_v1(
      context_, 0.0F, 0.0F, 1.0F);
  auto* views = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 1.0F);
  const auto body = [&]() {
    return plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  };
  const auto button = [&](const char* label, plainroot_ui_button_activated_fn action) {
    return plainroot_ui_button_create_v1(context_, label, length(label), 0.0F, action, this);
  };
  history_overview_ = body();
  history_detail_ = body();
  history_confirm_ = body();
  history_close_ = button(_("Close"), [](void* data, plainroot_ui_widget*) {
    static_cast<CalculatorUi*>(data)->dismiss_history();
  });
  history_inspect_ = button(_("Inspect"), [](void* data, plainroot_ui_widget*) {
    static_cast<CalculatorUi*>(data)->inspect_history();
  });
  history_clear_ = button(_("Clear"), [](void* data, plainroot_ui_widget*) {
    static_cast<CalculatorUi*>(data)->confirm_history_clear();
  });
  history_back_ = button(_("Back"), [](void* data, plainroot_ui_widget*) {
    static_cast<CalculatorUi*>(data)->back_to_history();
  });
  history_confirm_clear_ = button(_("Clear all"), [](void* data, plainroot_ui_widget*) {
    static_cast<CalculatorUi*>(data)->clear_history();
  });
  history_cancel_clear_ = button(_("Cancel"), [](void* data, plainroot_ui_widget*) {
    static_cast<CalculatorUi*>(data)->cancel_history_clear();
  });
  history_header_ = plainroot_ui_wrap_create_v1(context_, 8.0F, 8.0F, 0.0F);
  history_list_ = plainroot_ui_list_create_v1(context_, 0.0F);
  history_empty_label_ = plainroot_ui_rich_text_create_v1(context_, 0.0F, 0.0F);
  history_context_ = plainroot_ui_rich_text_create_v1(context_, 0.0F, 0.0F);
  history_transfer_note_ = plainroot_ui_rich_text_create_v1(context_, 0.0F, 0.0F);
  if (!append(sheet, header, error) || !append(header, heading, error) ||
      !append(header, actions, error) || !append(actions, history_close_, error) ||
      !append(sheet, history_scroll_, error) || !append(history_scroll_, views, error) ||
      !append(views, history_overview_, error) || !append(views, history_detail_, error) ||
      !append(views, history_confirm_, error) ||
      plainroot_ui_widget_set_accessible_name_v1(sheet, title, length(title)) != PLAINROOT_UI_RESULT_OK ||
      !set_rich_value(heading, title) ||
      plainroot_ui_widget_set_accessible_name_v1(history_close_, _("Close History"), length(_("Close History"))) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(history_close_, PLAINROOT_UI_BUTTON_STYLE_TEXT) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_scroll_area_set_keyboard_navigation_v1(history_scroll_, 1) != PLAINROOT_UI_RESULT_OK ||
      !append(history_overview_, history_header_, error) ||
      !append(history_header_, history_inspect_, error) ||
      !append(history_header_, history_clear_, error) ||
      !append(history_overview_, history_empty_label_, error) ||
      !set_rich_value(history_empty_label_, _("No calculations yet.")) ||
      !append(history_overview_, history_list_, error)) return nullptr;

  for (std::size_t index = 0; index < kHistoryLimit; ++index) {
    auto* row = plainroot_ui_list_item_create_v1(context_, 0.0F);
    auto* column = body();
    char name[128]{};
    std::snprintf(name, sizeof(name), _("Calculation %u"), static_cast<unsigned>(index + 1));
    auto* selector = plainroot_ui_selection_tile_create_v1(
        context_, PLAINROOT_UI_ICON_HISTORY, name, length(name), 0, 0, 0.0F,
        [](void* data, plainroot_ui_widget* widget) {
          auto& owner = *static_cast<CalculatorUi*>(data);
          const auto found = std::find(owner.history_selectors_.begin(),
                                       owner.history_selectors_.end(), widget);
          if (found != owner.history_selectors_.end())
            owner.select_history(static_cast<std::size_t>(found - owner.history_selectors_.begin()));
        }, this);
    auto* expression = plainroot_ui_label_create_v1(
        context_, "", 0, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
    auto* result = plainroot_ui_label_create_v1(
        context_, "", 0, PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
    if (!append(row, column, error) || !append(column, selector, error) ||
        !append(history_list_, row, error)) return nullptr;
    (void)plainroot_ui_widget_set_flex_v1(column, 1.0F);
    for (auto* label : {expression, result}) {
      auto* value_scroll = plainroot_ui_horizontal_scroll_area_create_v1(
          context_, 0.0F, 0.0F);
      if (!append(column, value_scroll, error) || !append(value_scroll, label, error) ||
          plainroot_ui_scroll_area_set_keyboard_navigation_v1(value_scroll, 1) != PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_widget_set_text_direction_v1(label, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_widget_set_text_direction_v1(value_scroll, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK)
        return nullptr;
    }
    history_rows_[index] = row;
    history_selectors_[index] = selector;
    history_expressions_[index] = expression;
    history_results_[index] = result;
    visible(row, false);
  }

  auto* transfers = plainroot_ui_wrap_create_v1(context_, 8.0F, 8.0F, 0.0F);
  history_transfer_buttons_[0] = button(_("Use input"), [](void* data, plainroot_ui_widget*) {
    static_cast<CalculatorUi*>(data)->stage_history_transfer(HistoryTransfer::expression);
  });
  history_transfer_buttons_[1] = button(_("Use result"), [](void* data, plainroot_ui_widget*) {
    static_cast<CalculatorUi*>(data)->stage_history_transfer(HistoryTransfer::result);
  });
  history_transfer_buttons_[2] = button(_("Reevaluate"), [](void* data, plainroot_ui_widget*) {
    static_cast<CalculatorUi*>(data)->stage_history_transfer(HistoryTransfer::reevaluate);
  });
  auto* confirm = plainroot_ui_rich_text_create_v1(context_, 0.0F, 0.0F);
  auto* confirm_actions = plainroot_ui_wrap_create_v1(context_, 8.0F, 8.0F, 0.0F);
  if (!append(history_detail_, history_back_, error) ||
      !build_readonly_value(history_detail_, _("Expression"), _("Expression viewport"),
          _("Complete expression"), _("No expression entered."), history_expression_block_,
          history_expression_text_, history_empty_expression_, error) ||
      !build_readonly_value(history_detail_, _("Result"), _("Result viewport"),
          _("Complete result"), _("No result available."), history_result_block_,
          history_result_text_, history_empty_result_, error) ||
      !append(history_detail_, history_context_, error) ||
      !append(history_detail_, history_transfer_note_, error) ||
      !append(history_detail_, transfers, error) ||
      !append(history_confirm_, confirm, error) ||
      !set_rich_value(confirm, _("Clear all retained calculations?")) ||
      !append(history_confirm_, confirm_actions, error) ||
      !append(confirm_actions, history_cancel_clear_, error) ||
      !append(confirm_actions, history_confirm_clear_, error)) return nullptr;
  for (auto* action : history_transfer_buttons_)
    if (!append(transfers, action, error)) return nullptr;
  const std::pair<plainroot_ui_widget*, const char*> names[] = {
      {history_inspect_, _("Inspect selected calculation")}, {history_clear_, _("Clear History")},
      {history_back_, _("Back to History")}, {history_confirm_clear_, _("Clear all calculations")},
      {history_transfer_buttons_[0], _("Use expression")},
      {history_transfer_buttons_[1], _("Use result as expression")},
      {history_transfer_buttons_[2], _("Reevaluate expression")}};
  for (const auto& [widget, name] : names)
    if (plainroot_ui_widget_set_accessible_name_v1(widget, name, length(name)) != PLAINROOT_UI_RESULT_OK)
      return nullptr;
  visible(history_empty_expression_, false);
  visible(history_empty_result_, false);
  visible(history_detail_, false);
  visible(history_confirm_, false);
  return sheet;
}

const CalculatorUi::HistoryEntry* CalculatorUi::selected_history() const {
  const auto record = std::find_if(history_.begin(), history_.end(), [this](const auto& row) {
    return row.id == selected_history_id_ && row.id != 0;
  });
  return record == history_.end() ? nullptr : &*record;
}

bool CalculatorUi::history_transfer_eligible() const {
  return history_open_ && !history_dismiss_requested_ && !pending_history_transfer_ &&
      workspace_ != Workspace::graph && selected_history() != nullptr;
}

void CalculatorUi::update_history_actions() {
  const bool selected = selected_history() != nullptr;
  (void)plainroot_ui_widget_set_enabled_v1(history_inspect_, selected);
  (void)plainroot_ui_widget_set_enabled_v1(history_clear_, !history_.empty());
  for (auto* button : history_transfer_buttons_)
    (void)plainroot_ui_widget_set_enabled_v1(button, history_transfer_eligible());
  (void)set_rich_value(history_transfer_note_,
      workspace_ == Workspace::graph ? _("Transfers are available in Standard.") :
      _("Transfers replace the current expression. Reevaluate uses the current angle mode."));
}

void CalculatorUi::update_history_view() {
  if (history_list_ == nullptr) return;
  for (std::size_t index = 0; index < history_rows_.size(); ++index) {
    const bool present = index < history_.size();
    const std::string_view expression = present ? std::string_view(history_[index].expression) : "";
    const std::string_view result = present ? std::string_view(history_[index].result) : "";
    (void)plainroot_ui_widget_set_text_v1(history_expressions_[index], expression.data(), length(expression));
    (void)plainroot_ui_widget_set_text_v1(history_results_[index], result.data(), length(result));
    (void)plainroot_ui_selection_tile_set_selected_v1(history_selectors_[index],
        present && history_[index].id == selected_history_id_);
    visible(history_rows_[index], present);
  }
  visible(history_list_, !history_.empty());
  visible(history_empty_label_, history_.empty());
  update_history_actions();
}

void CalculatorUi::reset_history_presentation() {
  history_confirming_ = false;
  history_dismiss_requested_ = false;
  selected_history_id_ = 0;
  history_selected_offset_ = 0.0F;
  (void)plainroot_ui_scroll_area_set_offset_v1(history_scroll_, 0.0F, 0.0F);
  pending_history_transfer_.reset();
  visible(history_detail_, false);
  visible(history_confirm_, false);
  visible(history_overview_, true);
  (void)set_rich_value(history_expression_text_, "");
  (void)set_rich_value(history_result_text_, "");
  (void)set_rich_value(history_context_, "");
  update_history_view();
}

void CalculatorUi::select_history(std::size_t index) {
  if (!history_open_ || history_dismiss_requested_ || pending_history_transfer_ || index >= history_.size()) return;
  selected_history_id_ = history_[index].id;
  // Preserve the selected row's position in the scroll content across the
  // same-sheet detail transition, including a resize while inspecting it.
  plainroot_ui_rect_v1 row{}, viewport{};
  row.struct_size = sizeof(row);
  viewport.struct_size = sizeof(viewport);
  float x = 0.0F, y = 0.0F;
  if (plainroot_ui_widget_visual_bounds_v1(history_selectors_[index], &row) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_visual_bounds_v1(history_scroll_, &viewport) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_scroll_area_get_offset_v1(history_scroll_, &x, &y) == PLAINROOT_UI_RESULT_OK)
    history_selected_offset_ = std::max(0.0F, y + row.y - viewport.y);
  update_history_view();
}

void CalculatorUi::inspect_history() {
  const auto* entry = selected_history();
  if (!history_open_ || history_dismiss_requested_ || pending_history_transfer_ || entry == nullptr) return;
  const bool degrees = entry->angle == CalculatorEngine::AngleUnit::degrees;
  const char* context = entry->angle == angle_unit_
      ? (degrees ? _("Result evaluated with degrees.") : _("Result evaluated with radians."))
      : (degrees ? _("Result evaluated with degrees. Current mode: radians.") :
                   _("Result evaluated with radians. Current mode: degrees."));
  if (!set_rich_value(history_expression_text_, entry->expression) ||
      !set_rich_value(history_result_text_, entry->result) ||
      !set_rich_value(history_context_, context)) return;
  update_history_actions();
  visible(history_overview_, false);
  visible(history_confirm_, false);
  visible(history_detail_, true);
  (void)plainroot_ui_scroll_area_set_offset_v1(history_scroll_, 0.0F, 0.0F);
  focus(history_back_);
}

void CalculatorUi::back_to_history() {
  if (!history_open_ || history_dismiss_requested_ || pending_history_transfer_) return;
  history_confirming_ = false;
  visible(history_detail_, false);
  visible(history_confirm_, false);
  visible(history_overview_, true);
  const auto* row = selected_history();
  focus(row ? history_selectors_[static_cast<std::size_t>(row - history_.data())] : history_close_);
  (void)plainroot_ui_scroll_area_set_offset_v1(history_scroll_, 0.0F, row ? history_selected_offset_ : 0.0F);
}

void CalculatorUi::confirm_history_clear() {
  if (!history_open_ || history_dismiss_requested_ || pending_history_transfer_ || history_.empty()) return;
  visible(history_overview_, false);
  visible(history_detail_, false);
  history_confirming_ = true;
  visible(history_confirm_, true);
  (void)plainroot_ui_scroll_area_set_offset_v1(history_scroll_, 0.0F, 0.0F);
  focus(history_cancel_clear_);
}

void CalculatorUi::cancel_history_clear() {
  back_to_history();
}

void CalculatorUi::clear_history() {
  if (!history_open_ || history_dismiss_requested_ || !history_confirming_ || pending_history_transfer_) return;
  history_.clear();
  reset_history_presentation();
  focus(history_close_);
}

void CalculatorUi::open_history() {
  if (window_ == nullptr || history_content_ == nullptr || modal_open()) return;
  reset_history_presentation();
  plainroot_toolkit_sheet_options_v1 options{};
  options.struct_size = sizeof(options);
  options.dismiss_on_escape = 1;
  options.dismiss_on_backdrop = 1;
  options.dismissed = [](void* data, plainroot_toolkit_window* window,
                         plainroot_toolkit_sheet_dismiss_reason_v1 reason) {
    static_cast<CalculatorUi*>(data)->history_dismissed(window, reason);
  };
  options.user_data = this;
  history_open_ = true;
  if (plainroot_toolkit_window_show_bottom_sheet_v1(window_, history_content_, &options) !=
      PLAINROOT_TOOLKIT_RESULT_OK) history_open_ = false;
}

void CalculatorUi::dismiss_history() {
  if (!history_open_ || pending_history_transfer_ || window_ == nullptr) return;
  history_dismiss_requested_ = true;
  (void)plainroot_toolkit_window_dismiss_sheet_v1(window_);

}

void CalculatorUi::stage_history_transfer(HistoryTransfer action) {
  plainroot_toolkit_window_state_v1 state{};
  if (!history_transfer_eligible() || !live_window(window_, state)) return;
  const auto* record = selected_history();
  const auto& payload = action == HistoryTransfer::result ? record->result : record->expression;
  if (payload.empty() || payload.size() > std::numeric_limits<std::uint32_t>::max()) {
    set_status(_("Unable to use this calculation."));
    return;
  }
  pending_history_transfer_ = PendingHistoryTransfer{
      action, record->id, workspace_, scientific_enabled_, window_, state.window_id, payload};
  history_dismiss_requested_ = true;
  const auto outcome = plainroot_toolkit_window_dismiss_sheet_v1(window_);
  if (outcome != PLAINROOT_TOOLKIT_RESULT_OK) {
    pending_history_transfer_.reset();
    update_history_actions();
    set_status(_("Unable to dismiss History."));
  }
}

void CalculatorUi::history_dismissed(plainroot_toolkit_window* window,
                                      plainroot_toolkit_sheet_dismiss_reason_v1 reason) {
  plainroot_toolkit_window_state_v1 state{};
  if (window != window_ || !live_window(window, state)) state = {};
  complete_history_transfer(window, reason, state);
}

void CalculatorUi::complete_history_transfer(
    plainroot_toolkit_window* window, plainroot_toolkit_sheet_dismiss_reason_v1 reason,
    const plainroot_toolkit_window_state_v1& state) {
  auto pending = std::exchange(pending_history_transfer_, std::nullopt);
  if (pending && reason == PLAINROOT_TOOLKIT_SHEET_DISMISS_PROGRAMMATIC &&
      window == window_ && window == pending->window && history_open_ &&
      state.window_id != 0 && state.window_id == pending->window_id &&
      (state.flags & (PLAINROOT_TOOLKIT_WINDOW_CLOSED | PLAINROOT_TOOLKIT_WINDOW_CLOSE_REQUESTED)) == 0 &&
      workspace_ == pending->origin && workspace_ != Workspace::graph &&
      scientific_enabled_ == pending->scientific_origin &&
      selected_history_id_ == pending->record_id && selected_history() != nullptr &&
      pending->payload == (pending->action == HistoryTransfer::result
          ? selected_history()->result : selected_history()->expression)) {
    set_expression(pending->payload);
    last_result_.clear();
    set_result_display("—", 3);
    set_status("");
    update_result_context();
    if (pending->action == HistoryTransfer::reevaluate) calculate();
  }
  history_open_ = false;
  history_dismiss_requested_ = false;
}

bool CalculatorUi::build_memory_inspector(std::string* error) {
  memory_content_ = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto* toolbar = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  auto* title = plainroot_ui_rich_text_create_v1(context_, 0.0F, 0.0F);
  auto* close = plainroot_ui_button_create_v1(
      context_, _("Close"), length(_("Close")), 0.0F,
      [](void* data, plainroot_ui_widget*) {
        auto& owner = *static_cast<CalculatorUi*>(data);
        if (owner.memory_open_ && owner.window_ != nullptr)
          (void)plainroot_toolkit_window_dismiss_sheet_v1(owner.window_);
      }, this);
  auto* scroll = plainroot_ui_vertical_scroll_area_create_v1(context_, 0.0F, 0.0F, 1.0F);
  auto* body = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 1.0F);
  return append(memory_content_, toolbar, error) &&
      append(toolbar, title, error) && set_rich_value(title, _("Memory")) &&
      append(toolbar, close, error) &&
      plainroot_ui_button_set_style_v1(close, PLAINROOT_UI_BUTTON_STYLE_TEXT) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_accessible_name_v1(memory_content_, _("Memory details"), length(_("Memory details"))) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_accessible_name_v1(close, _("Close memory details"), length(_("Close memory details"))) == PLAINROOT_UI_RESULT_OK &&
      append(memory_content_, scroll, error) && append(scroll, body, error) &&
      plainroot_ui_scroll_area_set_keyboard_navigation_v1(scroll, 1) == PLAINROOT_UI_RESULT_OK &&
      build_readonly_value(body, _("Stored value"), _("Memory value viewport"), _("Complete memory value"),
          _("Memory is empty."), memory_block_, memory_text_, memory_empty_, error);
}

void CalculatorUi::update_memory_presence() {
  const char* presence = has_memory_ ? _("Memory set") : _("Memory empty");
  (void)plainroot_ui_widget_set_text_v1(memory_presence_, presence, length(presence));
  (void)plainroot_ui_widget_set_accessible_description_v1(memory_button_, presence, length(presence));
  (void)plainroot_ui_widget_set_visible_v1(
      memory_presence_, has_memory_ && workspace_ == Workspace::standard);
}

bool CalculatorUi::prepare_memory() {
  if (!set_rich_value(memory_text_, has_memory_ ? std::string_view(memory_value_) : std::string_view{})) return false;
  visible(memory_block_, has_memory_);
  visible(memory_empty_, !has_memory_);
  return true;
}

void CalculatorUi::open_memory() {
  if (window_ == nullptr || modal_open() || workspace_ == Workspace::graph) return;
  memory_open_ = true;
  (void)plainroot_ui_menu_set_open_v1(memory_menu_, 0);
  if (!prepare_memory()) {
    memory_open_ = false;
    set_status(_("Unable to inspect memory."));
    return;
  }
  plainroot_toolkit_sheet_options_v1 options{};
  options.struct_size = sizeof(options);
  options.dismiss_on_escape = 1;
  options.dismiss_on_backdrop = 1;
  options.dismissed = [](void* data, plainroot_toolkit_window*, plainroot_toolkit_sheet_dismiss_reason_v1) {
    static_cast<CalculatorUi*>(data)->memory_open_ = false;
  };
  options.user_data = this;
  if (plainroot_toolkit_window_show_bottom_sheet_v1(window_, memory_content_, &options) != PLAINROOT_TOOLKIT_RESULT_OK)
    memory_open_ = false;
}

}  // namespace plainroot::calculator
