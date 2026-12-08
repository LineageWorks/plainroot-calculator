#include "calculator_engine.hpp"
#include "calculator_graph_view.hpp"
#include "calculator_ui.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/render/render.h>
#include <plainroot/render/text.h>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/ui/widgets.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using plainroot::calculator::CalculatorEngine;
using plainroot::calculator::CalculatorGraphView;
using plainroot::calculator::CalculatorUi;

struct AccessibleNode {
  const plainroot_ui_widget* widget = nullptr;
  std::uint32_t role = 0;
  std::string name;
  plainroot_ui_rect_v1 bounds{};
};

bool expect(bool condition, const char* message) {
  if (condition) return true;
  std::fprintf(stderr, "calculator graph view: %s\n", message);
  return false;
}

bool create_context(const char* language, plainroot_ui_context** output) {
  if (language == nullptr || output == nullptr) return false;
  *output = nullptr;

  plainroot_toolkit_font_resolver_options_v1 font_options{};
  font_options.struct_size = sizeof(font_options);
  font_options.language = language;
  auto* fonts = plainroot_toolkit_font_set_create_v1(&font_options);
  if (fonts == nullptr || plainroot_toolkit_font_set_face_count(fonts) == 0) {
    if (fonts != nullptr) plainroot_toolkit_font_set_destroy(fonts);
    return false;
  }

  plainroot_toolkit_font_face_info_v1 face{};
  face.struct_size = sizeof(face);
  const bool have_face = plainroot_toolkit_font_set_face_v1(fonts, 0, &face);
  if (have_face) {
    plainroot_ui_context_options_v1 options{};
    options.struct_size = sizeof(options);
    options.font_data = face.font_data;
    options.font_data_size = face.font_data_size;
    options.font_face_index = face.face_index;
    options.text_direction =
        plainroot_i18n_get_layout_direction_for_tag_v1(language) ==
                PLAINROOT_I18N_LAYOUT_DIRECTION_RTL
            ? PLAINROOT_UI_TEXT_RTL
            : PLAINROOT_UI_TEXT_LTR;
    options.language = language;
    *output = plainroot_ui_context_create_v1(&options);
  }
  plainroot_toolkit_font_set_destroy(fonts);
  return *output != nullptr;
}

void collect_accessible_nodes(const plainroot_ui_widget* widget,
                              std::vector<AccessibleNode>* nodes) {
  if (widget == nullptr || nodes == nullptr) return;

  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  AccessibleNode node{};
  node.widget = widget;
  node.bounds.struct_size = sizeof(node.bounds);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) ==
      PLAINROOT_UI_RESULT_OK) {
    node.role = info.role;
    if (info.name_utf8 != nullptr)
      node.name.assign(info.name_utf8, info.name_length);
    (void)plainroot_ui_widget_bounds_v1(widget, &node.bounds);
  }
  nodes->push_back(std::move(node));

  std::size_t child_count = 0;
  if (plainroot_ui_widget_accessibility_child_count_v1(widget, &child_count) !=
      PLAINROOT_UI_RESULT_OK)
    return;
  for (std::size_t index = 0; index < child_count; ++index) {
    const plainroot_ui_widget* child = nullptr;
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, index, &child) ==
        PLAINROOT_UI_RESULT_OK)
      collect_accessible_nodes(child, nodes);
  }
}

const AccessibleNode* find_named(const std::vector<AccessibleNode>& nodes,
                                 std::string_view name) {
  for (const auto& node : nodes) {
    if (node.name == name) return &node;
  }
  return nullptr;
}

const AccessibleNode* find_named_role(
    const std::vector<AccessibleNode>& nodes, std::string_view name,
    std::uint32_t role) {
  for (const auto& node : nodes) {
    if (node.name == name && node.role == role) return &node;
  }
  return nullptr;
}

bool activate(const AccessibleNode* node) {
  return node != nullptr &&
         plainroot_ui_widget_accessibility_perform_action_v1(
             const_cast<plainroot_ui_widget*>(node->widget),
             PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) ==
             PLAINROOT_UI_RESULT_OK;
}

const AccessibleNode* find_selection(
    const std::vector<AccessibleNode>& nodes) {
  for (const auto& node : nodes) {
    if (node.name.starts_with("Selected point:") ||
        node.name.starts_with("النقطة المحددة:"))
      return &node;
  }
  return nullptr;
}

bool layout_at(plainroot_ui_context* context,
               const std::array<float, 4>& viewport,
               std::vector<AccessibleNode>* nodes) {
  plainroot_ui_rect_v1 bounds{};
  bounds.struct_size = sizeof(bounds);
  bounds.x = viewport[0];
  bounds.y = viewport[1];
  bounds.width = viewport[2];
  bounds.height = viewport[3];
  if (plainroot_ui_context_layout_v1(context, &bounds) !=
          PLAINROOT_UI_RESULT_OK ||
      nodes == nullptr)
    return false;
  nodes->clear();
  const plainroot_ui_widget* root = nullptr;
  if (plainroot_ui_context_get_accessibility_root_v1(context, &root) !=
          PLAINROOT_UI_RESULT_OK ||
      root == nullptr)
    return false;
  collect_accessible_nodes(root, nodes);
  return true;
}

bool within_width(const std::vector<AccessibleNode>& nodes, float width) {
  for (const auto& node : nodes) {
    if (node.bounds.width <= 0.0F && node.bounds.height <= 0.0F) continue;
    if (node.bounds.x < -0.5F ||
        node.bounds.x + node.bounds.width > width + 0.5F)
      return false;
  }
  return true;
}

bool is_arabic_axis_number(std::string_view text) {
  bool has_digit = false;
  for (std::size_t index = 0; index < text.size();) {
    const auto byte = static_cast<unsigned char>(text[index]);
    if (byte == 0xd9 && index + 1 < text.size()) {
      const auto next = static_cast<unsigned char>(text[index + 1]);
      if (next >= 0xa0 && next <= 0xa9) {
        has_digit = true;
        index += 2;
        continue;
      }
      if (next == 0xab) {
        index += 2;
        continue;
      }
    }
    if (byte == 0xd8 && index + 1 < text.size() &&
        static_cast<unsigned char>(text[index + 1]) == 0x9c) {
      index += 2;
      continue;
    }
    if (byte == 0xe2 && index + 2 < text.size() &&
        static_cast<unsigned char>(text[index + 1]) == 0x80 &&
        static_cast<unsigned char>(text[index + 2]) == 0x8e) {
      index += 3;
      continue;
    }
    if (byte < 0x80 &&
        (byte == '-' || byte == '+' || byte == '.' ||
         (byte >= '0' && byte <= '9'))) {
      ++index;
      continue;
    }
    return false;
  }
  return has_digit;
}

bool has_no_missing_glyphs(const plainroot_render_text_layout* layout) {
  if (layout == nullptr) return false;
  for (std::size_t index = 0;
       index < plainroot_render_text_layout_glyph_count(layout); ++index) {
    plainroot_render_text_glyph_v1 glyph{};
    glyph.struct_size = sizeof(glyph);
    if (!plainroot_render_text_layout_glyph_v1(layout, index, &glyph) ||
        glyph.glyph_id == 0)
      return false;
  }
  return true;
}

bool has_rendered_arabic_axis_numbers(
    const plainroot_render_command_list_v2* commands,
    const plainroot_ui_rect_v1& plot) {
  bool found = false;
  for (std::size_t index = 0;
       index < plainroot_render_command_list_v2_count(commands); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (!plainroot_render_command_list_v2_get(commands, index, &command) ||
        command.base.type != PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT ||
        command.layout == nullptr || command.base.y < plot.y ||
        command.base.y >= plot.y + plot.height)
      continue;
    std::uint32_t text_length = 0;
    const char* text = plainroot_render_text_layout_utf8(
        command.layout, &text_length);
    if (text == nullptr ||
        !is_arabic_axis_number(std::string_view(text, text_length)))
      continue;
    found = true;
    if (!has_no_missing_glyphs(command.layout)) return false;
  }
  return found;
}

std::size_t rendered_series_color_count(
    const plainroot_render_command_list_v2* commands) {
  std::vector<std::array<float, 3>> colors;
  for (std::size_t index = 0;
       index < plainroot_render_command_list_v2_count(commands); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (!plainroot_render_command_list_v2_get(commands, index, &command) ||
        command.base.type != PLAINROOT_RENDER_COMMAND_PATH_STROKE ||
        std::abs(command.base.corner_radius - 2.5F) > 0.01F ||
        command.base.spectrum == nullptr || command.base.bar_count < 2)
      continue;
    const double* path = command.base.spectrum;
    if (static_cast<std::uint32_t>(path[0]) !=
            PLAINROOT_RENDER_PATH_MOVE_TO ||
        static_cast<std::uint32_t>(path[7]) !=
            PLAINROOT_RENDER_PATH_LINE_TO)
      continue;
    const std::array<float, 3> color = {command.base.color[0],
                                         command.base.color[1],
                                         command.base.color[2]};
    if (std::find(colors.begin(), colors.end(), color) == colors.end())
      colors.push_back(color);
  }
  return colors.size();
}

std::size_t emit_series_color_count(plainroot_ui_context* context) {
  auto* commands = plainroot_render_command_list_v2_create();
  if (commands == nullptr) return 0;
  if (plainroot_ui_context_emit_v1(context, commands) !=
      PLAINROOT_UI_RESULT_OK) {
    plainroot_render_command_list_v2_destroy(commands);
    return 0;
  }
  const std::size_t count = rendered_series_color_count(commands);
  plainroot_render_command_list_v2_destroy(commands);
  return count;
}

bool chart_text_respects_theme(plainroot_ui_context* context,
                               const std::array<float, 4>& viewport,
                               float font_size) {
  auto commands = std::unique_ptr<plainroot_render_command_list_v2,
      decltype(&plainroot_render_command_list_v2_destroy)>(
      plainroot_render_command_list_v2_create(),
      plainroot_render_command_list_v2_destroy);
  std::vector<AccessibleNode> nodes;
  if (!layout_at(context, viewport, &nodes) || commands == nullptr ||
      plainroot_ui_context_emit_v1(context, commands.get()) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
  const auto* chart = find_named(nodes, "Function plot");
  if (chart == nullptr) return false;

  const auto& bounds = chart->bounds;
  std::vector<std::array<float, 4>> label_ink;
  for (std::size_t index = 0;
       index < plainroot_render_command_list_v2_count(commands.get()); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    if (!plainroot_render_command_list_v2_get(commands.get(), index, &command) ||
        command.base.type != PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT ||
        command.layout == nullptr || command.base.y < bounds.y ||
        command.base.y >= bounds.y + bounds.height)
      continue;
    plainroot_render_text_metrics_v1 metrics{};
    metrics.struct_size = sizeof(metrics);
    if (!plainroot_render_text_layout_metrics_v1(command.layout, &metrics))
      return false;
    const float left = command.base.x + metrics.ink_x;
    const float top = command.base.y + metrics.ink_y;
    if (!expect(std::abs(metrics.font_size - font_size) <= 0.1F,
                "uses the configured font size for the chart axes") ||
        !expect(left >= bounds.x && left + metrics.ink_width <= bounds.x + bounds.width &&
                    top >= bounds.y && top + metrics.ink_height <= bounds.y + bounds.height,
                "keeps axis-label ink inside the chart"))
      return false;
    const float right = left + metrics.ink_width;
    const float bottom = top + metrics.ink_height;
    for (const auto& prior : label_ink) {
      if (!expect(right <= prior[0] || left >= prior[2] ||
                      bottom <= prior[1] || top >= prior[3],
                  "avoids overlapping axis labels"))
        return false;
    }
    label_ink.push_back({left, top, right, bottom});
  }
  const bool has_horizontal_ticks = std::any_of(
      label_ink.begin(), label_ink.end(), [&](const auto& left) {
        return std::any_of(label_ink.begin(), label_ink.end(), [&](const auto& right) {
          return left[2] < right[0] && std::abs(left[1] - right[1]) < 3.0F;
        });
      });
  return expect(label_ink.size() >= 4 && has_horizontal_ticks,
                "keeps multiple labels on both chart axes");
}

bool test_language(const char* language, bool rtl) {
  CalculatorEngine engine;
  std::string error;
  if (!expect(engine.initialize(&error), "initializes CalculatorEngine"))
    return false;

  plainroot_ui_context* context = nullptr;
  if (!expect(create_context(language, &context),
              "creates a UI context with the requested script font"))
    return false;

  const bool passed = [&]() {
    CalculatorGraphView view;
    if (!expect(view.initialize(context, &engine, {}, language,
                                CalculatorEngine::AngleUnit::radians, &error),
                "constructs the graph view"))
      return false;
    auto* scroll = plainroot_ui_vertical_scroll_area_create_v1(
        context, 0.0F, 0.0F, 1.0F);
    if (!expect(scroll != nullptr &&
                    plainroot_ui_widget_add_child_v1(scroll, view.widget()) ==
                        PLAINROOT_UI_RESULT_OK &&
                    plainroot_ui_context_set_root_v1(context, scroll) ==
                        PLAINROOT_UI_RESULT_OK,
                "places the graph view in its consumer scroll viewport"))
      return false;

    struct Viewport {
      float width;
      float height;
    };
    constexpr Viewport viewports[] = {
        {358.0F, 760.0F},
        {736.0F, 940.0F},
        {1334.0F, 680.0F},
    };

    std::vector<AccessibleNode> nodes;
    if (!expect(layout_at(context, {0.0F, 0.0F, 1334.0F, 680.0F}, &nodes),
                "lays out the initial graph controls"))
      return false;
    if (!expect(find_selection(nodes) == nullptr,
                "starts with no graph point selected"))
      return false;
    const auto* add_function = find_named_role(
        nodes, "Add function", PLAINROOT_UI_WIDGET_BUTTON);
    if (!expect(activate(add_function),
                "adds another function through its accessible action") ||
        !expect(layout_at(context, {0.0F, 0.0F, 1334.0F, 680.0F}, &nodes),
                "lays out the second function input"))
      return false;
    const auto* function_two = find_named_role(
        nodes, "Function 2", PLAINROOT_UI_WIDGET_TEXT_FIELD);
    const auto* plot_button = find_named_role(
        nodes, "Plot", PLAINROOT_UI_WIDGET_BUTTON);
    if (!expect(function_two != nullptr && plot_button != nullptr &&
                    plainroot_ui_widget_set_text_v1(
                        const_cast<plainroot_ui_widget*>(function_two->widget),
                        "sin(x)", 6) == PLAINROOT_UI_RESULT_OK &&
                    activate(plot_button),
                "plots two independent functions"))
      return false;
    if (!expect(layout_at(context, {0.0F, 0.0F, 1334.0F, 680.0F}, &nodes) &&
                    emit_series_color_count(context) == 2,
                "renders two separate function series"))
      return false;
    if (!expect(plainroot_ui_widget_set_text_v1(
                    const_cast<plainroot_ui_widget*>(function_two->widget),
                    "sin(", 4) == PLAINROOT_UI_RESULT_OK &&
                    activate(plot_button) &&
                    layout_at(context, {0.0F, 0.0F, 1334.0F, 680.0F}, &nodes) &&
                    emit_series_color_count(context) == 2,
                "keeps the last successful graph after an invalid edit"))
      return false;
    if (!expect(plainroot_ui_widget_set_text_v1(
                    const_cast<plainroot_ui_widget*>(function_two->widget),
                    "sin(x)", 6) == PLAINROOT_UI_RESULT_OK,
                "restores the valid function input for later interactions"))
      return false;

    for (const auto& viewport : viewports) {
      if (!expect(layout_at(context,
                            {0.0F, 0.0F, viewport.width, viewport.height},
                            &nodes),
                  "lays out at a reference width"))
        return false;
      if (!expect(within_width(nodes, viewport.width),
                  "keeps all accessible controls inside the viewport width"))
        return false;

      const auto* chart = find_named(nodes, "Function plot");
      const auto* function_one = find_named_role(
          nodes, "Function 1", PLAINROOT_UI_WIDGET_TEXT_FIELD);
      const auto* remove_function_one = find_named_role(
          nodes, "Remove function 1", PLAINROOT_UI_WIDGET_BUTTON);
      if (chart == nullptr || function_one == nullptr ||
          remove_function_one == nullptr) {
        std::fprintf(stderr,
                     "calculator graph view: missing graph or function controls at width %.0f; accessible nodes:",
                     viewport.width);
        for (const auto& node : nodes)
          if (!node.name.empty()) std::fprintf(stderr, " [%s]", node.name.c_str());
        std::fprintf(stderr, "\n");
      } else if (chart->bounds.width < 250.0F ||
                 chart->bounds.height < 280.0F) {
        std::fprintf(stderr,
                     "calculator graph view: chart bounds at width %.0f are %.1f x %.1f\n",
                     viewport.width, chart->bounds.width,
                     chart->bounds.height);
      }
      if (!expect(chart != nullptr && chart->bounds.width >= 250.0F &&
                      chart->bounds.height >= 280.0F,
                  "keeps the chart useful at phone, tablet, and laptop widths") ||
          !expect(function_one != nullptr &&
                      function_one->bounds.width >= 100.0F,
                  "keeps the function input usable at each reference width") ||
          !expect(function_one != nullptr && remove_function_one != nullptr &&
                      (rtl ? function_one->bounds.x >
                                 remove_function_one->bounds.x
                           : function_one->bounds.x <
                                 remove_function_one->bounds.x),
                  "mirrors function row controls for RTL"))
        return false;
      constexpr std::string_view function_hint =
          "Enter a function of x, such as x^2 or sin(x).";
      plainroot_ui_accessibility_info_v1 field_info{};
      field_info.struct_size = sizeof(field_info);
      if (!expect(find_named_role(nodes, function_hint, PLAINROOT_UI_WIDGET_RICH_TEXT) != nullptr &&
                      plainroot_ui_widget_accessibility_v1(function_one->widget, &field_info) ==
                          PLAINROOT_UI_RESULT_OK && field_info.description_utf8 != nullptr &&
                      std::string_view(field_info.description_utf8) == function_hint,
                  "exposes the wrapped function hint as the input description"))
        return false;
    }

    const auto* chart = find_named(nodes, "Function plot");
    if (chart == nullptr)
      return expect(false, "exposes the graph for keyboard inspection");
    if (!expect(plainroot_ui_widget_accessibility_perform_action_v1(
                    const_cast<plainroot_ui_widget*>(chart->widget),
                    PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
                    PLAINROOT_UI_RESULT_OK,
                "focuses the graph through its accessibility action"))
      return false;

    plainroot_ui_event_v1 event{};
    event.struct_size = sizeof(event);
    event.type = PLAINROOT_UI_EVENT_KEY_DOWN;
    event.key = PLAINROOT_UI_KEY_RIGHT;
    std::uint8_t handled = 0;
    if (!expect(plainroot_ui_context_handle_event_v2(context, &event,
                                                     &handled) ==
                        PLAINROOT_UI_RESULT_OK &&
                    handled != 0,
                "uses the right arrow to begin graph sample inspection"))
      return false;
    handled = 0;
    if (!expect(plainroot_ui_context_handle_event_v2(context, &event,
                                                     &handled) ==
                        PLAINROOT_UI_RESULT_OK &&
                    handled != 0,
                "uses the right arrow to inspect the next graph sample"))
      return false;

    if (!layout_at(context, {0.0F, 0.0F, 358.0F, 760.0F}, &nodes))
      return expect(false, "relayouts after keyboard graph inspection");
    const auto* selection_after = find_selection(nodes);
    if (!expect(selection_after != nullptr,
                "updates the accessible sample summary after arrow input"))
      return false;
    const std::string keyboard_selection_text = selection_after->name;

    auto* commands = plainroot_render_command_list_v2_create();
    if (!expect(commands != nullptr &&
                    plainroot_ui_context_emit_v1(context, commands) ==
                        PLAINROOT_UI_RESULT_OK,
                "emits graph geometry before pointer inspection")) {
      if (commands != nullptr)
        plainroot_render_command_list_v2_destroy(commands);
      return false;
    }
    plainroot_graph_point_v1 pointer_target{};
    bool found_curve_segment = false;
    const auto command_count =
        plainroot_render_command_list_v2_count(commands);
    const auto series_count = rendered_series_color_count(commands);
    for (std::size_t index = 0; index < command_count; ++index) {
      plainroot_render_command_v2 command{};
      command.struct_size = sizeof(command);
      if (!plainroot_render_command_list_v2_get(commands, index, &command) ||
          command.base.type != PLAINROOT_RENDER_COMMAND_PATH_STROKE ||
          std::abs(command.base.corner_radius - 2.5F) > 0.01F ||
          command.base.spectrum == nullptr || command.base.bar_count < 2)
        continue;
      const double* path = command.base.spectrum;
      if (static_cast<std::uint32_t>(path[0]) !=
              PLAINROOT_RENDER_PATH_MOVE_TO ||
          static_cast<std::uint32_t>(path[7]) !=
              PLAINROOT_RENDER_PATH_LINE_TO)
        continue;
      pointer_target.x = command.base.x + (path[1] + path[8]) * 0.5;
      pointer_target.y = command.base.y + (path[2] + path[9]) * 0.5;
      found_curve_segment = true;
      break;
    }
    const auto* current_plot = find_named(nodes, "Function plot");
    if (std::string_view(language) == "ar-EG" &&
        !expect(current_plot != nullptr &&
                    has_rendered_arabic_axis_numbers(commands, current_plot->bounds),
                "renders Arabic-Indic axis labels with a supporting font")) {
      plainroot_render_command_list_v2_destroy(commands);
      return false;
    }
    plainroot_render_command_list_v2_destroy(commands);
    if (!expect(found_curve_segment,
                "finds a rendered function segment for pointer hit testing"))
      return false;
    if (!expect(series_count >= 2 &&
                    emit_series_color_count(context) == series_count,
                "renders each plotted function as a separate series"))
      return false;

    for (const auto event_type : {PLAINROOT_UI_EVENT_POINTER_DOWN,
                                  PLAINROOT_UI_EVENT_POINTER_UP}) {
      plainroot_ui_event_v1 pointer_event{};
      pointer_event.struct_size = sizeof(pointer_event);
      pointer_event.type = event_type;
      pointer_event.x = static_cast<float>(pointer_target.x);
      pointer_event.y = static_cast<float>(pointer_target.y);
      handled = 0;
      if (!expect(plainroot_ui_context_handle_event_v2(
                      context, &pointer_event, &handled) ==
                          PLAINROOT_UI_RESULT_OK &&
                      handled != 0,
                  "dispatches pointer input to the graph view"))
        return false;
    }

    if (!layout_at(context, {0.0F, 0.0F, 358.0F, 760.0F}, &nodes))
      return expect(false, "relayouts after pointer graph inspection");
    const auto* pointer_selection = find_selection(nodes);
    if (!expect(pointer_selection != nullptr &&
                    pointer_selection->name != keyboard_selection_text,
                "updates the accessible sample summary after pointer selection"))
      return false;

    plainroot_ui_theme_v1 large_text{};
    large_text.struct_size = sizeof(large_text);
    if (!chart_text_respects_theme(context, {0.0F, 0.0F, 358.0F, 760.0F}, 12.0F) ||
        plainroot_ui_theme_default_v1(PLAINROOT_UI_THEME_DARK, &large_text) !=
            PLAINROOT_UI_RESULT_OK)
      return false;
    large_text.font_size = 24.0F;
    large_text.focus_width = 4.0F;
    if (plainroot_ui_context_set_theme_v1(context, &large_text) != PLAINROOT_UI_RESULT_OK ||
        !chart_text_respects_theme(context, {0.0F, 0.0F, 358.0F, 760.0F}, 18.0F) ||
        !chart_text_respects_theme(context, {0.0F, 0.0F, 736.0F, 940.0F}, 21.0F))
      return false;
    large_text.font_size = 32.0F;
    if (plainroot_ui_context_set_theme_v1(context, &large_text) != PLAINROOT_UI_RESULT_OK ||
        !chart_text_respects_theme(context, {0.0F, 0.0F, 358.0F, 760.0F}, 24.0F) ||
        !chart_text_respects_theme(context, {0.0F, 0.0F, 1334.0F, 680.0F}, 28.0F))
      return false;
    large_text.font_size = 16.0F;
    large_text.focus_width = 2.0F;
    if (plainroot_ui_context_set_theme_v1(context, &large_text) != PLAINROOT_UI_RESULT_OK ||
        !layout_at(context, {0.0F, 0.0F, 358.0F, 760.0F}, &nodes))
      return false;

    for (unsigned function = 3; function <= 6; ++function) {
      const auto* add_more = find_named_role(
          nodes, "Add function", PLAINROOT_UI_WIDGET_BUTTON);
      if (!expect(activate(add_more), "adds a function up to the six-series limit") ||
          !expect(layout_at(context, {0.0F, 0.0F, 1334.0F, 680.0F}, &nodes),
                  "lays out the added function row"))
        return false;
    }
    if (!expect(find_named_role(nodes, "Function 6",
                                PLAINROOT_UI_WIDGET_TEXT_FIELD) != nullptr,
                "exposes the sixth function input"))
      return false;
    const auto* add_at_limit = find_named_role(
        nodes, "Add function", PLAINROOT_UI_WIDGET_BUTTON);
    if (!expect(activate(add_at_limit),
                "handles the add action at the six-function limit") ||
        !expect(layout_at(context, {0.0F, 0.0F, 1334.0F, 680.0F}, &nodes),
                "relayouts after the rejected seventh function"))
      return false;
    if (!expect(find_named_role(nodes, "Function 7",
                                PLAINROOT_UI_WIDGET_TEXT_FIELD) == nullptr,
                "does not add a seventh function"))
      return false;

    const auto* remove_two = find_named_role(
        nodes, "Remove function 2", PLAINROOT_UI_WIDGET_BUTTON);
    if (!expect(activate(remove_two), "removes a function from the series") ||
        !expect(layout_at(context, {0.0F, 0.0F, 1334.0F, 680.0F}, &nodes),
                "lays out the remaining series"))
      return false;
    const auto* add_after_remove = find_named_role(
        nodes, "Add function", PLAINROOT_UI_WIDGET_BUTTON);
    if (!expect(activate(add_after_remove),
                "adds a function after removing a middle series") ||
        !expect(layout_at(context, {0.0F, 0.0F, 1334.0F, 680.0F}, &nodes),
                "lays out the replacement series"))
      return false;
    const auto* function_three = find_named_role(
        nodes, "Function 3", PLAINROOT_UI_WIDGET_TEXT_FIELD);
    const auto* function_seven = find_named_role(
        nodes, "Function 7", PLAINROOT_UI_WIDGET_TEXT_FIELD);
    if (!expect(function_three != nullptr && function_seven != nullptr &&
                    function_three->bounds.y < function_seven->bounds.y,
                "keeps appended function labels in insertion order"))
      return false;

    const auto* plot = find_named_role(nodes, "Plot", PLAINROOT_UI_WIDGET_BUTTON);
    const auto* reset = find_named_role(nodes, "Reset graph view", PLAINROOT_UI_WIDGET_BUTTON);
    constexpr std::string_view translated_plot = "Zeichnen";
    constexpr std::string_view translated_reset = "Zurücksetzen";
    if (!expect(plot != nullptr && reset != nullptr &&
                    plainroot_ui_widget_set_text_v1(const_cast<plainroot_ui_widget*>(plot->widget),
                        translated_plot.data(), translated_plot.size()) == PLAINROOT_UI_RESULT_OK &&
                    plainroot_ui_widget_set_text_v1(const_cast<plainroot_ui_widget*>(reset->widget),
                        translated_reset.data(), translated_reset.size()) == PLAINROOT_UI_RESULT_OK &&
                    layout_at(context, {0.0F, 0.0F, 328.0F, 760.0F}, &nodes),
                "lays out longer translated graph actions in a narrow viewport"))
      return false;
    reset = find_named_role(nodes, "Reset graph view", PLAINROOT_UI_WIDGET_BUTTON);
    return expect(reset != nullptr && reset->bounds.width > 0.0F &&
                      reset->bounds.x + reset->bounds.width <= 328.0F,
                  "keeps the translated reset button within the viewport");
  }();

  plainroot_ui_context_destroy(context);
  return passed;
}

bool test_graph_shortcut_routing() {
  CalculatorEngine engine;
  CalculatorUi ui;
  std::string error;
  if (!expect(engine.initialize(&error) && ui.initialize({}, "en", &engine, &error),
              "constructs the calculator for shortcut routing"))
    return false;

  constexpr std::array<float, 4> viewport{0, 0, 768, 1024};
  std::vector<AccessibleNode> nodes;
  const auto focus = [](const AccessibleNode* node) {
    return node != nullptr && plainroot_ui_widget_accessibility_perform_action_v1(
        const_cast<plainroot_ui_widget*>(node->widget),
        PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK;
  };
  if (!expect(layout_at(ui.context(), viewport, &nodes) &&
                  focus(find_named(nodes, "Calculator workspace")),
              "focuses the calculator workspace selector"))
    return false;

  const auto key_down = [&ui](plainroot_ui_key_v1 key) {
    plainroot_ui_event_v1 event{};
    event.struct_size = sizeof(event);
    event.type = PLAINROOT_UI_EVENT_KEY_DOWN;
    event.key = key;
    (void)plainroot_ui_context_handle_event_v1(ui.context(), &event);
  };
  key_down(PLAINROOT_UI_KEY_ENTER);
  key_down(PLAINROOT_UI_KEY_DOWN);
  key_down(PLAINROOT_UI_KEY_DOWN);
  key_down(PLAINROOT_UI_KEY_ENTER);
  if (!expect(layout_at(ui.context(), viewport, &nodes) &&
                  focus(find_named(nodes, "Function plot")),
              "focuses the graph after selecting its workspace"))
    return false;

  CalculatorUi::keyboard_shortcut(&ui, nullptr, nullptr, "insert-43-1");
  if (!expect(layout_at(ui.context(), viewport, &nodes) &&
                  find_named(nodes, "Graph zoomed in.") != nullptr,
              "routes the captured plus key to the focused graph"))
    return false;

  const auto* field = find_named_role(nodes, "Function 1", PLAINROOT_UI_WIDGET_TEXT_FIELD);
  if (!expect(focus(field), "focuses the function expression")) return false;
  auto* widget = const_cast<plainroot_ui_widget*>(field->widget);
  if (plainroot_ui_widget_set_text_v1(widget, "2", 1) != PLAINROOT_UI_RESULT_OK)
    return false;
  key_down(PLAINROOT_UI_KEY_END);
  CalculatorUi::keyboard_shortcut(&ui, nullptr, nullptr, "insert-43-1");
  const char* text = nullptr;
  std::uint32_t length = 0;
  return expect(plainroot_ui_text_field_get_text_v1(widget, &text, &length) ==
                    PLAINROOT_UI_RESULT_OK && std::string_view(text, length) == "2+",
                "keeps the captured plus key as text in the function expression");
}

bool test_german_layout() {
  CalculatorEngine engine;
  std::string error;
  plainroot_ui_context* raw_context = nullptr;
  if (!engine.initialize(&error) || !create_context("de-DE", &raw_context))
    return expect(false, "creates the German graph context");
  const std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)>
      context(raw_context, plainroot_ui_context_destroy);
  plainroot_ui_theme_v1 theme{};
  theme.struct_size = sizeof(theme);
  if (plainroot_ui_theme_default_v1(PLAINROOT_UI_THEME_DARK, &theme) !=
      PLAINROOT_UI_RESULT_OK)
    return false;

  theme.font_size = 24.0F;
  CalculatorGraphView view;
  if (!expect(plainroot_ui_context_set_theme_v1(context.get(), &theme) ==
                  PLAINROOT_UI_RESULT_OK &&
                  view.initialize(context.get(), &engine, {}, "de-DE",
                                  CalculatorEngine::AngleUnit::radians, &error),
              "constructs the graph with enlarged German text"))
    return false;
  auto* scroll = plainroot_ui_vertical_scroll_area_create_v1(context.get(), 0, 0, 1);
  if (!expect(scroll != nullptr &&
                  plainroot_ui_widget_add_child_v1(scroll, view.widget()) ==
                      PLAINROOT_UI_RESULT_OK &&
                  plainroot_ui_context_set_root_v1(context.get(), scroll) ==
                  PLAINROOT_UI_RESULT_OK,
              "places the graph in a scroll viewport"))
    return false;

  std::vector<AccessibleNode> nodes;
  for (const float width : {358.0F, 736.0F, 1334.0F}) {
    if (!layout_at(context.get(), {0, 0, width, 940}, &nodes) ||
        !within_width(nodes, width)) {
      std::fprintf(stderr, "calculator graph view: German layout failed at %.0f units\n",
                   width);
      return false;
    }
    const auto* input = find_named_role(
        nodes, "Funktion 1", PLAINROOT_UI_WIDGET_TEXT_FIELD);
    const auto* add = find_named_role(
        nodes, "Funktion hinzufügen", PLAINROOT_UI_WIDGET_BUTTON);
    if (input == nullptr || input->bounds.width < 100.0F || add == nullptr ||
        add->bounds.width < 112.0F) {
      std::fprintf(stderr, "calculator graph view: German controls at %.0f units, "
                           "field %.1f and Add function %.1f\n", width,
                   input == nullptr ? 0.0 : input->bounds.width,
                   add == nullptr ? 0.0 : add->bounds.width);
      return false;
    }
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 3 && std::string_view(argv[1]) == "--german-layout") {
    const plainroot_i18n_options_v1 options{
        sizeof(options), "de_DE.UTF-8", "de-DE"};
    const auto result = plainroot_i18n_initialize_v1(&options, nullptr, 0);
    if (result == PLAINROOT_I18N_RESULT_UNSUPPORTED_LOCALE) return 77;
    if (!expect(result == PLAINROOT_I18N_RESULT_OK &&
                    plainroot_i18n_bind_domain_v1("plainroot-calculator", argv[2],
                                                nullptr, 0) == PLAINROOT_I18N_RESULT_OK,
                "loads the German Calculator catalog"))
      return 1;
    return test_german_layout() ? 0 : 1;
  }
  if (!expect(plainroot_i18n_get_layout_direction_for_tag_v1("ar") ==
                  PLAINROOT_I18N_LAYOUT_DIRECTION_RTL,
              "recognizes Arabic as RTL") ||
      !test_language("en", false) || !test_language("ar-EG", true) ||
      !test_graph_shortcut_routing())
    return 1;
  return 0;
}
