#include "calculator_ui.hpp"
#include "calculator_graph_view.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/ui/content.h>
#include <plainroot/ui/theme.h>

#include <cstring>
#include <cstdint>
#include <iterator>
#include <string_view>

namespace plainroot::calculator {
namespace {

constexpr float kButtonHeight = 48.0F;
constexpr float kKeypadColumnSpacing = 6.0F;
constexpr float kSectionSpacing = 12.0F;
constexpr float kKeyWidth = 64.0F;
// Two side-by-side panels fit once the four-column keypad grids and their
// spacing have enough room to keep every key at its minimum width.
constexpr float kExpandedLayoutWidth = 680.0F;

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
  auto* page_scroll = plainroot_ui_vertical_scroll_area_create_v1(
      context_, 0.0F, 0.0F, 1.0F);
  auto* padding = plainroot_ui_padding_create_v1(
      context_, 16.0F, 12.0F, 16.0F, 20.0F, 1.0F);
  auto* content = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 1.0F);
  if (root == nullptr || page_scroll == nullptr || padding == nullptr ||
      content == nullptr ||
      !append(root, plainroot_toolkit_app_bar_get_widget_v1(app_bar_), error) ||
      !append(root, page_scroll, error) || !append(page_scroll, padding, error) ||
      !append(padding, content, error))
    return false;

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
  if (expression_display_ == nullptr || result_display_ == nullptr ||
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
      !append(content, display_content, error) ||
      !append(display_content, expression_display_, error) ||
      !append(display_content, result_display_, error))
    return false;

  const auto add_buttons = [this, error](plainroot_ui_widget* parent,
                                         const KeySpec* keys,
                                         std::size_t key_count) {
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
              button, kKeyWidth, kButtonHeight) != PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_widget_set_accessible_name_v1(
              button, binding.accessible_name,
              length(binding.accessible_name)) != PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_widget_set_text_direction_v1(
              button, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
          !append(parent, button, error))
        return false;
    }
    return true;
  };
  const auto add_keypad = [this, error, &add_buttons](
                              plainroot_ui_widget* parent,
                              const KeySpec* keys, std::size_t key_count,
                              std::uint32_t horizontal_alignment) {
    auto* centered = plainroot_ui_alignment_create_v1(
        context_, horizontal_alignment, PLAINROOT_UI_ALIGN_START,
        0.0F);
    auto* grid = plainroot_ui_adaptive_grid_create_v1(
        context_, kKeyWidth, 4, kKeypadColumnSpacing, kKeypadColumnSpacing,
        0.0F);
    if (centered == nullptr || grid == nullptr ||
        plainroot_ui_widget_set_text_direction_v1(
            grid, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
        !append(parent, centered, error) || !append(centered, grid, error))
      return false;
    return add_buttons(grid, keys, key_count);
  };

  auto* toolbar = plainroot_ui_adaptive_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL,
      600.0F, kSectionSpacing, 0.0F);
  auto* toolbar_actions = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, kSectionSpacing, 0.0F);
  auto* actions_view = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, kSectionSpacing, 0.0F);
  auto* history_view = build_history_view(error);
  graph_view_ = std::make_unique<CalculatorGraphView>();
  if (graph_view_ == nullptr ||
      !graph_view_->initialize(context_, engine_, font_path_,
                               language_tag_.c_str(), angle_unit_, error))
    return false;
  auto* graph_view = graph_view_->widget();
  view_switcher_ = plainroot_ui_view_switcher_create_v1(context_, 0.0F);
  auto* controls_row = plainroot_ui_adaptive_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL,
      kExpandedLayoutWidth, 16.0F, 0.0F);
  auto* controls_alignment = plainroot_ui_alignment_create_v1(
      context_, PLAINROOT_UI_ALIGN_STRETCH, PLAINROOT_UI_ALIGN_START, 0.0F);
  scientific_panel_ = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  memory_keypad_ = plainroot_ui_adaptive_grid_create_v1(
      context_, kKeyWidth, 5, kKeypadColumnSpacing, kKeypadColumnSpacing,
      0.0F);
  basic_panel_ = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, kSectionSpacing, 1.0F);
  vertical_divider_ = plainroot_ui_divider_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL,
      PLAINROOT_UI_COLOR_OUTLINE_VARIANT_V3, 0.0F);
  horizontal_divider_ = plainroot_ui_divider_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL,
      PLAINROOT_UI_COLOR_OUTLINE_VARIANT_V3, 0.0F);
  auto* basic_content = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
  if (toolbar == nullptr || toolbar_actions == nullptr ||
      actions_view == nullptr || history_view == nullptr || graph_view == nullptr ||
      view_switcher_ == nullptr || controls_row == nullptr ||
      controls_alignment == nullptr ||
      scientific_panel_ == nullptr || memory_keypad_ == nullptr ||
      basic_panel_ == nullptr ||
      vertical_divider_ == nullptr || horizontal_divider_ == nullptr ||
      basic_content == nullptr ||
      plainroot_ui_widget_set_text_direction_v1(
          toolbar, text_direction_) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          controls_row, text_direction_) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          toolbar_actions, text_direction_) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          memory_keypad_, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          basic_panel_, text_direction_) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          basic_content, text_direction_) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_visible_v1(scientific_panel_, 0) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_visible_v1(vertical_divider_, 0) !=
          PLAINROOT_UI_RESULT_OK ||
      !append(content, toolbar, error) ||
      !append(content, view_switcher_, error) ||
      !append(view_switcher_, actions_view, error) ||
      !append(view_switcher_, history_view, error) ||
      !append(view_switcher_, graph_view, error) ||
      !append(actions_view, controls_alignment, error) ||
      !append(controls_alignment, controls_row, error) ||
      !append(controls_row, scientific_panel_, error) ||
      !append(controls_row, vertical_divider_, error) ||
      !append(controls_row, horizontal_divider_, error) ||
      plainroot_ui_widget_set_visible_v1(horizontal_divider_, 0) !=
          PLAINROOT_UI_RESULT_OK ||
      !append(controls_row, basic_panel_, error) ||
      !append(basic_panel_, memory_keypad_, error) ||
      !append(basic_panel_, basic_content, error) ||
      !add_keypad(scientific_panel_, kScientificKeys,
                  std::size(kScientificKeys), PLAINROOT_UI_ALIGN_STRETCH) ||
      !add_buttons(memory_keypad_, kMemoryKeys, std::size(kMemoryKeys)) ||
      !add_keypad(basic_content, kBasicKeys, std::size(kBasicKeys),
                  PLAINROOT_UI_ALIGN_STRETCH))
    return false;

  view_mode_group_ = plainroot_ui_button_group_create_v1(
      context_, 0.0F, view_mode_changed, this);
  const char* calculator_label = _("Calculator");
  const char* history_label = _("History");
  const char* graph_label = _("Graph");
  auto* calculator_option = plainroot_ui_button_group_option_create_v1(
      context_, calculator_label, length(calculator_label), 0, 0.0F);
  auto* history_option = plainroot_ui_button_group_option_create_v1(
      context_, history_label, length(history_label), 1, 0.0F);
  auto* graph_option = plainroot_ui_button_group_option_create_v1(
      context_, graph_label, length(graph_label), 2, 0.0F);
  if (view_mode_group_ == nullptr || calculator_option == nullptr ||
      history_option == nullptr || graph_option == nullptr ||
      plainroot_ui_widget_set_text_direction_v1(
          view_mode_group_, text_direction_) != PLAINROOT_UI_RESULT_OK ||
      !append(toolbar, view_mode_group_, error) ||
      !append(toolbar, toolbar_actions, error) ||
      !append(view_mode_group_, calculator_option, error) ||
      !append(view_mode_group_, history_option, error) ||
      !append(view_mode_group_, graph_option, error))
    return false;

  auto& scientific_binding = key_bindings_[key_binding_count_++];
  scientific_binding = {this, nullptr, nullptr,
                        KeyAction::toggle_scientific_view};
  const char* scientific_name = _("Scientific functions");
  const char* scientific_face = "ƒx";
  scientific_toggle_button_ = plainroot_ui_button_create_v1(
      context_, scientific_face, length(scientific_face), 0.0F,
      key_activated, &scientific_binding);
  if (scientific_toggle_button_ == nullptr ||
      plainroot_ui_button_set_style_v1(
          scientific_toggle_button_, PLAINROOT_UI_BUTTON_STYLE_OUTLINED) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_minimum_size_v1(
          scientific_toggle_button_, kButtonHeight, kButtonHeight) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(
          scientific_toggle_button_, scientific_name,
          length(scientific_name)) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_description_v1(
          scientific_toggle_button_, _("Show scientific functions"),
          length(_("Show scientific functions"))) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          scientific_toggle_button_, PLAINROOT_UI_TEXT_LTR) !=
          PLAINROOT_UI_RESULT_OK ||
      !append(toolbar_actions, scientific_toggle_button_, error))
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
          angle_button_, 72.0F, kButtonHeight) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(
          angle_button_, angle_label, length(angle_label)) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          angle_button_, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      !append(toolbar_actions, angle_button_, error))
    return false;

  memory_status_ = plainroot_ui_label_create_v1(
      context_, _("Memory is empty"), length(_("Memory is empty")),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 1.0F);
  if (memory_status_ == nullptr ||
      plainroot_ui_widget_set_text_direction_v1(
          memory_status_, text_direction_) != PLAINROOT_UI_RESULT_OK ||
      !append(toolbar_actions, memory_status_, error))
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
  update_view_mode();
  update_history_view();
  update_memory_status();
  return true;
}

void CalculatorUi::view_mode_changed(void* user_data,
                                     plainroot_ui_widget* group) {
  auto* self = static_cast<CalculatorUi*>(user_data);
  if (self == nullptr || group == nullptr || self->view_switcher_ == nullptr)
    return;
  std::int32_t value = 0;
  std::uint32_t has_value = 0;
  if (plainroot_ui_button_group_get_value_v1(group, &value, &has_value) ==
          PLAINROOT_UI_RESULT_OK &&
      has_value != 0 && value >= 0 && value <= 2)
    (void)plainroot_ui_view_switcher_set_active_v1(
        self->view_switcher_, static_cast<std::uint32_t>(value));
}

void CalculatorUi::on_window_resize(float content_width) {
  if (vertical_divider_ == nullptr || horizontal_divider_ == nullptr ||
      memory_status_ == nullptr || memory_keypad_ == nullptr ||
      scientific_toggle_button_ == nullptr)
    return;
  const float layout_width = content_width > 32.0F
                                 ? content_width - 32.0F
                                 : content_width;
  expanded_layout_ = layout_width >= kExpandedLayoutWidth;
  (void)plainroot_ui_widget_set_visible_v1(
      vertical_divider_, static_cast<std::uint8_t>(expanded_layout_));
  (void)plainroot_ui_widget_set_visible_v1(
      memory_status_, static_cast<std::uint8_t>(content_width >= 600.0F));
  update_responsive_layout();
}

void CalculatorUi::update_responsive_layout() {
  if (scientific_toggle_button_ == nullptr || scientific_panel_ == nullptr)
    return;
  const bool scientific_visible =
      scientific_override_ ? scientific_expanded_ : expanded_layout_;
  (void)plainroot_ui_widget_set_visible_v1(
      scientific_panel_, static_cast<std::uint8_t>(scientific_visible));
  (void)plainroot_ui_widget_set_visible_v1(
      vertical_divider_,
      static_cast<std::uint8_t>(expanded_layout_ && scientific_visible));
  (void)plainroot_ui_widget_set_visible_v1(
      horizontal_divider_,
      static_cast<std::uint8_t>(!expanded_layout_ && scientific_visible));
  (void)plainroot_ui_button_set_style_v1(
      scientific_toggle_button_,
      scientific_visible ? PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL
                         : PLAINROOT_UI_BUTTON_STYLE_OUTLINED);
  const char* description = scientific_visible
                                ? _("Hide scientific functions")
                                : _("Show scientific functions");
  (void)plainroot_ui_widget_set_accessible_description_v1(
      scientific_toggle_button_, description, length(description));
}

}  // namespace plainroot::calculator
