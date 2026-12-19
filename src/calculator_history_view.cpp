#include "calculator_ui.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/ui/theme.h>
#include <plainroot/ui/widgets.h>

#include <cstdint>
#include <string>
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

}  // namespace

plainroot_ui_widget* CalculatorUi::build_history_view(std::string* error) {
  const char* title = _("History");
  auto* sheet = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto* toolbar = plainroot_ui_wrap_create_v1(context_, 8.0F, 8.0F, 0.0F);
  auto* heading = plainroot_ui_label_create_v1(
      context_, title, length(title), PLAINROOT_UI_COLOR_ON_SURFACE_V3, 1.0F);
  const char* close_label = _("Close History");
  auto* close_button = plainroot_ui_button_create_v1(
      context_, close_label, length(close_label), 0.0F,
      [](void* data, plainroot_ui_widget*) {
        static_cast<CalculatorUi*>(data)->dismiss_history();
      }, this);
  auto* scroll_area = plainroot_ui_vertical_scroll_area_create_v1(
      context_, 0.0F, 0.0F, 1.0F);
  // A wide historical value remains inspectable in the constrained sheet.
  auto* horizontal_scroll = plainroot_ui_horizontal_scroll_area_create_v1(
      context_, 0.0F, 0.0F);
  auto* content = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 1.0F);
  history_header_ = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, 12.0F, 0.0F);
  history_empty_label_ = plainroot_ui_label_create_v1(
      context_, _("No calculations yet."), length(_("No calculations yet.")),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  history_list_ = plainroot_ui_list_create_v1(context_, 1.0F);

  const char* expression_header = _("Expression");
  const char* result_header = _("Result");
  auto* expression_heading = plainroot_ui_label_create_v1(
      context_, expression_header, length(expression_header),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 1.0F);
  auto* result_heading = plainroot_ui_label_create_v1(
      context_, result_header, length(result_header),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);

  if (sheet == nullptr || toolbar == nullptr || heading == nullptr ||
      close_button == nullptr || horizontal_scroll == nullptr ||
      scroll_area == nullptr || content == nullptr ||
      history_header_ == nullptr || history_empty_label_ == nullptr ||
      history_list_ == nullptr || expression_heading == nullptr ||
      result_heading == nullptr ||
      plainroot_ui_label_set_typography_v1(
          expression_heading, PLAINROOT_UI_LABEL_LABEL_SMALL) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_label_set_typography_v1(
          result_heading, PLAINROOT_UI_LABEL_LABEL_SMALL) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(sheet, title, length(title)) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_label_set_typography_v1(heading, PLAINROOT_UI_LABEL_TITLE_LARGE) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(close_button, PLAINROOT_UI_BUTTON_STYLE_TEXT) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_scroll_area_set_keyboard_navigation_v1(scroll_area, 1) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_scroll_area_set_keyboard_navigation_v1(horizontal_scroll, 1) !=
          PLAINROOT_UI_RESULT_OK ||
      !append(sheet, toolbar, error) || !append(toolbar, heading, error) ||
      !append(toolbar, close_button, error) || !append(sheet, scroll_area, error) ||
      !append(scroll_area, horizontal_scroll, error) ||
      !append(horizontal_scroll, content, error) ||
      !append(content, history_header_, error) ||
      !append(content, history_empty_label_, error) ||
      !append(content, history_list_, error) ||
      !append(history_header_, expression_heading, error) ||
      !append(history_header_, result_heading, error)) {
    if (error != nullptr && error->empty())
      set_error(error, _("Unable to assemble the calculator interface."));
    return nullptr;
  }

  for (std::size_t index = 0; index < kHistoryLimit; ++index) {
    auto* row = plainroot_ui_list_item_create_v1(context_, 0.0F);
    auto* expression = plainroot_ui_label_create_v1(
        context_, "", 0, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 1.0F);
    auto* result = plainroot_ui_label_create_v1(
        context_, "", 0, PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
    if (row == nullptr || expression == nullptr || result == nullptr ||
        plainroot_ui_widget_set_text_direction_v1(
            expression, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_text_direction_v1(
            result, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
        !append(row, expression, error) || !append(row, result, error) ||
        !append(history_list_, row, error) ||
        plainroot_ui_widget_set_visible_v1(row, 0) != PLAINROOT_UI_RESULT_OK) {
      if (error != nullptr && error->empty())
        set_error(error, _("Unable to assemble the calculator interface."));
      return nullptr;
    }

    history_rows_[index] = row;
    history_expressions_[index] = expression;
    history_results_[index] = result;
  }

  (void)plainroot_ui_widget_set_visible_v1(history_header_, 0);
  (void)plainroot_ui_widget_set_visible_v1(history_list_, 0);
  return sheet;
}

}  // namespace plainroot::calculator
