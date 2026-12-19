#include "calculator_ui.hpp"
#include "calculator_graph_view.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/ui/theme.h>

#include <charconv>
#include <cstdint>
#include <limits>
#include <string_view>

namespace plainroot::calculator {
namespace {

#define _(message) plainroot_i18n_gettext_v1("plainroot-calculator", message)

std::uint32_t length(const char* text) {
  return static_cast<std::uint32_t>(std::string_view(text).size());
}

std::string encode_utf8(std::uint32_t codepoint) {
  std::string text;
  if (codepoint < 0x80) {
    text.push_back(static_cast<char>(codepoint));
  } else if (codepoint < 0x800) {
    text.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
    text.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
  } else if (codepoint < 0x10000) {
    text.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
    text.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
    text.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
  } else {
    text.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
    text.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
    text.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
    text.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
  }
  return text;
}

void set_error(std::string* error, const char* text) {
  if (error != nullptr) *error = text;
}

bool is_continuation_key(const std::string_view token) {
  return token == "+" || token == "-" || token == "*" || token == "/" ||
         token == "^2" || token == "!" || token == "%";
}

std::string with_opposite_sign(std::string_view expression) {
  if (expression.empty()) return "-";
  if (expression == "-") return {};
  if (expression.starts_with("-(") && expression.ends_with(')')) {
    std::size_t depth = 1;
    for (std::size_t index = 2; index < expression.size(); ++index) {
      if (expression[index] == '(') ++depth;
      if (expression[index] == ')' && --depth == 0) {
        if (index == expression.size() - 1)
          return std::string(expression.substr(2, index - 2));
        break;
      }
    }
  }
  return "-(" + std::string(expression) + ")";
}

void set_display_text(plainroot_ui_widget* label, plainroot_ui_widget* scroll,
                      std::string_view text) {
  if (label == nullptr) return;
  (void)plainroot_ui_widget_set_text_v1(label, text.data(),
                                       static_cast<std::uint32_t>(text.size()));
  // Layout clamps this offset to the new horizontal range after the text changes.
  (void)plainroot_ui_scroll_area_set_offset_v1(scroll, std::numeric_limits<float>::max(), 0.0F);
}

}  // namespace

CalculatorUi::CalculatorUi() = default;

CalculatorUi::~CalculatorUi() {
  if (app_bar_ != nullptr) plainroot_toolkit_app_bar_destroy(app_bar_);
  graph_view_.reset();
  if (context_ != nullptr) plainroot_ui_context_destroy(context_);
}

bool CalculatorUi::initialize(const std::string& font_path,
                              const char* language_tag,
                              CalculatorEngine* engine, std::string* error) {
  engine_ = engine;
  font_path_ = font_path;
  language_tag_ = language_tag == nullptr ? "en" : language_tag;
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
  base.language = language_tag_.c_str();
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
  font_options.language = language_tag_.c_str();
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

void CalculatorUi::set_window(plainroot_toolkit_window* window) {
  window_ = window;
  if (graph_view_ != nullptr) graph_view_->set_window(window);
}

void CalculatorUi::key_activated(void* user_data, plainroot_ui_widget*) {
  auto* binding = static_cast<KeyBinding*>(user_data);
  if (binding != nullptr && binding->owner != nullptr)
    binding->owner->activate(*binding);
}

void CalculatorUi::activate(const KeyBinding& binding) {
  if (history_open_) return;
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
    case KeyAction::negate:
      negate_expression();
      return;
    case KeyAction::toggle_angle_unit:
      angle_unit_ = angle_unit_ == CalculatorEngine::AngleUnit::degrees
                        ? CalculatorEngine::AngleUnit::radians
                        : CalculatorEngine::AngleUnit::degrees;
      update_angle_button();
      if (graph_view_ != nullptr) graph_view_->set_angle_unit(angle_unit_);
      set_status(angle_unit_ == CalculatorEngine::AngleUnit::degrees
                     ? _("Angle unit: degrees")
                     : _("Angle unit: radians"));
      return;
    case KeyAction::memory_clear:
      has_memory_ = false;
      memory_value_.clear();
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
      set_status(_("Memory updated."));
      return;
    case KeyAction::memory_subtract:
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
      set_status(_("Memory updated."));
      return;
    case KeyAction::memory_store:
      if (!result_shown_) {
        set_status(_("Calculate a result before storing it in memory."));
        return;
      }
      memory_value_ = last_result_;
      has_memory_ = true;
      set_status(_("Memory stored."));
      return;
    case KeyAction::insert:
      if (binding.token != nullptr)
        insert_text(binding.token, std::string_view(binding.token).size());
      return;
  }
}

void CalculatorUi::calculate() {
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
  if (history_.size() > kHistoryLimit) history_.resize(kHistoryLimit);
  update_history_view();
  set_status("");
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
  expression_.append(text, text_length);
  update_expression_display();
  set_status("");
}

void CalculatorUi::clear_expression() {
  set_expression("");
  last_result_.clear();
  result_shown_ = false;
  set_result_display("—", 3);
  set_status("");
}

void CalculatorUi::erase_character() {
  if (expression_.empty()) return;
  auto start = expression_.size() - 1;
  while (start > 0 &&
         (static_cast<unsigned char>(expression_[start]) & 0xc0) == 0x80)
    --start;
  expression_.erase(start);
  result_shown_ = false;
  update_expression_display();
  set_result_display("—", 3);
  set_status("");
}

void CalculatorUi::negate_expression() {
  const bool had_result = result_shown_;
  set_expression(with_opposite_sign(had_result ? last_result_ : expression_));
  if (had_result) {
    calculate();
  } else {
    set_result_display("—", 3);
    set_status("");
  }
}

void CalculatorUi::update_angle_button() {
  if (angle_button_ == nullptr) return;
  const char* label = angle_unit_ == CalculatorEngine::AngleUnit::degrees
                          ? _("Degrees")
                          : _("Radians");
  const char* face = angle_unit_ == CalculatorEngine::AngleUnit::degrees
                         ? "°"
                         : "rad";
  const char* description = angle_unit_ == CalculatorEngine::AngleUnit::degrees
                                ? _("Switch to radians")
                                : _("Switch to degrees");
  (void)plainroot_ui_widget_set_text_v1(angle_button_, face, length(face));
  (void)plainroot_ui_widget_set_accessible_name_v1(
      angle_button_, label, length(label));
  (void)plainroot_ui_widget_set_accessible_description_v1(
      angle_button_, description, length(description));
}

void CalculatorUi::open_history() {
  if (window_ == nullptr || history_content_ == nullptr || history_open_) return;

  plainroot_toolkit_sheet_options_v1 options{};
  options.struct_size = sizeof(options);
  options.dismiss_on_escape = 1;
  options.dismiss_on_backdrop = 1;
  options.dismissed = [](void* data, plainroot_toolkit_window*,
                         plainroot_toolkit_sheet_dismiss_reason_v1) {
    static_cast<CalculatorUi*>(data)->history_open_ = false;
  };
  options.user_data = this;

  // The sheet's dismissal callback runs after exit motion and focus restore.
  // Keep the shortcut guard active through that whole interval.
  history_open_ = true;
  if (plainroot_toolkit_window_show_bottom_sheet_v1(
          window_, history_content_, &options) != PLAINROOT_TOOLKIT_RESULT_OK)
    history_open_ = false;
}

void CalculatorUi::dismiss_history() {
  if (history_open_ && window_ != nullptr)
    (void)plainroot_toolkit_window_dismiss_sheet_v1(window_);
}

void CalculatorUi::update_history_view() {
  if (history_list_ == nullptr || history_header_ == nullptr ||
      history_empty_label_ == nullptr)
    return;

  for (std::size_t index = 0; index < history_rows_.size(); ++index) {
    const bool has_row = index < history_.size();
    (void)plainroot_ui_widget_set_visible_v1(
        history_rows_[index], static_cast<std::uint8_t>(has_row));
    if (!has_row) continue;

    const auto& entry = history_[index];
    (void)plainroot_ui_widget_set_text_v1(
        history_expressions_[index], entry.expression.c_str(),
        static_cast<std::uint32_t>(entry.expression.size()));
    (void)plainroot_ui_widget_set_text_v1(
        history_results_[index], entry.result.c_str(),
        static_cast<std::uint32_t>(entry.result.size()));
  }

  const auto has_history = static_cast<std::uint8_t>(!history_.empty());
  (void)plainroot_ui_widget_set_visible_v1(history_header_, has_history);
  (void)plainroot_ui_widget_set_visible_v1(history_list_, has_history);
  (void)plainroot_ui_widget_set_visible_v1(
      history_empty_label_, static_cast<std::uint8_t>(!has_history));
}

void CalculatorUi::set_status(const char* message) {
  if (status_label_ == nullptr) return;
  (void)plainroot_ui_widget_set_text_v1(status_label_, message, length(message));
  (void)plainroot_ui_widget_set_visible_v1(status_label_, *message != '\0');
}

void CalculatorUi::set_expression(const std::string& text) {
  expression_ = text;
  update_expression_display();
  result_shown_ = false;
}

void CalculatorUi::update_expression_display() {
  const std::string_view text = expression_.empty() ? "—" : std::string_view(expression_);
  set_display_text(expression_display_, expression_scroll_, text);
}

void CalculatorUi::set_result_display(const char* text,
                                      std::uint32_t text_length) {
  set_display_text(result_display_, result_scroll_, std::string_view(text, text_length));
}

void CalculatorUi::route_graph_printable(std::uint32_t codepoint) {
  if (codepoint == '+' || codepoint == '-' || codepoint == '=') {
    // The window captures these keys for the keypad. Give the focused graph
    // control a chance to handle them before inserting expression text.
    plainroot_ui_event_v1 event{};
    event.struct_size = sizeof(event);
    event.type = PLAINROOT_UI_EVENT_KEY_DOWN;
    event.key = PLAINROOT_UI_KEY_CHARACTER_BASE_V1 + codepoint;
    std::uint8_t handled = 0;
    if (plainroot_ui_context_handle_event_v2(context_, &event, &handled) ==
            PLAINROOT_UI_RESULT_OK && handled != 0)
      return;
  }
  const auto text = encode_utf8(codepoint);
  (void)plainroot_ui_context_insert_text_v1(
      context_, text.data(), static_cast<std::uint32_t>(text.size()));
}

void CalculatorUi::keyboard_shortcut(void* user_data,
                                    plainroot_toolkit_application*,
                                    plainroot_toolkit_window*,
                                    const char* action_id) {
  auto* self = static_cast<CalculatorUi*>(user_data);
  if (self == nullptr || action_id == nullptr) return;
  const std::string_view id(action_id);
  if (self->history_open_) return;
  if (self->workspace_ == Workspace::graph && !id.starts_with("insert-")) {
    if (id == "calculate-equals") self->route_graph_printable('=');
    return;
  }
  if (id.starts_with("calculate-")) {
    self->calculate();
  } else if (id.starts_with("clear-")) {
    self->clear_expression();
  } else if (id == "erase-backspace" || id == "erase-delete") {
    self->erase_character();
  } else if (id.starts_with("insert-")) {
    std::uint32_t codepoint = 0;
    const auto* begin = id.data() + 7;
    const auto separator = id.find('-', 7);
    const auto* end = separator == std::string_view::npos
                          ? id.data() + id.size()
                          : id.data() + separator;
    const auto parsed = std::from_chars(begin, end, codepoint);
    if (parsed.ec == std::errc{} && parsed.ptr == end) {
      if (self->workspace_ == Workspace::graph) {
        self->route_graph_printable(codepoint);
      } else {
        const auto text = encode_utf8(codepoint);
        self->insert_text(text.data(), text.size());
      }
    }
  }
}

}  // namespace plainroot::calculator
