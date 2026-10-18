#include "calculator_ui.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/ui/content.h>
#include <plainroot/ui/theme.h>

#include <cstring>
#include <cstdint>
#include <iterator>
#include <string_view>

namespace plainroot::calculator {
namespace {

constexpr float kButtonHeight = 40.0F;
constexpr float kKeypadColumnSpacing = 6.0F;
constexpr float kSectionSpacing = 12.0F;
constexpr float kScientificKeyWidth = 72.0F;
constexpr float kMemoryKeyWidth = 56.0F;
constexpr float kControlsRowSpacing = 16.0F;
constexpr float kScientificKeypadWidth =
    4.0F * kScientificKeyWidth + 3.0F * kKeypadColumnSpacing;
constexpr float kCalculatorActionsWidth =
    2.0F * kScientificKeypadWidth + kMemoryKeyWidth + kSectionSpacing +
    2.0F * kControlsRowSpacing + 1.0F;

#define _(message) plainroot_i18n_gettext_v1("plainroot-calculator", message)

std::uint32_t length(const char* text) {
  return static_cast<std::uint32_t>(std::string_view(text).size());
}

void set_error(std::string* error, const char* text) {
  if (error != nullptr) *error = text;
}

struct KeySpec {
  const char* face;
  const char* token;
  const char* accessible_name;
  CalculatorUi::KeyAction action;
  std::uint32_t style;
};

const char* translate_accessible_name(const char* source) {
  if (std::strcmp(source, "Clear expression") == 0) return _("Clear expression");
  if (std::strcmp(source, "Open parenthesis") == 0) return _("Open parenthesis");
  if (std::strcmp(source, "Close parenthesis") == 0)
    return _("Close parenthesis");
  if (std::strcmp(source, "Divide") == 0) return _("Divide");
  if (std::strcmp(source, "Multiply") == 0) return _("Multiply");
  if (std::strcmp(source, "Subtract") == 0) return _("Subtract");
  if (std::strcmp(source, "Add") == 0) return _("Add");
  if (std::strcmp(source, "Decimal point") == 0) return _("Decimal point");
  if (std::strcmp(source, "Delete last character") == 0)
    return _("Delete last character");
  if (std::strcmp(source, "Calculate") == 0) return _("Calculate");
  if (std::strcmp(source, "Sine") == 0) return _("Sine");
  if (std::strcmp(source, "Cosine") == 0) return _("Cosine");
  if (std::strcmp(source, "Tangent") == 0) return _("Tangent");
  if (std::strcmp(source, "Inverse sine") == 0) return _("Inverse sine");
  if (std::strcmp(source, "Inverse cosine") == 0)
    return _("Inverse cosine");
  if (std::strcmp(source, "Inverse tangent") == 0)
    return _("Inverse tangent");
  if (std::strcmp(source, "Natural logarithm") == 0)
    return _("Natural logarithm");
  if (std::strcmp(source, "Common logarithm") == 0)
    return _("Common logarithm");
  if (std::strcmp(source, "Square root") == 0) return _("Square root");
  if (std::strcmp(source, "Square") == 0) return _("Square");
  if (std::strcmp(source, "Power") == 0) return _("Power");
  if (std::strcmp(source, "Reciprocal") == 0) return _("Reciprocal");
  if (std::strcmp(source, "Pi") == 0) return _("Pi");
  if (std::strcmp(source, "Euler's number") == 0) return _("Euler's number");
  if (std::strcmp(source, "Factorial") == 0) return _("Factorial");
  if (std::strcmp(source, "Percent") == 0) return _("Percent");
  if (std::strcmp(source, "Absolute value") == 0) return _("Absolute value");
  if (std::strcmp(source, "Exponential") == 0) return _("Exponential");
  if (std::strcmp(source, "Clear memory") == 0) return _("Clear memory");
  if (std::strcmp(source, "Recall memory") == 0) return _("Recall memory");
  if (std::strcmp(source, "Add result to memory") == 0)
    return _("Add result to memory");
  if (std::strcmp(source, "Subtract result from memory") == 0)
    return _("Subtract result from memory");
  if (std::strcmp(source, "Store result in memory") == 0)
    return _("Store result in memory");
  return source;
}

constexpr KeySpec kBasicKeys[] = {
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
    {"⌫", nullptr, "Delete last character", CalculatorUi::KeyAction::erase,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"=", nullptr, "Calculate", CalculatorUi::KeyAction::evaluate,
     PLAINROOT_UI_BUTTON_STYLE_FILLED},
};

constexpr KeySpec kScientificKeys[] = {
    {"sin", "sin(", "Sine", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"cos", "cos(", "Cosine", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"tan", "tan(", "Tangent", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"asin", "asin(", "Inverse sine", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"acos", "acos(", "Inverse cosine", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"atan", "atan(", "Inverse tangent", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"ln", "ln(", "Natural logarithm", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"log", "log(", "Common logarithm", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"√", "sqrt(", "Square root", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"x²", "^2", "Square", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"xʸ", "^(", "Power", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"1/x", "1/(", "Reciprocal", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"π", "pi", "Pi", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"e", "e", "Euler's number", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"!", "!", "Factorial", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"%", "%", "Percent", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"abs", "abs(", "Absolute value", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"exp", "exp(", "Exponential", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
};

constexpr KeySpec kMemoryKeys[] = {
    {"MC", nullptr, "Clear memory", CalculatorUi::KeyAction::memory_clear,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"MR", nullptr, "Recall memory", CalculatorUi::KeyAction::memory_recall,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"M+", nullptr, "Add result to memory", CalculatorUi::KeyAction::memory_add,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"M−", nullptr, "Subtract result from memory",
     CalculatorUi::KeyAction::memory_subtract,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
    {"MS", nullptr, "Store result in memory",
     CalculatorUi::KeyAction::memory_store,
     PLAINROOT_UI_BUTTON_STYLE_OUTLINED},
};

}  // namespace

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
  auto* padding =
      plainroot_ui_padding_create_v1(context_, 20.0F, 12.0F, 20.0F, 20.0F, 1.0F);
  auto* content = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 14.0F, 1.0F);
  if (!append(root, plainroot_toolkit_app_bar_get_widget_v1(app_bar_), error) ||
      !append(root, padding, error) || !append(padding, content, error))
    return false;

  auto* display_card = plainroot_ui_card_create_v1(
      context_, PLAINROOT_UI_CARD_FILLED, 0.0F);
  auto* display_content = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  const char* initial_expression = "—";
  expression_display_ = plainroot_ui_label_create_v1(
      context_, initial_expression, length(initial_expression),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  const char* initial_result = "—";
  result_display_ = plainroot_ui_label_create_v1(
      context_, initial_result, length(initial_result),
      PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
  const char* expression_name = _("Calculation expression");
  const char* result_name = _("Result");
  if (!append(content, display_card, error) ||
      !append(display_card, display_content, error) ||
      expression_display_ == nullptr || result_display_ == nullptr ||
      plainroot_ui_widget_set_accessible_name_v1(
          expression_display_, expression_name, length(expression_name)) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(
          result_display_, result_name, length(result_name)) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          expression_display_, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          result_display_, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_label_set_typography_v1(
          expression_display_, PLAINROOT_UI_LABEL_BODY_MEDIUM) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_label_set_typography_v1(
          result_display_, PLAINROOT_UI_LABEL_DISPLAY_SMALL) !=
          PLAINROOT_UI_RESULT_OK ||
      !append(display_content, expression_display_, error) ||
      !append(display_content, result_display_, error))
    return false;

  const auto add_keypad = [this, error](plainroot_ui_widget* parent,
                                        const KeySpec* keys,
                                        std::size_t key_count,
                                        std::uint32_t columns,
                                        float key_width) {
    auto* centered = plainroot_ui_alignment_create_v1(
        context_, PLAINROOT_UI_ALIGN_CENTER, PLAINROOT_UI_ALIGN_STRETCH,
        0.0F);
    auto* grid = plainroot_ui_grid_create_v1(
        context_, columns, kKeypadColumnSpacing, kKeypadColumnSpacing, 0.0F);
    if (centered == nullptr || grid == nullptr ||
        plainroot_ui_widget_set_text_direction_v1(
            grid, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
        !append(parent, centered, error) || !append(centered, grid, error))
      return false;
    for (std::size_t index = 0; index < key_count; ++index) {
      if (key_binding_count_ >= key_bindings_.size()) {
        set_error(error, _("Unable to assemble the calculator interface."));
        return false;
      }
      auto& binding = key_bindings_[key_binding_count_++];
      binding = {this, keys[index].token,
                 translate_accessible_name(keys[index].accessible_name),
                 keys[index].action};
      auto* button = plainroot_ui_button_create_v1(
          context_, keys[index].face, length(keys[index].face), 0.0F,
          key_activated, &binding);
      if (button == nullptr ||
          plainroot_ui_button_set_style_v1(button, keys[index].style) !=
              PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_widget_set_minimum_size_v1(
              button, key_width, kButtonHeight) != PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_widget_set_accessible_name_v1(
              button, binding.accessible_name,
              length(binding.accessible_name)) != PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_widget_set_text_direction_v1(
              button, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
          !append(grid, button, error))
        return false;
    }
    return true;
  };

  // Keep both keypads in one row so their buttons share the same baseline.
  // Memory controls sit beside the basic keypad, across the divider.
  auto* controls_card = plainroot_ui_card_create_v1(
      context_, PLAINROOT_UI_CARD_FILLED, 1.0F);
  auto* controls_alignment = plainroot_ui_alignment_create_v1(
      context_, PLAINROOT_UI_ALIGN_CENTER, PLAINROOT_UI_ALIGN_STRETCH, 1.0F);
  auto* controls_column = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, kSectionSpacing, 0.0F);
  auto* controls_row = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, kControlsRowSpacing, 0.0F);
  auto* actions_view = plainroot_ui_alignment_create_v1(
      context_, PLAINROOT_UI_ALIGN_CENTER, PLAINROOT_UI_ALIGN_STRETCH, 1.0F);
  auto* history_view = plainroot_ui_alignment_create_v1(
      context_, PLAINROOT_UI_ALIGN_CENTER, PLAINROOT_UI_ALIGN_STRETCH, 1.0F);
  history_scroll_area_ = plainroot_ui_scroll_area_create_v1(
      context_, kCalculatorActionsWidth, 0.0F, 1.0F);
  auto* history_content = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, kSectionSpacing, 1.0F);
  view_switcher_ = plainroot_ui_view_switcher_create_v1(context_, 1.0F);
  auto* basic_group = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, kSectionSpacing, 0.0F);
  auto* advanced_keypad = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  auto* memory_keypad = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  auto* divider = plainroot_ui_divider_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL,
      PLAINROOT_UI_COLOR_OUTLINE_VARIANT_V3, 0.0F);
  auto* basic_content = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  auto* angle_memory_row = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, kSectionSpacing, 0.0F);
  const char* expression_header = _("Expression");
  const char* result_header = _("Result");
  const char* history_name = _("History");
  const plainroot_ui_table_column_v1 history_columns[] = {
      {sizeof(plainroot_ui_table_column_v1), expression_header,
       length(expression_header), 2.0F},
      {sizeof(plainroot_ui_table_column_v1), result_header,
       length(result_header), 1.0F},
  };
  history_table_ = plainroot_ui_table_create_v1(
      context_, history_columns, 2, history_name, length(history_name), 1.0F);
  const char* no_history = _("No calculations yet.");
  history_empty_label_ = plainroot_ui_label_create_v1(
      context_, no_history, length(no_history),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  if (controls_card == nullptr || controls_alignment == nullptr ||
      controls_column == nullptr || controls_row == nullptr ||
      actions_view == nullptr || history_view == nullptr ||
      history_scroll_area_ == nullptr || history_content == nullptr ||
      view_switcher_ == nullptr || basic_group == nullptr ||
      advanced_keypad == nullptr || memory_keypad == nullptr ||
      divider == nullptr || basic_content == nullptr ||
      angle_memory_row == nullptr || history_table_ == nullptr ||
      history_empty_label_ == nullptr ||
      plainroot_ui_widget_set_text_direction_v1(
          controls_row, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          basic_group, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          angle_memory_row, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          basic_content, text_direction_) != PLAINROOT_UI_RESULT_OK ||
      !append(content, controls_card, error) ||
      !append(controls_card, controls_alignment, error) ||
      !append(controls_alignment, controls_column, error) ||
      !append(controls_column, angle_memory_row, error) ||
      !append(controls_column, view_switcher_, error) ||
      !append(view_switcher_, actions_view, error) ||
      !append(view_switcher_, history_view, error) ||
      !append(actions_view, controls_row, error) ||
      !append(history_view, history_scroll_area_, error) ||
      !append(history_scroll_area_, history_content, error) ||
      !append(history_content, history_empty_label_, error) ||
      !append(history_content, history_table_, error) ||
      !append(controls_row, advanced_keypad, error) ||
      !append(controls_row, divider, error) ||
      !append(controls_row, basic_group, error))
    return false;

  if (!append(basic_group, memory_keypad, error) ||
      !append(basic_group, basic_content, error))
    return false;

  auto& view_binding = key_bindings_[key_binding_count_++];
  view_binding = {this, nullptr, nullptr, KeyAction::toggle_history_view};
  const char* history_label = _("History");
  view_toggle_button_ = plainroot_ui_button_create_v1(
      context_, history_label, length(history_label), 0.0F, key_activated,
      &view_binding);
  if (view_toggle_button_ == nullptr ||
      plainroot_ui_button_set_style_v1(
          view_toggle_button_, PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_minimum_size_v1(
          view_toggle_button_, 120.0F, kButtonHeight) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          view_toggle_button_, PLAINROOT_UI_TEXT_LTR) !=
          PLAINROOT_UI_RESULT_OK ||
      !append(angle_memory_row, view_toggle_button_, error))
    return false;

  auto& angle_binding = key_bindings_[key_binding_count_++];
  angle_binding = {this, nullptr, nullptr, KeyAction::toggle_angle_unit};
  const char* angle_label = _("Degrees");
  const char* angle_face = "°";
  angle_button_ = plainroot_ui_button_create_v1(
      context_, angle_face, length(angle_face), 0.0F, key_activated,
      &angle_binding);
  if (angle_button_ == nullptr ||
      plainroot_ui_button_set_style_v1(
          angle_button_, PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_minimum_size_v1(
          angle_button_, 72.0F, 40.0F) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(
          angle_button_, angle_label, length(angle_label)) !=
          PLAINROOT_UI_RESULT_OK ||
      !append(angle_memory_row, angle_button_, error))
    return false;

  memory_status_ = plainroot_ui_label_create_v1(
      context_, _("Memory is empty"), length(_("Memory is empty")),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  if (memory_status_ == nullptr ||
      plainroot_ui_widget_set_flex_v1(memory_status_, 1.0F) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          memory_status_, text_direction_) != PLAINROOT_UI_RESULT_OK ||
      !append(angle_memory_row, memory_status_, error) ||
      !add_keypad(advanced_keypad, kScientificKeys,
                  std::size(kScientificKeys), 4, kScientificKeyWidth) ||
      !add_keypad(memory_keypad, kMemoryKeys, std::size(kMemoryKeys), 1,
                  kMemoryKeyWidth) ||
      !add_keypad(basic_content, kBasicKeys, std::size(kBasicKeys), 4,
                  kScientificKeyWidth))
    return false;

  const char* help = _(
      "Use the keypad or keyboard. Enter or = calculates; Backspace deletes; Escape clears.");
  status_label_ = plainroot_ui_label_create_v1(
      context_, help, length(help), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3,
      0.0F);
  if (status_label_ == nullptr || !append(content, status_label_, error))
    return false;
  if (plainroot_ui_context_set_root_v1(context_, root) !=
      PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("Unable to set the calculator interface as window content."));
    return false;
  }
  update_angle_button();
  update_view_toggle();
  update_history_view();
  update_memory_status();
  return true;
}

}  // namespace plainroot::calculator
