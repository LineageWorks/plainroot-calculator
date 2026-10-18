#include "calculator_ui.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/ui/theme.h>

#include <cstdint>
#include <string_view>

namespace plainroot::calculator {
namespace {

#define _(message) plainroot_i18n_gettext_v1("plainroot-calculator", message)

std::uint32_t length(const char* text) {
  return static_cast<std::uint32_t>(std::string_view(text).size());
}

void set_error(std::string* error, const char* text) {
  if (error != nullptr) *error = text;
}

bool is_continuation_key(const std::string_view token) {
  return token == "+" || token == "-" || token == "*" || token == "/" ||
         token == "^2" || token == "!" || token == "%";
}

}  // namespace

CalculatorUi::~CalculatorUi() {
  if (app_bar_ != nullptr) plainroot_toolkit_app_bar_destroy(app_bar_);
  if (context_ != nullptr) plainroot_ui_context_destroy(context_);
}

bool CalculatorUi::initialize(const std::string& font_path,
                              const char* language_tag,
                              CalculatorEngine* engine, std::string* error) {
  engine_ = engine;
  plainroot_ui_theme_v4 theme{};
  theme.struct_size = sizeof(theme);
  if (plainroot_ui_theme_default_v4(PLAINROOT_UI_THEME_DARK, &theme) !=
      PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("Unable to load the default Material theme."));
    return false;
  }

  plainroot_ui_context_options_v1 base{};
  base.struct_size = sizeof(base);
  text_direction_ =
      plainroot_i18n_get_layout_direction_for_tag_v1(language_tag) ==
              PLAINROOT_I18N_LAYOUT_DIRECTION_RTL
          ? PLAINROOT_UI_TEXT_RTL
          : PLAINROOT_UI_TEXT_LTR;
  base.text_direction = text_direction_;
  base.language = language_tag;
  plainroot_ui_context_options_v2 v2{};
  v2.struct_size = sizeof(v2);
  v2.base = base;
  plainroot_ui_context_options_v3 v3{};
  v3.struct_size = sizeof(v3);
  v3.base = v2;
  v3.theme = &theme.base.base;
  plainroot_ui_context_options_v4 v4{};
  v4.struct_size = sizeof(v4);
  v4.base = v3;
  v4.theme = &theme.base;

  plainroot_toolkit_font_resolver_options_v1 font_options{};
  font_options.struct_size = sizeof(font_options);
  font_options.language = language_tag;
  font_options.font_file_utf8 = font_path.empty() ? nullptr : font_path.c_str();
  auto* fonts = plainroot_toolkit_font_set_create_v1(&font_options);
  if (fonts == nullptr) {
    set_error(error, _("Unable to resolve system fonts for the active language."));
    return false;
  }
  plainroot_ui_context_options_v5 v5{};
  v5.struct_size = sizeof(v5);
  v5.base = v4;
  v5.theme = &theme;
  context_ = plainroot_toolkit_ui_context_create_with_fonts_v1(fonts, &v5);
  plainroot_toolkit_font_set_destroy(fonts);
  if (context_ == nullptr) {
    set_error(error, _("Unable to create the calculator interface."));
    return false;
  }
  return build(error);
}

bool CalculatorUi::focus_expression() {
  return expression_field_ != nullptr &&
         plainroot_ui_widget_accessibility_perform_action_v1(
             expression_field_, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
             PLAINROOT_UI_RESULT_OK;
}

void CalculatorUi::key_activated(void* user_data, plainroot_ui_widget*) {
  auto* binding = static_cast<KeyBinding*>(user_data);
  if (binding != nullptr && binding->owner != nullptr)
    binding->owner->activate(*binding);
}

void CalculatorUi::expression_changed(void* user_data,
                                      plainroot_ui_widget*) {
  auto* self = static_cast<CalculatorUi*>(user_data);
  if (self != nullptr) self->update_after_field_edit();
}

void CalculatorUi::history_activated(void* user_data,
                                     plainroot_ui_widget*) {
  auto* binding = static_cast<HistoryBinding*>(user_data);
  if (binding != nullptr && binding->owner != nullptr)
    binding->owner->activate_history(binding->row);
}

void CalculatorUi::activate(const KeyBinding& binding) {
  switch (binding.action) {
    case KeyAction::evaluate:
      calculate();
      return;
    case KeyAction::clear:
      clear_expression();
      return;
    case KeyAction::erase:
      erase_character();
      return;
    case KeyAction::toggle_angle_unit:
      angle_unit_ = angle_unit_ == CalculatorEngine::AngleUnit::degrees
                        ? CalculatorEngine::AngleUnit::radians
                        : CalculatorEngine::AngleUnit::degrees;
      update_angle_button();
      set_status(angle_unit_ == CalculatorEngine::AngleUnit::degrees
                     ? _("Angle unit: degrees")
                     : _("Angle unit: radians"));
      return;
    case KeyAction::memory_clear:
      has_memory_ = false;
      memory_value_.clear();
      update_memory_status();
      set_status(_("Memory cleared."));
      return;
    case KeyAction::memory_recall:
      if (!has_memory_) {
        set_status(_("Memory is empty."));
        return;
      }
      insert_text(memory_value_.c_str(), memory_value_.size());
      return;
    case KeyAction::memory_add:
      update_expression_from_field();
      if (!result_shown_) {
        set_status(_("Calculate a result before storing it in memory."));
        return;
      }
      if (!has_memory_) {
        memory_value_ = last_result_;
        has_memory_ = true;
      } else {
        std::string result;
        std::string error;
        if (!engine_->evaluate(memory_value_ + "+(" + last_result_ + ")",
                              &result, &error, angle_unit_)) {
          set_status(_("Unable to update calculator memory."));
          return;
        }
        memory_value_ = std::move(result);
      }
      update_memory_status();
      set_status(_("Memory updated."));
      return;
    case KeyAction::memory_subtract:
      update_expression_from_field();
      if (!result_shown_) {
        set_status(_("Calculate a result before storing it in memory."));
        return;
      }
      if (!has_memory_) {
        memory_value_ = "0-(" + last_result_ + ")";
        std::string result;
        std::string error;
        if (!engine_->evaluate(memory_value_, &result, &error, angle_unit_)) {
          set_status(_("Unable to update calculator memory."));
          return;
        }
        memory_value_ = std::move(result);
        has_memory_ = true;
      } else {
        std::string result;
        std::string error;
        if (!engine_->evaluate(memory_value_ + "-(" + last_result_ + ")",
                              &result, &error, angle_unit_)) {
          set_status(_("Unable to update calculator memory."));
          return;
        }
        memory_value_ = std::move(result);
      }
      update_memory_status();
      set_status(_("Memory updated."));
      return;
    case KeyAction::memory_store:
      update_expression_from_field();
      if (!result_shown_) {
        set_status(_("Calculate a result before storing it in memory."));
        return;
      }
      memory_value_ = last_result_;
      has_memory_ = true;
      update_memory_status();
      set_status(_("Memory stored."));
      return;
    case KeyAction::history_clear:
      history_.clear();
      update_history_view();
      set_status(_("History cleared."));
      return;
    case KeyAction::insert:
      if (binding.token != nullptr)
        insert_text(binding.token, std::string_view(binding.token).size());
      return;
  }
}

void CalculatorUi::activate_history(std::size_t row) {
  if (row >= history_.size()) return;
  set_expression(history_[row].expression);
  last_result_ = history_[row].result;
  result_shown_ = true;
  set_result_display(last_result_.c_str(),
                     static_cast<std::uint32_t>(last_result_.size()));
  set_status(_("Calculation recalled."));
  (void)focus_expression();
}

void CalculatorUi::calculate() {
  update_expression_from_field();
  if (expression_.empty()) {
    set_status(_("Enter an expression first."));
    return;
  }

  std::string result;
  std::string error;
  if (engine_ == nullptr ||
      !engine_->evaluate(expression_, &result, &error, angle_unit_)) {
    set_result_display("—", 3);
    result_shown_ = false;
    set_status(error.empty() ? _("Calculation failed.") : error.c_str());
    return;
  }

  last_result_ = result;
  result_shown_ = true;
  set_result_display(result.c_str(), static_cast<std::uint32_t>(result.size()));
  history_.insert(history_.begin(), {expression_, result});
  if (history_.size() > history_rows_.size()) history_.resize(history_rows_.size());
  update_history_view();
  set_status(_("Calculation complete."));
}

void CalculatorUi::insert_text(const char* text, std::size_t text_length) {
  if (text == nullptr || text_length == 0) return;
  const std::string_view token(text, text_length);
  if (result_shown_) {
    const std::string next = is_continuation_key(token) ? last_result_ : "";
    set_expression(next);
    set_result_display("—", 3);
    result_shown_ = false;
  }
  (void)focus_expression();
  if (plainroot_ui_context_insert_text_v1(
          context_, text, static_cast<std::uint32_t>(text_length)) ==
      PLAINROOT_UI_RESULT_OK)
    update_expression_from_field();
}

void CalculatorUi::clear_expression() {
  set_expression("");
  last_result_.clear();
  result_shown_ = false;
  set_result_display("—", 3);
  set_status(_("Ready to calculate."));
  (void)focus_expression();
}

void CalculatorUi::erase_character() {
  (void)focus_expression();
  plainroot_ui_event_v1 event{};
  event.struct_size = sizeof(event);
  event.type = PLAINROOT_UI_EVENT_KEY_DOWN;
  event.key = PLAINROOT_UI_KEY_BACKSPACE;
  (void)plainroot_ui_context_handle_event_v1(context_, &event);
  update_expression_from_field();
}

void CalculatorUi::update_expression_from_field() {
  const char* text = nullptr;
  std::uint32_t text_length = 0;
  if (expression_field_ != nullptr &&
      plainroot_ui_text_field_get_text_v1(
          expression_field_, &text, &text_length) == PLAINROOT_UI_RESULT_OK)
    expression_.assign(text, text_length);
}

void CalculatorUi::update_history_view() {
  if (history_empty_label_ != nullptr)
    (void)plainroot_ui_widget_set_visible_v1(
        history_empty_label_, history_.empty() ? 1 : 0);
  for (std::size_t row = 0; row < history_rows_.size(); ++row) {
    const bool visible = row < history_.size();
    if (history_items_[row] != nullptr)
      (void)plainroot_ui_widget_set_visible_v1(history_items_[row],
                                               visible ? 1 : 0);
    if (!visible || history_rows_[row] == nullptr) continue;
    const auto& entry = history_[row];
    const std::string summary = entry.expression + " = " + entry.result;
    (void)plainroot_ui_widget_set_text_v1(
        history_rows_[row], summary.c_str(),
        static_cast<std::uint32_t>(summary.size()));
    (void)plainroot_ui_widget_set_accessible_name_v1(
        history_rows_[row], summary.c_str(),
        static_cast<std::uint32_t>(summary.size()));
  }
}

void CalculatorUi::update_angle_button() {
  if (angle_button_ == nullptr) return;
  const char* label = angle_unit_ == CalculatorEngine::AngleUnit::degrees
                          ? _("Degrees")
                          : _("Radians");
  const char* description = angle_unit_ == CalculatorEngine::AngleUnit::degrees
                                ? _("Switch to radians")
                                : _("Switch to degrees");
  (void)plainroot_ui_widget_set_text_v1(angle_button_, label, length(label));
  (void)plainroot_ui_widget_set_accessible_name_v1(
      angle_button_, label, length(label));
  (void)plainroot_ui_widget_set_accessible_description_v1(
      angle_button_, description, length(description));
}

void CalculatorUi::update_memory_status() {
  if (memory_status_ == nullptr) return;
  const std::string text = has_memory_
                               ? std::string(_("Memory")) + ": " + memory_value_
                               : _("Memory is empty");
  (void)plainroot_ui_widget_set_text_v1(
      memory_status_, text.c_str(), static_cast<std::uint32_t>(text.size()));
}

void CalculatorUi::update_after_field_edit() {
  update_expression_from_field();
  result_shown_ = false;
  set_result_display("—", 3);
  set_status(_("Ready to calculate."));
}

void CalculatorUi::set_status(const char* message) {
  if (status_label_ != nullptr)
    (void)plainroot_ui_widget_set_text_v1(status_label_, message, length(message));
}

void CalculatorUi::set_expression(const std::string& text) {
  expression_ = text;
  if (expression_field_ != nullptr)
    (void)plainroot_ui_widget_set_text_v1(
        expression_field_, text.data(), static_cast<std::uint32_t>(text.size()));
  result_shown_ = false;
}

void CalculatorUi::set_result_display(const char* text,
                                      std::uint32_t text_length) {
  if (result_display_ != nullptr)
    (void)plainroot_ui_widget_set_text_v1(result_display_, text, text_length);
}

void CalculatorUi::keyboard_shortcut(void* user_data,
                                    plainroot_toolkit_application*,
                                    plainroot_toolkit_window*,
                                    const char* action_id) {
  auto* self = static_cast<CalculatorUi*>(user_data);
  if (self == nullptr || action_id == nullptr) return;
  const std::string_view id(action_id);
  if (id.starts_with("calculate-")) {
    self->calculate();
    (void)self->focus_expression();
  } else if (id.starts_with("clear-")) {
    self->clear_expression();
  }
}

}  // namespace plainroot::calculator
