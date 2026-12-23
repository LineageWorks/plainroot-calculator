#include "calculator_ui.hpp"
#include "calculator_graph_view.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/ui/content.h>
#include <plainroot/ui/style.h>
#include <plainroot/ui/theme.h>

#include <algorithm>
#include <cstring>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

namespace plainroot::calculator {
namespace {

constexpr float kButtonHeight = 56.0F;
constexpr float kKeypadColumnSpacing = 6.0F;
constexpr float kKeypadInlinePadding = 12.0F;
constexpr float kKeypadBlockPadding = 8.0F;
constexpr float kSectionSpacing = 12.0F;
constexpr float kKeyWidth = 64.0F;
constexpr float kPageInset = 16.0F;
constexpr float kStandardWidth = 480.0F;
constexpr float kBankSpacing = 16.0F;
constexpr float kScientificWidth = 2.0F * kStandardWidth + kBankSpacing;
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
  if (std::strcmp(source, "Change sign") == 0) return _("Change sign");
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
    {"AC", nullptr, "Clear expression", CalculatorUi::KeyAction::clear,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"⌫", nullptr, "Delete last character", CalculatorUi::KeyAction::erase,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"%", "%", "Percent", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"÷", "/", "Divide", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"7", "7", "7", CalculatorUi::KeyAction::insert, PLAINROOT_UI_BUTTON_STYLE_FILLED},
    {"8", "8", "8", CalculatorUi::KeyAction::insert, PLAINROOT_UI_BUTTON_STYLE_FILLED},
    {"9", "9", "9", CalculatorUi::KeyAction::insert, PLAINROOT_UI_BUTTON_STYLE_FILLED},
    {"×", "*", "Multiply", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"4", "4", "4", CalculatorUi::KeyAction::insert, PLAINROOT_UI_BUTTON_STYLE_FILLED},
    {"5", "5", "5", CalculatorUi::KeyAction::insert, PLAINROOT_UI_BUTTON_STYLE_FILLED},
    {"6", "6", "6", CalculatorUi::KeyAction::insert, PLAINROOT_UI_BUTTON_STYLE_FILLED},
    {"−", "-", "Subtract", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"1", "1", "1", CalculatorUi::KeyAction::insert, PLAINROOT_UI_BUTTON_STYLE_FILLED},
    {"2", "2", "2", CalculatorUi::KeyAction::insert, PLAINROOT_UI_BUTTON_STYLE_FILLED},
    {"3", "3", "3", CalculatorUi::KeyAction::insert, PLAINROOT_UI_BUTTON_STYLE_FILLED},
    {"+", "+", "Add", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"±", nullptr, "Change sign", CalculatorUi::KeyAction::negate,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {"0", "0", "0", CalculatorUi::KeyAction::insert, PLAINROOT_UI_BUTTON_STYLE_FILLED},
    {".", ".", "Decimal point", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED},
    {"=", nullptr, "Calculate", CalculatorUi::KeyAction::evaluate,
     PLAINROOT_UI_BUTTON_STYLE_FILLED},
};

constexpr KeySpec kScientificKeys[] = {
    {"(", "(", "Open parenthesis", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
    {")", ")", "Close parenthesis", CalculatorUi::KeyAction::insert,
     PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL},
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

bool contains_focus(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0) return true;
  std::size_t count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(widget, &count) != PLAINROOT_UI_RESULT_OK)
    return false;
  for (std::size_t index = 0; index < count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, index, &child) == PLAINROOT_UI_RESULT_OK &&
        contains_focus(child)) return true;
  }
  return false;
}

}  // namespace

bool CalculatorUi::append(plainroot_ui_widget* parent,
                          plainroot_ui_widget* child, std::string* error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  set_error(error, _("Unable to assemble the calculator interface."));
  return false;
}

bool CalculatorUi::build_display(plainroot_ui_widget* parent, std::string* error) {
  auto* display = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4.0F, 0.0F);
  if (!append(parent, display, error)) return false;
  auto* frame = plainroot_ui_padding_create_v1(context_, 8.0F, 8.0F, 8.0F, 8.0F, 0.0F);
  auto* readouts = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 4.0F, 0.0F);
  constexpr char frame_class[] = "calculator-output-frame";
  if (!append(display, frame, error) || !append(frame, readouts, error) ||
      plainroot_ui_widget_set_style_classes_v1(frame, frame_class, length(frame_class)) !=
          PLAINROOT_UI_RESULT_OK) return false;

  const auto add_readout = [&](const char* name, uint32_t color, uint32_t typography,
                               plainroot_ui_widget*& label, plainroot_ui_widget*& scroll) {
    scroll = plainroot_ui_horizontal_scroll_area_create_v1(context_, 0.0F, 0.0F);
    auto* align = plainroot_ui_alignment_create_v1(
        context_, PLAINROOT_UI_ALIGN_END, PLAINROOT_UI_ALIGN_CENTER, 0.0F);
    label = plainroot_ui_label_create_v1(context_, "—", length("—"), color, 0.0F);
    return append(readouts, scroll, error) && append(scroll, align, error) &&
        append(align, label, error) &&
        plainroot_ui_scroll_area_set_keyboard_navigation_v1(scroll, 1) == PLAINROOT_UI_RESULT_OK &&
        plainroot_ui_widget_set_text_direction_v1(scroll, PLAINROOT_UI_TEXT_LTR) == PLAINROOT_UI_RESULT_OK &&
        plainroot_ui_widget_set_accessible_name_v1(scroll, name, length(name)) == PLAINROOT_UI_RESULT_OK &&
        plainroot_ui_label_set_typography_v1(label, typography) == PLAINROOT_UI_RESULT_OK;
  };

  result_context_ = plainroot_ui_rich_text_create_v1(context_, 0.0F, 0.0F);
  return add_readout(_("Calculation expression"), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3,
                     PLAINROOT_UI_LABEL_HEADLINE_SMALL, expression_display_, expression_scroll_) &&
      add_readout(_("Result"), PLAINROOT_UI_COLOR_ON_SURFACE_V3,
                  PLAINROOT_UI_LABEL_DISPLAY_LARGE, result_display_, result_scroll_) &&
      append(readouts, result_context_, error) &&
      plainroot_ui_widget_set_visible_v1(result_context_, 0) == PLAINROOT_UI_RESULT_OK;
}

bool CalculatorUi::build_readonly_value(
    plainroot_ui_widget* body, const char* name, const char* viewport,
    const char* complete, const char* absent, plainroot_ui_widget*& block,
    plainroot_ui_widget*& text, plainroot_ui_widget*& empty, std::string* error) {
  auto* label = plainroot_ui_label_create_v1(
      context_, name, length(name), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  block = plainroot_ui_code_block_create_v1(context_, "", 0, 0.0F, 2, 0.0F);
  empty = plainroot_ui_rich_text_create_v1(context_, 0.0F, 0.0F);
  return append(body, label, error) && append(body, block, error) &&
      append(body, empty, error) &&
      plainroot_ui_rich_text_set_plain_text_v1(empty, absent, length(absent)) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_code_block_get_text_widget_v1(block, &text) == PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_accessible_name_v1(block, viewport, length(viewport)) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_accessible_name_v1(text, complete, length(complete)) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_input_callbacks_v1(text, inspector_input, nullptr, nullptr, this) ==
          PLAINROOT_UI_RESULT_OK;
}

bool CalculatorUi::build_inspector(std::string* error) {
  const char* title = _("Calculation details");
  const char* close = _("Close calculation details");
  inspector_content_ = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto* header = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 0.0F);
  auto* header_actions = plainroot_ui_wrap_create_v1(context_, 8.0F, 8.0F, 0.0F);
  auto* heading = plainroot_ui_rich_text_create_v1(context_, 0.0F, 0.0F);
  const char* close_face = _("Close");
  auto* close_button = plainroot_ui_button_create_v1(
      context_, close_face, length(close_face), 0.0F,
      [](void* data, plainroot_ui_widget*) {
        static_cast<CalculatorUi*>(data)->dismiss_inspector();
      }, this);
  auto* scroll = plainroot_ui_vertical_scroll_area_create_v1(context_, 0.0F, 0.0F, 1.0F);
  auto* body = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 1.0F);
  inspector_context_ = plainroot_ui_rich_text_create_v1(context_, 0.0F, 0.0F);
  return append(inspector_content_, header, error) && append(header, heading, error) &&
      append(header, header_actions, error) && append(header_actions, close_button, error) &&
      plainroot_ui_widget_set_accessible_name_v1(inspector_content_, title, length(title)) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_accessible_name_v1(heading, title, length(title)) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_rich_text_set_plain_text_v1(heading, title, length(title)) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_widget_set_accessible_name_v1(close_button, close, length(close)) ==
          PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_button_set_style_v1(close_button, PLAINROOT_UI_BUTTON_STYLE_TEXT) ==
          PLAINROOT_UI_RESULT_OK &&
      append(inspector_content_, scroll, error) && append(scroll, body, error) &&
      plainroot_ui_scroll_area_set_keyboard_navigation_v1(scroll, 1) == PLAINROOT_UI_RESULT_OK &&
      build_readonly_value(body, _("Expression"), _("Expression viewport"), _("Complete expression"),
                _("No expression entered."), inspector_expression_block_,
                inspector_expression_text_, inspector_empty_expression_, error) &&
      build_readonly_value(body, _("Result"), _("Result viewport"), _("Complete result"),
                _("No result available."), inspector_result_block_,
                inspector_result_text_, inspector_empty_result_, error) &&
      append(body, inspector_context_, error);
}

bool CalculatorUi::build(std::string* error) {
  const char* title = _("Calculator");
  plainroot_toolkit_app_bar_options_v1 app_bar_options{};
  app_bar_options.struct_size = sizeof(app_bar_options);
  app_bar_options.title_utf8 = title;
  app_bar_options.title_length = length(title);
  const char* close_label = _("Close Calculator");
  const plainroot_toolkit_app_bar_action_v2 close_action{
      sizeof(close_action), 1, PLAINROOT_UI_ICON_CLOSE, close_label, length(close_label), 1,
      [](void* data, plainroot_ui_widget*) {
        auto& owner = *static_cast<CalculatorUi*>(data);
        if (owner.window_ != nullptr) (void)plainroot_toolkit_window_request_close(owner.window_);
      }, this};
  if (plainroot_toolkit_app_bar_create_v1(context_, &app_bar_options, &app_bar_) !=
          PLAINROOT_TOOLKIT_RESULT_OK ||
      plainroot_toolkit_app_bar_set_actions_v2(app_bar_, nullptr, &close_action, 1) !=
          PLAINROOT_TOOLKIT_RESULT_OK) {
    set_error(error, _("Unable to assemble the calculator interface."));
    return false;
  }

  constexpr char key_class[] = "calculator-key";
  constexpr char digit_class[] = "calculator-digit";
  plainroot_ui_style_rule_v2 key_style{};
  key_style.struct_size = sizeof(key_style);
  key_style.widget_role = PLAINROOT_UI_WIDGET_BUTTON;
  key_style.classes_utf8 = key_class;
  key_style.classes_length = length(key_class);
  key_style.declarations.struct_size = sizeof(key_style.declarations);
  key_style.declarations.base.struct_size = sizeof(key_style.declarations.base);
  key_style.declarations.property_mask = PLAINROOT_UI_STYLE_PADDING_V2;
  key_style.declarations.padding_left = kKeypadInlinePadding;
  key_style.declarations.padding_top = kKeypadBlockPadding;
  key_style.declarations.padding_right = kKeypadInlinePadding;
  key_style.declarations.padding_bottom = kKeypadBlockPadding;

  auto digit_style = key_style;
  digit_style.classes_utf8 = digit_class;
  digit_style.classes_length = length(digit_class);
  digit_style.declarations.base.property_mask = PLAINROOT_UI_STYLE_TEXT_COLOR_ROLE;
  digit_style.declarations.base.text_color_role = PLAINROOT_UI_COLOR_ON_SURFACE_V3;
  digit_style.declarations.property_mask = PLAINROOT_UI_STYLE_SURFACE_COLOR_ROLE_V2;
  digit_style.declarations.surface_color_role = PLAINROOT_UI_COLOR_SURFACE_CONTAINER_HIGH_V3;
  constexpr char frame_class[] = "calculator-output-frame";
  plainroot_ui_style_rule_v2 frame_style{};
  frame_style.struct_size = sizeof(frame_style);
  frame_style.widget_role = PLAINROOT_UI_WIDGET_PADDING;
  frame_style.classes_utf8 = frame_class;
  frame_style.classes_length = length(frame_class);
  frame_style.declarations.struct_size = sizeof(frame_style.declarations);
  frame_style.declarations.base.struct_size = sizeof(frame_style.declarations.base);
  frame_style.declarations.property_mask = PLAINROOT_UI_STYLE_BORDER_COLOR_ROLE_V2 |
                                             PLAINROOT_UI_STYLE_BORDER_WIDTH_V2;
  frame_style.declarations.border_color_role = PLAINROOT_UI_COLOR_OUTLINE_VARIANT_V3;
  frame_style.declarations.border_width = 1.0F;
  const plainroot_ui_style_rule_v2 styles[]{key_style, digit_style, frame_style};
  if (plainroot_ui_context_set_style_rules_v2(context_, styles, std::size(styles)) != PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("Unable to assemble the calculator interface."));
    return false;
  }

  auto* root = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  auto* page_scroll = plainroot_ui_vertical_scroll_area_create_v1(context_, 0.0F, 0.0F, 1.0F);
  page_padding_ = plainroot_ui_padding_create_v1(context_, kPageInset, 12.0F, kPageInset, 20.0F, 1.0F);
  auto* content = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 1.0F);
  const char* toolbar_name = _("Calculator toolbar");
  auto* toolbar = plainroot_ui_toolbar_create_v1(context_, toolbar_name,
                                                  length(toolbar_name), 0.0F);
  const char* workspace_label = _("Calculator workspace");
  workspace_selector_ = plainroot_ui_dropdown_create_v1(
      context_, workspace_label, length(workspace_label), 0.0F, workspace_changed, this);
  view_switcher_ = plainroot_ui_view_switcher_create_v1(context_, 0.0F);

  if (app_bar_ == nullptr || !append(root, plainroot_toolkit_app_bar_get_widget_v1(app_bar_), error) ||
      !append(root, toolbar, error) || !append(root, page_scroll, error) ||
      !append(page_scroll, page_padding_, error) || !append(page_padding_, content, error) ||
      !append(toolbar, workspace_selector_, error) || !append(content, view_switcher_, error) ||
      plainroot_ui_scroll_area_set_keyboard_navigation_v1(page_scroll, 1) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(
          workspace_selector_, workspace_label, length(workspace_label)) != PLAINROOT_UI_RESULT_OK)
    return false;

  const std::pair<Workspace, const char*> workspaces[] = {
      {Workspace::standard, _("Standard")},
      {Workspace::graph, _("Graph")},
  };
  for (const auto& [workspace, label] : workspaces)
    if (!append(workspace_selector_, plainroot_ui_list_box_option_create_v1(
        context_, label, length(label), static_cast<int32_t>(workspace), 0.0F), error))
      return false;

  const char* scientific = _("Scientific");
  // The chip's focused outline consumes a few pixels inside its measured
  // content box. Retain breathing room on both sides of the shaped label so
  // the focus treatment does not clip the first or last glyph.
  const std::string scientific_face = std::string(" ") + scientific + " ";
  scientific_toggle_ = plainroot_ui_chip_create_v2(
      context_, PLAINROOT_UI_CHIP_FILTER, scientific_face.c_str(),
      static_cast<std::uint32_t>(scientific_face.size()),
      0, 0, 0.0F, scientific_activated, this);
  const char* scientific_name = _("Scientific controls");
  const char* scientific_description = _("Show or hide scientific controls");
  if (!append(toolbar, scientific_toggle_, error) ||
      plainroot_ui_widget_set_minimum_size_v1(scientific_toggle_, kKeyWidth, 0.0F) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(scientific_toggle_, scientific_name,
          length(scientific_name)) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_description_v1(scientific_toggle_,
          scientific_description, length(scientific_description)) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_tooltip_v1(scientific_toggle_, scientific_description,
          length(scientific_description)) != PLAINROOT_UI_RESULT_OK)
    return false;

  auto* calculation = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, kSectionSpacing, 0.0F);
  history_content_ = build_history_view(error);
  graph_view_ = std::make_unique<CalculatorGraphView>();
  if (!graph_view_->initialize(context_, engine_, font_path_, language_tag_.c_str(), angle_unit_, error) ||
      history_content_ == nullptr || !build_inspector(error) || !append(view_switcher_, calculation, error) ||
      !append(view_switcher_, graph_view_->widget(), error) || !build_display(calculation, error))
    return false;

  auto* controls = plainroot_ui_adaptive_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL,
      kExpandedLayoutWidth, kBankSpacing, 0.0F);
  scientific_panel_ = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, kKeypadColumnSpacing, 1.0F);
  auto* standard_keypad = plainroot_ui_box_create_v1(context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);

  const auto add_keys = [&](plainroot_ui_widget* group, const auto* keys, std::size_t count,
                            bool scientific_only) {
    if (plainroot_ui_widget_set_text_direction_v1(group, PLAINROOT_UI_TEXT_LTR) !=
        PLAINROOT_UI_RESULT_OK) return false;
    for (std::size_t i = 0; i < count; ++i) {
      const auto& key = keys[i];
      auto& binding = key_bindings_[key_binding_count_++];
      binding = {this, key.token, translate_accessible_name(key.accessible_name),
                 key.action, scientific_only};
      auto* button = plainroot_ui_button_create_v1(
          context_, key.face, length(key.face), 0.0F, key_activated, &binding);
      const auto* classes = key.style == PLAINROOT_UI_BUTTON_STYLE_FILLED &&
          key.action == KeyAction::insert ? "calculator-key calculator-digit" : key_class;
      if (!append(group, button, error) ||
          plainroot_ui_button_set_style_v1(button, key.style) != PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_widget_set_minimum_size_v1(button, kKeyWidth, kButtonHeight) != PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_widget_set_accessible_name_v1(
              button, binding.accessible_name, length(binding.accessible_name)) != PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_widget_set_style_classes_v1(button, classes, length(classes)) != PLAINROOT_UI_RESULT_OK)
        return false;
    }
    return true;
  };

  if (!append(calculation, controls, error) ||
      plainroot_ui_adaptive_box_set_fit_v1(controls, 1) != PLAINROOT_UI_RESULT_OK ||
      !append(controls, scientific_panel_, error) || !append(controls, standard_keypad, error))
    return false;
  for (std::size_t first = 0; first < std::size(kScientificKeys); first += 4) {
    auto* group = plainroot_ui_wrap_create_v1(
        context_, kKeypadColumnSpacing, kKeypadColumnSpacing, 0.0F);
    if (!append(scientific_panel_, group, error) ||
        !add_keys(group, kScientificKeys + first, 4, true)) return false;
  }
  auto* grid = plainroot_ui_adaptive_grid_create_v1(
      context_, kKeyWidth, 4, kKeypadColumnSpacing, kKeypadColumnSpacing, 0.0F);
  if (!append(standard_keypad, grid, error) ||
      !add_keys(grid, kBasicKeys, std::size(kBasicKeys), false)) return false;

  auto& angle_binding = key_bindings_[key_binding_count_++];
  angle_binding = {this, nullptr, nullptr, KeyAction::toggle_angle_unit};
  angle_button_ = plainroot_ui_button_create_v1(context_, "°", length("°"), 0.0F,
                                               key_activated, &angle_binding);
  const char* memory = _("Memory");
  memory_button_ = plainroot_ui_button_create_v1(
      context_, "M", 1, 0.0F,
      [](void* data, plainroot_ui_widget*) {
        auto& owner = *static_cast<CalculatorUi*>(data);
        if (!owner.modal_open() && owner.workspace_ == Workspace::standard)
          (void)plainroot_ui_menu_set_open_v1(owner.memory_menu_, 1);
      }, this);
  memory_menu_ = plainroot_ui_menu_create_v1(context_, memory_button_, 0.0F);
  memory_presence_ = plainroot_ui_label_create_v1(
      context_, "", 0, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  if (!append(toolbar, angle_button_, error) || !append(toolbar, memory_button_, error) ||
      !append(toolbar, memory_presence_, error) || memory_menu_ == nullptr ||
      plainroot_ui_button_set_style_v1(angle_button_, PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(memory_button_, PLAINROOT_UI_BUTTON_STYLE_OUTLINED) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(memory_button_, memory, length(memory)) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_tooltip_v1(memory_button_, memory, length(memory)) != PLAINROOT_UI_RESULT_OK)
    return false;
  // The menu is anchored on the button and owned by the UI context.
  for (const auto& key : kMemoryKeys) {
    auto& binding = key_bindings_[key_binding_count_++];
    const char* label = translate_accessible_name(key.accessible_name);
    binding = {this, nullptr, label, key.action};
    const std::string menu_text = std::string(key.face) + "  " + label;
    auto* item = plainroot_ui_menu_item_create_v1(
        context_, menu_text.c_str(), static_cast<std::uint32_t>(menu_text.size()),
        0.0F, key_activated, &binding);
    if (!append(memory_menu_, item, error) ||
        plainroot_ui_widget_set_accessible_name_v1(item, label, length(label)) !=
            PLAINROOT_UI_RESULT_OK)
      return false;
  }

  const char* inspect = _("Inspect calculation");
  inspect_action_ = plainroot_ui_icon_button_create_v1(
      context_, PLAINROOT_UI_ICON_VISIBILITY, inspect, length(inspect), 0.0F,
      [](void* data, plainroot_ui_widget*) {
        static_cast<CalculatorUi*>(data)->open_inspector();
      }, this);
  const char* history = _("History");
  auto* history_action = plainroot_ui_icon_button_create_v1(
      context_, PLAINROOT_UI_ICON_HISTORY, history, length(history), 0.0F,
      [](void* data, plainroot_ui_widget*) {
        static_cast<CalculatorUi*>(data)->open_history();
      }, this);
  if (!append(toolbar, inspect_action_, error) || !append(toolbar, history_action, error) ||
      plainroot_ui_widget_set_tooltip_v1(inspect_action_, inspect, length(inspect)) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_tooltip_v1(history_action, history, length(history)) !=
          PLAINROOT_UI_RESULT_OK)
    return false;

  const char* inspect_memory = _("Inspect memory");
  if (!append(memory_menu_, plainroot_ui_menu_item_create_v1(
      context_, inspect_memory, length(inspect_memory), 0.0F,
      [](void* data, plainroot_ui_widget*) {
        static_cast<CalculatorUi*>(data)->open_memory();
      }, this), error) || !build_memory_inspector(error)) return false;

  update_memory_presence();

  status_label_ = plainroot_ui_label_create_v1(
      context_, "", 0, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  if (!append(calculation, status_label_, error) ||
      plainroot_ui_context_set_root_v1(context_, root) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_dropdown_set_value_v1(workspace_selector_, static_cast<int32_t>(workspace_)) !=
          PLAINROOT_UI_RESULT_OK) {
    set_error(error, _("Unable to set the calculator interface as window content."));
    return false;
  }

  update_angle_button();
  update_workspace();
  update_history_view();
  set_status("");
  return true;
}

void CalculatorUi::workspace_changed(void* user_data, plainroot_ui_widget* dropdown) {
  auto& owner = *static_cast<CalculatorUi*>(user_data);
  std::int32_t value = 0;
  std::uint32_t has_value = 0;
  if (plainroot_ui_dropdown_get_value_v1(dropdown, &value, &has_value) != PLAINROOT_UI_RESULT_OK ||
      has_value == 0) return;
  const auto committed = static_cast<std::int32_t>(owner.workspace_);
  // Restoring the committed value can notify synchronously. The equal-value
  // path returns immediately, so a rejected request cannot commit recursively.
  if (value == committed) return;
  if (owner.modal_open() || (value != static_cast<std::int32_t>(Workspace::standard) &&
                            value != static_cast<std::int32_t>(Workspace::graph))) {
    (void)plainroot_ui_dropdown_set_value_v1(dropdown, committed);
    return;
  }
  if (value == static_cast<std::int32_t>(Workspace::graph))
    (void)plainroot_ui_menu_set_open_v1(owner.memory_menu_, 0);
  (void)plainroot_ui_widget_accessibility_perform_action_v1(
      owner.workspace_selector_, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  owner.workspace_ = static_cast<Workspace>(value);
  owner.update_workspace();
}

void CalculatorUi::scientific_activated(void* user_data, plainroot_ui_widget* chip) {
  auto& owner = *static_cast<CalculatorUi*>(user_data);
  std::uint32_t selected = 0;
  if (plainroot_ui_chip_get_selected_v1(chip, &selected) != PLAINROOT_UI_RESULT_OK) return;
  if (owner.modal_open() || owner.workspace_ != Workspace::standard) {
    (void)plainroot_ui_chip_set_selected_v1(chip, owner.scientific_enabled_);
    return;
  }
  const bool enabled = selected != 0;
  if (enabled == owner.scientific_enabled_) return;
  if (!enabled && contains_focus(owner.scientific_panel_))
    (void)plainroot_ui_widget_accessibility_perform_action_v1(
        chip, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  owner.scientific_enabled_ = enabled;
  owner.update_workspace();
}

void CalculatorUi::update_workspace() {
  const bool calculation = workspace_ == Workspace::standard;
  const std::uint32_t view = calculation ? 0U : 1U;
  (void)plainroot_ui_view_switcher_set_active_v1(view_switcher_, view);
  (void)plainroot_ui_widget_set_flex_v1(view_switcher_, calculation ? 0.0F : 1.0F);
  (void)plainroot_ui_chip_set_selected_v1(scientific_toggle_, scientific_enabled_);
  (void)plainroot_ui_widget_set_visible_v1(scientific_toggle_, calculation);
  (void)plainroot_ui_widget_set_visible_v1(scientific_panel_, calculation && scientific_enabled_);
  (void)plainroot_ui_widget_set_visible_v1(angle_button_, calculation);
  (void)plainroot_ui_widget_set_visible_v1(memory_button_, calculation);
  (void)plainroot_ui_widget_set_visible_v1(memory_presence_, calculation && has_memory_);
  (void)plainroot_ui_widget_set_visible_v1(inspect_action_, calculation);
  update_responsive_layout();
}

void CalculatorUi::on_window_resize(float content_width) {
  content_width_ = content_width;
  // The selected dropdown text is consumer-owned. Refresh it at the actual
  // window allocation after Toolkit applies the active text theme.
  (void)plainroot_ui_dropdown_set_value_v1(
      workspace_selector_, static_cast<std::int32_t>(workspace_));
  update_responsive_layout();
}

void CalculatorUi::update_responsive_layout() {
  float inset = kPageInset;
  if (workspace_ == Workspace::standard) {
    const float width = scientific_enabled_ ? kScientificWidth : kStandardWidth;
    inset = std::max(kPageInset, (content_width_ - width) / 2.0F);
  }
  (void)plainroot_ui_padding_set_insets_v1(page_padding_, inset, 12.0F, inset, 20.0F);
}

}  // namespace plainroot::calculator
