#include "calculator_ui.hpp"

#include "calculator_engine.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/ui/theme.h>

#include <cstring>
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

const char* translated_key_name(const char* source) {
  if (std::strcmp(source, "Clear expression") == 0) return _("Clear expression");
  if (std::strcmp(source, "Open parenthesis") == 0) return _("Open parenthesis");
  if (std::strcmp(source, "Close parenthesis") == 0) return _("Close parenthesis");
  if (std::strcmp(source, "Divide") == 0) return _("Divide");
  if (std::strcmp(source, "Multiply") == 0) return _("Multiply");
  if (std::strcmp(source, "Subtract") == 0) return _("Subtract");
  if (std::strcmp(source, "Add") == 0) return _("Add");
  if (std::strcmp(source, "Decimal point") == 0) return _("Decimal point");
  if (std::strcmp(source, "Delete last character") == 0)
    return _("Delete last character");
  if (std::strcmp(source, "Calculate") == 0) return _("Calculate");
  return source;
}

struct KeySpec {
  const char* face;
  const char* token;
  const char* name;
  CalculatorUi::KeyAction action;
  std::uint32_t style;
};

constexpr KeySpec kKeys[] = {
    {"C", "", "Clear expression", CalculatorUi::KeyAction::clear,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"(", "(", "Open parenthesis", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {")", ")", "Close parenthesis", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"÷", "/", "Divide", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"7", "7", "7", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"8", "8", "8", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"9", "9", "9", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"×", "*", "Multiply", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"4", "4", "4", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"5", "5", "5", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"6", "6", "6", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"−", "-", "Subtract", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"1", "1", "1", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"2", "2", "2", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"3", "3", "3", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"+", "+", "Add", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"0", "0", "0", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {".", ".", "Decimal point", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"⌫", "", "Delete last character", CalculatorUi::KeyAction::erase,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"=", "", "Calculate", CalculatorUi::KeyAction::evaluate,
     PLAINROOT_UI_BUTTON_STYLE_FILLED},
};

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
  base.text_direction =
      plainroot_i18n_get_layout_direction_for_tag_v1(language_tag) ==
              PLAINROOT_I18N_LAYOUT_DIRECTION_RTL
          ? PLAINROOT_UI_TEXT_RTL
          : PLAINROOT_UI_TEXT_LTR;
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

bool CalculatorUi::append(plainroot_ui_widget* parent,
                          plainroot_ui_widget* child, std::string* error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  set_error(error, _("Unable to assemble the calculator interface."));
  return false;
}

bool CalculatorUi::build(std::string* error) {
  const char* title = _("Calculator");
  plainroot_toolkit_app_bar_options_v1 app_bar_options{};
  app_bar_options.struct_size = sizeof(app_bar_options);
  app_bar_options.title_utf8 = title;
  app_bar_options.title_length = length(title);
  if (plainroot_toolkit_app_bar_create_v1(context_, &app_bar_options,
                                          &app_bar_) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    set_error(error, _("Unable to assemble the calculator interface."));
    return false;
  }

  auto* root = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  auto* scroll = plainroot_ui_scroll_area_create_v1(context_, 0.0F, 0.0F, 1.0F);
  auto* padding =
      plainroot_ui_padding_create_v1(context_, 24.0F, 20.0F, 24.0F, 24.0F, 1.0F);
  auto* content = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 18.0F, 1.0F);
  if (!append(root, plainroot_toolkit_app_bar_get_widget_v1(app_bar_), error) ||
      !append(root, scroll, error) || !append(scroll, padding, error) ||
      !append(padding, content, error))
    return false;

  auto* result_card = plainroot_ui_card_create_v1(
      context_, PLAINROOT_UI_CARD_FILLED, 0.0F);
  auto* result_content = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  expression_display_ = plainroot_ui_label_create_v1(
      context_, "", 0, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  result_display_ = plainroot_ui_label_create_v1(
      context_, "—", 3, PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  if (!append(content, result_card, error) ||
      !append(result_card, result_content, error) ||
      expression_display_ == nullptr || result_display_ == nullptr ||
      plainroot_ui_label_set_typography_v1(
          expression_display_, PLAINROOT_UI_LABEL_LABEL_LARGE) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_label_set_typography_v1(
          result_display_, PLAINROOT_UI_LABEL_DISPLAY_SMALL) !=
          PLAINROOT_UI_RESULT_OK ||
      !append(result_content, expression_display_, error) ||
      !append(result_content, result_display_, error))
    return false;

  auto* keypad = plainroot_ui_grid_create_v1(context_, 4, 10.0F, 10.0F, 0.0F);
  if (!append(content, keypad, error)) return false;
  for (const auto& spec : kKeys) {
    auto& binding = key_bindings_[key_binding_count_++];
    binding = {this, spec.token, translated_key_name(spec.name), spec.action};
    auto* button = plainroot_ui_button_create_v1(
        context_, spec.face, length(spec.face), 0.0F, key_activated, &binding);
    if (button == nullptr ||
        plainroot_ui_button_set_style_v1(button, spec.style) !=
            PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_accessible_name_v1(
            button, binding.accessible_name,
            length(binding.accessible_name)) != PLAINROOT_UI_RESULT_OK ||
        !append(keypad, button, error))
      return false;
  }

  const char* keyboard_help = _(
      "Enter or = calculates; Backspace/Delete deletes; C/Escape clears.");
  status_label_ = plainroot_ui_label_create_v1(
      context_, keyboard_help, length(keyboard_help),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  if (status_label_ == nullptr || !append(content, status_label_, error))
    return false;
  if (plainroot_ui_context_set_root_v1(context_, root) != PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("Unable to set the calculator interface as window content."));
    return false;
  }
  return true;
}

void CalculatorUi::key_activated(void* user_data, plainroot_ui_widget*) {
  auto* binding = static_cast<KeyBinding*>(user_data);
  if (binding != nullptr && binding->owner != nullptr)
    binding->owner->activate(*binding);
}

void CalculatorUi::activate(const KeyBinding& binding) {
  if (binding.action == KeyAction::evaluate) {
    calculate();
    return;
  }
  if (binding.action == KeyAction::clear) {
    expression_.clear();
    result_shown_ = false;
  } else if (binding.action == KeyAction::erase) {
    if (!expression_.empty()) {
      std::size_t start = expression_.size() - 1;
      while (start > 0 &&
             (static_cast<unsigned char>(expression_[start]) & 0xc0) == 0x80)
        --start;
      expression_.erase(start);
    }
    result_shown_ = false;
  } else if (binding.token != nullptr) {
    const std::string_view token(binding.token);
    if (result_shown_ && token == ")") return;
    const bool continues_result = token == "+" || token == "-" ||
                                  token == "*" ||
                                  token == "/";
    if (result_shown_) {
      expression_ = continues_result ? last_result_ : "";
    }
    if (token == "." && expression_.empty()) expression_ = "0";
    expression_.append(token);
    result_shown_ = false;
  }
  set_expression_display();
  set_result_display("—", 3);
  set_status(_("Ready to calculate."));
}

void CalculatorUi::calculate() {
  if (expression_.empty()) {
    set_status(_("Enter an expression first."));
    return;
  }
  std::string result;
  std::string error;
  if (!engine_->evaluate(expression_, &result, &error)) {
    set_result_display("—", 3);
    set_status(_("Calculation failed."));
    return;
  }
  last_result_ = result;
  result_shown_ = true;
  set_result_display(result.c_str(), static_cast<std::uint32_t>(result.size()));
  set_status(_("Calculation complete."));
}

void CalculatorUi::set_status(const char* message) {
  if (status_label_ != nullptr)
    (void)plainroot_ui_widget_set_text_v1(status_label_, message, length(message));
}

void CalculatorUi::set_expression_display() {
  if (expression_display_ != nullptr)
    (void)plainroot_ui_widget_set_text_v1(
        expression_display_, expression_.data(),
        static_cast<std::uint32_t>(expression_.size()));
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
    return;
  }

  KeyBinding binding{self, nullptr, action_id, KeyAction::insert};
  const auto digit_separator = id.rfind('-');
  if ((id.starts_with("digit-") || id.starts_with("arabic-digit-") ||
       id.starts_with("persian-digit-")) &&
      digit_separator != std::string_view::npos &&
      digit_separator + 2 == id.size() &&
      id[digit_separator + 1] >= '0' && id[digit_separator + 1] <= '9') {
    binding.token = action_id + digit_separator + 1;
  } else if (id.starts_with("decimal-")) {
    binding.token = ".";
  } else if (id.starts_with("open-parenthesis")) {
    binding.token = "(";
  } else if (id.starts_with("close-parenthesis")) {
    binding.token = ")";
  } else if (id.starts_with("divide")) {
    binding.token = "/";
  } else if (id.starts_with("multiply-")) {
    binding.token = "*";
  } else if (id.starts_with("subtract")) {
    binding.token = "-";
  } else if (id.starts_with("add-")) {
    binding.token = "+";
  } else if (id.starts_with("clear-")) {
    binding.action = KeyAction::clear;
  } else if (id.starts_with("erase-")) {
    binding.action = KeyAction::erase;
  } else {
    return;
  }
  self->activate(binding);
}

}  // namespace plainroot::calculator
