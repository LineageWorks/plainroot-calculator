#include "calculator_graph_view.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/render/canvas.hpp>
#include <plainroot/ui/content.h>
#include <plainroot/ui/theme.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <numbers>
#include <span>
#include <string_view>

namespace plainroot::calculator {
namespace {

#define _(message) plainroot_i18n_gettext_v1("plainroot-calculator", message)

using plainroot::graph::Layer;
using plainroot::graph::Scale;
using plainroot::graph::ScaleType;
using plainroot::render::Canvas2D;
using plainroot::render::Color;
using plainroot::render::Point;
using plainroot::render::Rect;

constexpr std::size_t kMaximumCachedText = 64;
constexpr double kAxisLabelGap = 8.0;
constexpr std::size_t kMaximumFunctions = 6;
constexpr std::uint64_t kDatumIndexMask = 0xffffffffULL;
constexpr std::array<std::uint32_t, kMaximumFunctions> kSeriesColorRoles = {
    PLAINROOT_UI_COLOR_PRIMARY_V3,
    PLAINROOT_UI_COLOR_SECONDARY_V3,
    PLAINROOT_UI_COLOR_TERTIARY_V3,
    PLAINROOT_UI_COLOR_INFO_V5,
    PLAINROOT_UI_COLOR_SUCCESS_V5,
    PLAINROOT_UI_COLOR_WARNING_V5};

std::uint64_t datum_id(std::uint64_t series_id, std::size_t index) {
  return ((series_id & kDatumIndexMask) << 32U) |
         ((static_cast<std::uint64_t>(index) + 1U) & kDatumIndexMask);
}

std::uint64_t datum_series_id(std::uint64_t value) {
  return value >> 32U;
}

std::uint32_t length(const char* text) {
  return static_cast<std::uint32_t>(std::string_view(text).size());
}

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child) {
  return parent != nullptr && child != nullptr &&
         plainroot_ui_widget_add_child_v1(parent, child) ==
             PLAINROOT_UI_RESULT_OK;
}

Color theme_color(const plainroot_ui_theme_v1* theme, std::uint32_t role,
                  Color fallback, float alpha = 1.0F) {
  if (theme == nullptr) return {fallback.red, fallback.green, fallback.blue, alpha};
  return {theme->colors[role][0], theme->colors[role][1],
          theme->colors[role][2], theme->colors[role][3] * alpha};
}

Color series_color(plainroot_ui_context* context, std::size_t color_index) {
  constexpr std::array<Color, kMaximumFunctions> fallbacks = {{
      {0.28F, 0.49F, 0.95F, 1.0F},
      {0.20F, 0.62F, 0.52F, 1.0F},
      {0.69F, 0.36F, 0.81F, 1.0F},
      {0.18F, 0.68F, 0.80F, 1.0F},
      {0.85F, 0.56F, 0.18F, 1.0F},
      {0.87F, 0.35F, 0.38F, 1.0F},
  }};
  const std::size_t index = color_index % kMaximumFunctions;
  if (context != nullptr) {
    float rgba[4]{};
    // The context API reads semantic V3/V5 roles without interpreting the
    // renderer's legacy V1 theme projection as a larger color table.
    if (plainroot_ui_context_theme_color_v5(
            context, kSeriesColorRoles[index], rgba) ==
        PLAINROOT_UI_RESULT_OK)
      return {rgba[0], rgba[1], rgba[2], rgba[3]};
  }
  return fallbacks[index];
}

std::string copied_text(const plainroot_ui_widget* field) {
  if (field == nullptr) return {};
  const char* text = nullptr;
  std::uint32_t text_length = 0;
  if (plainroot_ui_text_field_get_text_v1(field, &text, &text_length) !=
          PLAINROOT_UI_RESULT_OK ||
      text == nullptr)
    return {};
  return std::string(text, text_length);
}

std::size_t graph_sample_count(
    std::string_view expression, double x_min, double x_max,
    CalculatorEngine::AngleUnit angle_unit) {
  constexpr std::size_t minimum_samples = 257;
  // Tangent-like functions change sharply near poles; a denser angular grid
  // also keeps oscillating curves smooth when the x range is wide.
  constexpr long double samples_per_radian = 3.0L;
  constexpr std::array<std::string_view, 6> trig_functions = {
      "sin", "cos", "tan", "cot", "sec", "csc"};
  const bool contains_trigonometry = std::any_of(
      trig_functions.begin(), trig_functions.end(),
      [expression](std::string_view name) {
        return expression.find(name) != std::string_view::npos;
      });
  if (!contains_trigonometry) return minimum_samples;

  long double span = static_cast<long double>(x_max) - x_min;
  if (angle_unit == CalculatorEngine::AngleUnit::degrees)
    span *= std::numbers::pi_v<long double> / 180.0L;
  const long double requested =
      std::ceil(span * samples_per_radian) + 1.0L;
  if (!std::isfinite(requested) ||
      requested >= CalculatorEngine::kMaximumFunctionSamples)
    return CalculatorEngine::kMaximumFunctionSamples;
  return std::max(minimum_samples, static_cast<std::size_t>(requested));
}

plainroot_ui_widget* make_button(plainroot_ui_context* context,
                                const char* face, const char* name,
                                std::uint32_t style,
                                plainroot_ui_button_activated_fn callback,
                                void* user_data, float minimum_width) {
  auto* button = plainroot_ui_button_create_v1(
      context, face, length(face), 0.0F, callback, user_data);
  if (button == nullptr ||
      plainroot_ui_button_set_style_v1(button, style) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_minimum_size_v1(
          button, minimum_width, 48.0F) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(
          button, name, length(name)) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          button, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return button;
}

void mark_discontinuities(
    std::vector<CalculatorEngine::FunctionSample>* values) {
  if (values == nullptr || values->size() < 3) return;
  std::vector<double> magnitudes;
  magnitudes.reserve(values->size());
  for (const auto& sample : *values) {
    if (sample.valid) magnitudes.push_back(std::abs(sample.y));
  }
  if (magnitudes.size() < 3) return;

  const auto middle = magnitudes.begin() +
                      static_cast<std::ptrdiff_t>(magnitudes.size() / 2);
  std::nth_element(magnitudes.begin(), middle, magnitudes.end());
  const double baseline = std::max(1.0e-12, *middle);
  std::vector<std::uint8_t> invalid(values->size(), 0);

  for (std::size_t index = 1; index + 1 < values->size(); ++index) {
    const auto& previous = (*values)[index - 1];
    const auto& current = (*values)[index];
    const auto& next = (*values)[index + 1];
    if (!previous.valid || !current.valid || !next.valid) continue;

    const double magnitude = std::abs(current.y);
    const double neighbor_max =
        std::max(std::abs(previous.y), std::abs(next.y));
    if (magnitude > baseline * 32.0 &&
        magnitude > std::max(baseline, neighbor_max) * 8.0)
      invalid[index] = 1;
  }

  for (std::size_t index = 0; index + 1 < values->size(); ++index) {
    const auto& first = (*values)[index];
    const auto& second = (*values)[index + 1];
    if (!first.valid || !second.valid ||
        std::signbit(first.y) == std::signbit(second.y))
      continue;
    if (std::min(std::abs(first.y), std::abs(second.y)) > baseline * 2.0 &&
        std::abs(first.y) + std::abs(second.y) > baseline * 8.0) {
      invalid[index] = 1;
      invalid[index + 1] = 1;
    }
  }

  for (std::size_t index = 0; index < values->size(); ++index) {
    if (invalid[index] != 0) (*values)[index].valid = false;
  }
}

bool has_internal_gap(
    const std::vector<plainroot_graph_sample_v1>& samples, double x_min,
    double x_max) {
  bool have_valid_before_gap = false;
  bool gap_after_valid = false;
  for (const auto& sample : samples) {
    if (sample.x < x_min || sample.x > x_max) continue;
    if (sample.valid == 0) {
      if (have_valid_before_gap) gap_after_valid = true;
    } else if (gap_after_valid) {
      return true;
    } else {
      have_valid_before_gap = true;
    }
  }
  return false;
}

bool fit_y_to_visible_samples(
    std::span<const std::vector<plainroot_graph_sample_v1>* const> series,
    double x_min, double x_max, const std::vector<double>* fallback_values,
    Scale* output) {
  if (output == nullptr) return false;
  std::vector<double> visible_values;
  bool has_gap = false;
  for (const auto* samples : series) {
    if (samples == nullptr) continue;
    visible_values.reserve(visible_values.size() + samples->size());
    for (const auto& sample : *samples) {
      if (sample.valid != 0 && sample.x >= x_min && sample.x <= x_max)
        visible_values.push_back(sample.y);
    }
    has_gap = has_gap || has_internal_gap(*samples, x_min, x_max);
  }
  if (visible_values.empty() && fallback_values != nullptr)
    visible_values = *fallback_values;
  if (visible_values.empty()) return false;

  Scale fitted{ScaleType::linear, -1.0, 1.0, 1.0, 0.0};
  if (fitted.fit_values(visible_values, has_gap ? 0.0 : 0.12, false) !=
      PLAINROOT_GRAPH_RESULT_OK)
    return false;
  *output = fitted;
  return true;
}

}  // namespace

CalculatorGraphView::~CalculatorGraphView() {
  for (auto& cached : text_cache_) {
    if (cached.layout != nullptr)
      plainroot_render_text_layout_destroy(cached.layout);
  }
  text_cache_.clear();
  if (text_context_ != nullptr)
    plainroot_render_text_context_destroy(text_context_);
}

void CalculatorGraphView::set_angle_unit(
    CalculatorEngine::AngleUnit angle_unit) {
  if (angle_unit_ == angle_unit) return;
  angle_unit_ = angle_unit;
  if (!samples_.empty()) (void)plot();
}

bool CalculatorGraphView::initialize(
    plainroot_ui_context* context, CalculatorEngine* engine,
    const std::string& font_path, const char* language_tag,
    CalculatorEngine::AngleUnit angle_unit, std::string* error) {
  context_ = context;
  engine_ = engine;
  angle_unit_ = angle_unit;
  if (language_tag != nullptr && language_tag[0] != '\0')
    language_tag_ = language_tag;

  plainroot_toolkit_font_resolver_options_v1 font_options{};
  font_options.struct_size = sizeof(font_options);
  font_options.language = language_tag_.c_str();
  font_options.font_file_utf8 = font_path.empty() ? nullptr : font_path.c_str();
  const std::unique_ptr<plainroot_toolkit_font_set,
                        decltype(&plainroot_toolkit_font_set_destroy)> fonts{
      plainroot_toolkit_font_set_create_v1(&font_options),
      plainroot_toolkit_font_set_destroy};
  if (fonts == nullptr || plainroot_toolkit_font_set_face_count(fonts.get()) == 0) {
    if (error != nullptr)
      *error = _("Unable to resolve fonts for the graph view.");
    return false;
  }

  std::vector<plainroot_render_text_font_source_v1> sources;
  const auto count = plainroot_toolkit_font_set_face_count(fonts.get());
  sources.reserve(count);
  for (std::size_t index = 0; index < count; ++index) {
    plainroot_toolkit_font_face_info_v1 face{};
    face.struct_size = sizeof(face);
    if (plainroot_toolkit_font_set_face_v1(fonts.get(), index, &face))
      sources.push_back({sizeof(plainroot_render_text_font_source_v1),
                         face.font_data, face.font_data_size, face.face_index,
                         nullptr, 0});
  }
  plainroot_render_text_context_options_v3 text_options{
      sizeof(text_options), sources.data(), sources.size()};
  text_context_ = plainroot_render_text_context_create_v3(&text_options);
  if (text_context_ == nullptr) {
    if (error != nullptr)
      *error = _("Unable to prepare graph labels.");
    return false;
  }

  if (!build(error)) return false;
  (void)plot();
  return true;
}

void CalculatorGraphView::plot_activated(void* user_data,
                                         plainroot_ui_widget*) {
  auto* self = static_cast<CalculatorGraphView*>(user_data);
  if (self != nullptr) (void)self->plot();
}

void CalculatorGraphView::add_function_activated(void* user_data,
                                                 plainroot_ui_widget*) {
  auto* self = static_cast<CalculatorGraphView*>(user_data);
  if (self == nullptr) return;
  std::string error;
  if (!self->append_function({}, &error))
    self->set_status(error.empty() ? _("Unable to add a function.")
                                   : error.c_str());
  else
    self->set_status(_("Function added. Enter it and choose Plot."));
}

void CalculatorGraphView::remove_function_activated(void* user_data,
                                                    plainroot_ui_widget*) {
  auto* series = static_cast<FunctionSeries*>(user_data);
  if (series != nullptr && series->owner != nullptr)
    series->owner->remove_function(series->id);
}

void CalculatorGraphView::zoom_in_activated(void* user_data,
                                            plainroot_ui_widget*) {
  auto* self = static_cast<CalculatorGraphView*>(user_data);
  if (self == nullptr) return;
  self->zoom(1.25);
  self->set_status(_("Graph zoomed in."));
}

void CalculatorGraphView::zoom_out_activated(void* user_data,
                                             plainroot_ui_widget*) {
  auto* self = static_cast<CalculatorGraphView*>(user_data);
  if (self == nullptr) return;
  self->zoom(0.8);
  self->set_status(_("Graph zoomed out."));
}

void CalculatorGraphView::reset_activated(void* user_data,
                                          plainroot_ui_widget*) {
  auto* self = static_cast<CalculatorGraphView*>(user_data);
  if (self == nullptr || self->samples_.empty()) return;
  self->x_scale_.domain_min = self->reset_x_min_;
  self->x_scale_.domain_max = self->reset_x_max_;
  self->y_scale_.domain_min = self->reset_y_min_;
  self->y_scale_.domain_max = self->reset_y_max_;
  self->auto_fit_y_ = true;
  (void)self->refresh_samples_for_x_view(true);
  self->set_status(_("Graph view reset."));
}

bool CalculatorGraphView::append(plainroot_ui_widget* parent,
                                plainroot_ui_widget* child,
                                std::string* error) {
  if (add_child(parent, child)) return true;
  if (error != nullptr && error->empty())
    *error = _("Unable to assemble the graph view.");
  return false;
}

bool CalculatorGraphView::build(std::string* error) {
  root_ = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  auto* controls = plainroot_ui_adaptive_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL,
      600.0F, 12.0F, 0.0F);
  auto* graph_actions = plainroot_ui_wrap_create_v1(context_, 8.0F, 8.0F, 0.0F);
  function_list_ = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 8.0F, 1.0F);
  auto* function_list_header =
      plainroot_ui_wrap_create_v1(context_, 8.0F, 8.0F, 0.0F);
  const char* functions_label = _("Functions");
  auto* functions_heading = plainroot_ui_label_create_v1(
      context_, functions_label, length(functions_label),
      PLAINROOT_UI_COLOR_TEXT_PRIMARY, 1.0F);
  const char* add_function_label = _("Add function");
  auto* add_function_button = make_button(
      context_, add_function_label, add_function_label,
      PLAINROOT_UI_BUTTON_STYLE_OUTLINED, add_function_activated, this, 112.0F);
  const char* plot_label = _("Plot");
  const char* zoom_in_name = _("Zoom in");
  const char* zoom_out_name = _("Zoom out");
  const char* reset_name = _("Reset graph view");
  auto* plot_button = make_button(
      context_, plot_label, plot_label, PLAINROOT_UI_BUTTON_STYLE_FILLED,
      plot_activated, this, 72.0F);
  auto* zoom_in_button = make_button(
      context_, "+", zoom_in_name, PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL,
      zoom_in_activated, this, 48.0F);
  auto* zoom_out_button = make_button(
      context_, "−", zoom_out_name, PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL,
      zoom_out_activated, this, 48.0F);
  const char* reset_label = _("Reset");
  auto* reset_button = make_button(
      context_, reset_label, reset_name, PLAINROOT_UI_BUTTON_STYLE_TEXT,
      reset_activated, this, 72.0F);

  chart_ = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 1.0F);
  selection_label_ = plainroot_ui_rich_text_create_v1(context_, 0.0F, 0.0F);
  status_label_ = plainroot_ui_label_create_v1(
      context_, _("Enter a function and choose Plot."),
      length(_("Enter a function and choose Plot.")),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);

  const char* chart_name = _("Function plot");
  const char* chart_description = _(
      "A graph of y as a function of x. Use left and right arrows to inspect "
      "samples, Shift with the arrow keys to pan, plus or minus to zoom both "
      "axes, Alt with plus or minus to zoom x, and Alt+Shift with plus or "
      "minus to zoom y.");
  if (root_ == nullptr || controls == nullptr ||
      graph_actions == nullptr || function_list_ == nullptr ||
      function_list_header == nullptr || functions_heading == nullptr ||
      add_function_button == nullptr || plot_button == nullptr ||
      zoom_in_button == nullptr || zoom_out_button == nullptr ||
      reset_button == nullptr || chart_ == nullptr ||
      selection_label_ == nullptr || status_label_ == nullptr ||
      plainroot_ui_adaptive_box_set_fit_v1(controls, 1) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          root_, plainroot_i18n_get_layout_direction_for_tag_v1(
                     language_tag_.c_str()) ==
                         PLAINROOT_I18N_LAYOUT_DIRECTION_RTL
                     ? PLAINROOT_UI_TEXT_RTL
                     : PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(
          chart_, chart_name, length(chart_name)) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_description_v1(
          chart_, chart_description, length(chart_description)) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessibility_role_v1(
          chart_, PLAINROOT_UI_WIDGET_CHART) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_minimum_size_v1(chart_, 0.0F, 520.0F) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_render_callback_v1(
          chart_, draw_graph, this) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_input_callbacks_v1(
          chart_, handle_graph_input, nullptr, handle_graph_scroll, this) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_pointer_callbacks_v1(
          chart_, handle_contextual_graph_scroll, handle_graph_middle, this) !=
          PLAINROOT_UI_RESULT_OK ||
      !append(root_, controls, error) ||
      !append(controls, function_list_, error) ||
      !append(function_list_, function_list_header, error) ||
      !append(function_list_header, functions_heading, error) ||
      !append(function_list_header, add_function_button, error) ||
      !append(controls, graph_actions, error) ||
      !append(graph_actions, plot_button, error) ||
      !append(graph_actions, zoom_in_button, error) ||
      !append(graph_actions, zoom_out_button, error) ||
      !append(graph_actions, reset_button, error) ||
      !append(root_, chart_, error) ||
      !append(root_, selection_label_, error) ||
      !append(root_, status_label_, error)) {
    if (error != nullptr && error->empty())
      *error = _("Unable to assemble the graph view.");
    return false;
  }

  if (!append_function("x^2", error)) return false;

  return true;
}

bool CalculatorGraphView::append_function(std::string_view initial,
                                          std::string* error) {
  if (function_list_ == nullptr || function_series_.size() >= kMaximumFunctions) {
    if (error != nullptr)
      *error = _("A graph can show up to six functions.");
    return false;
  }

  std::array<bool, kMaximumFunctions> used_colors{};
  for (const auto& existing : function_series_) {
    if (existing != nullptr && existing->color_index < used_colors.size())
      used_colors[existing->color_index] = true;
  }
  const auto available_color =
      std::find(used_colors.begin(), used_colors.end(), false);
  if (available_color == used_colors.end()) {
    if (error != nullptr)
      *error = _("A graph can show up to six functions.");
    return false;
  }
  const auto color_index = static_cast<std::uint32_t>(
      std::distance(used_colors.begin(), available_color));
  const std::uint64_t id = static_cast<std::uint64_t>(color_index) + 1U;
  const unsigned ordinal = next_function_ordinal_;
  std::array<char, 64> label_buffer{};
  std::snprintf(label_buffer.data(), label_buffer.size(), _("Function %u"),
                ordinal);
  const std::string label = label_buffer.data();
  std::array<char, 64> remove_name_buffer{};
  std::snprintf(remove_name_buffer.data(), remove_name_buffer.size(),
                _("Remove function %u"), ordinal);
  const std::string remove_name = remove_name_buffer.data();
  const char* help = _("Enter a function of x, such as x^2 or sin(x).");
  const char* placeholder = _("For example: x^2");
  auto series = std::make_unique<FunctionSeries>();
  series->owner = this;
  series->id = id;
  series->color_index = color_index;
  series->ordinal = ordinal;
  series->row = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, 8.0F, 0.0F);
  auto* swatch = plainroot_ui_label_create_v1(
      context_, "●", 3,
      kSeriesColorRoles[series->color_index],
      0.0F);
  auto* field_column = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_VERTICAL, 4.0F, 1.0F);
  auto* form = plainroot_ui_form_field_create_v1(
      context_, label.c_str(), length(label.c_str()), nullptr, 0, 4.0F,
      0.0F);
  auto* help_text = plainroot_ui_rich_text_create_v1(context_, 0.0F, 0.0F);
  series->field = plainroot_ui_text_field_create_v1(
      context_, initial.empty() ? "" : initial.data(),
      static_cast<std::uint32_t>(initial.size()),
      placeholder, length(placeholder), 256, 0.0F, nullptr, nullptr);
  auto* remove_button = make_button(
      context_, "−", remove_name.c_str(), PLAINROOT_UI_BUTTON_STYLE_TEXT,
      remove_function_activated, series.get(), 48.0F);
  if (series->row == nullptr || swatch == nullptr || field_column == nullptr ||
      form == nullptr || help_text == nullptr ||
      series->field == nullptr || remove_button == nullptr ||
      plainroot_ui_widget_set_text_direction_v1(
          series->field, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(
          series->field, label.c_str(), length(label.c_str())) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_description_v1(
          series->field, help, length(help)) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(
          swatch, label.c_str(), length(label.c_str())) !=
          PLAINROOT_UI_RESULT_OK ||
      !append(form, series->field, error) ||
      plainroot_ui_rich_text_append_v1(
          help_text, help, length(help), PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3,
          0, nullptr, 0, nullptr, nullptr) != PLAINROOT_UI_RESULT_OK ||
      !append(series->row, swatch, error) ||
      !append(series->row, field_column, error) ||
      !append(field_column, form, error) ||
      !append(field_column, help_text, error) ||
      !append(series->row, remove_button, error) ||
      !append(function_list_, series->row, error)) {
    if (series->row != nullptr)
      (void)plainroot_ui_widget_destroy_subtree_v1(series->row);
    if (error != nullptr && error->empty())
      *error = _("Unable to assemble the graph view.");
    return false;
  }

  function_series_.push_back(std::move(series));
  ++next_function_ordinal_;
  return true;
}

void CalculatorGraphView::remove_function(std::uint64_t id) {
  const auto found = std::find_if(
      function_series_.begin(), function_series_.end(), [id](const auto& item) {
        return item != nullptr && item->id == id;
      });
  if (found == function_series_.end()) return;
  const bool removed_selection = datum_series_id(selected_datum_id_) == id;
  (void)plainroot_ui_widget_destroy_subtree_v1((*found)->row);
  function_series_.erase(found);
  rebuild_flat_samples();
  if (removed_selection ||
      std::none_of(samples_.begin(), samples_.end(), [this](const auto& sample) {
        return sample.datum_id == selected_datum_id_ && sample.valid != 0;
      }))
    selected_datum_id_ = 0;

  if (samples_.empty()) {
    x_scale_.domain_min = reset_x_min_;
    x_scale_.domain_max = reset_x_max_;
    y_scale_.domain_min = reset_y_min_;
    y_scale_.domain_max = reset_y_max_;
  } else {
    const auto views = plotted_series_views();
    Scale fitted_y;
    if (fit_y_to_visible_samples(views, x_scale_.domain_min,
                                 x_scale_.domain_max, nullptr, &fitted_y)) {
      reset_y_min_ = fitted_y.domain_min;
      reset_y_max_ = fitted_y.domain_max;
      if (auto_fit_y_) {
        y_scale_.domain_min = fitted_y.domain_min;
        y_scale_.domain_max = fitted_y.domain_max;
      }
    }
  }
  update_selection_text();
  set_status(_("Function removed."));
}

bool CalculatorGraphView::plot() {
  if (engine_ == nullptr) return false;

  const double x_min =
      samples_.empty() ? reset_x_min_ : x_scale_.domain_min;
  const double x_max =
      samples_.empty() ? reset_x_max_ : x_scale_.domain_max;
  std::vector<std::vector<plainroot_graph_sample_v1>> candidate_series;
  std::vector<double> y_values;
  std::string error;
  if (!sample_all_graph_domain(x_min, x_max, &candidate_series, &y_values,
                               &error)) {
    set_status(error.empty() ? _("Unable to plot this function.")
                             : error.c_str());
    return false;
  }

  for (std::size_t index = 0; index < function_series_.size(); ++index)
    function_series_[index]->samples.swap(candidate_series[index]);
  rebuild_flat_samples();
  sampled_x_min_ = x_min;
  sampled_x_max_ = x_max;
  set_axis_ranges(x_min, x_max, y_values);
  auto_fit_y_ = true;
  selected_datum_id_ = 0;
  update_selection_text();
  set_status(_("Graph updated."));
  return true;
}

bool CalculatorGraphView::sample_graph_domain(
    std::string_view expression, std::uint64_t series_id, double x_min,
    double x_max, std::chrono::steady_clock::time_point deadline,
    std::vector<plainroot_graph_sample_v1>* graph_samples,
    std::vector<double>* y_values, std::string* error) {
  if (engine_ == nullptr || graph_samples == nullptr || y_values == nullptr)
    return false;

  const std::size_t sample_count =
      graph_sample_count(expression, x_min, x_max, angle_unit_);
  std::vector<CalculatorEngine::FunctionSample> function_samples;
  const std::string owned_expression(expression);
  if (!engine_->sample_function(
          owned_expression, x_min, x_max, sample_count, &function_samples, error,
          angle_unit_, deadline))
    return false;
  mark_discontinuities(&function_samples);

  std::vector<plainroot_graph_sample_v1> candidate_samples;
  std::vector<double> candidate_y_values;
  candidate_samples.reserve(function_samples.size());
  candidate_y_values.reserve(function_samples.size());
  for (std::size_t index = 0; index < function_samples.size(); ++index) {
    const auto& sample = function_samples[index];
    candidate_samples.push_back(
        {sample.x, sample.y, datum_id(series_id, index),
         static_cast<std::uint32_t>(sample.valid)});
    if (sample.valid) candidate_y_values.push_back(sample.y);
  }
  if (candidate_y_values.empty()) {
    if (error != nullptr)
      *error = _("The function has no real values in this x range.");
    return false;
  }

  graph_samples->swap(candidate_samples);
  y_values->swap(candidate_y_values);
  return true;
}

bool CalculatorGraphView::sample_all_graph_domain(
    double x_min, double x_max,
    std::vector<std::vector<plainroot_graph_sample_v1>>* series_samples,
    std::vector<double>* y_values, std::string* error) {
  if (series_samples == nullptr || y_values == nullptr) return false;
  const auto deadline = std::chrono::steady_clock::now() +
                        CalculatorEngine::kGraphEvaluationBudget;
  std::vector<std::vector<plainroot_graph_sample_v1>> candidate_series;
  std::vector<double> candidate_y_values;
  candidate_series.reserve(function_series_.size());
  bool found_expression = false;
  for (const auto& series : function_series_) {
    if (series == nullptr) return false;
    const std::string expression = copied_text(series->field);
    const auto first = std::find_if_not(
        expression.begin(), expression.end(), [](unsigned char character) {
          return std::isspace(character) != 0;
        });
    const auto last = std::find_if_not(
        expression.rbegin(), expression.rend(), [](unsigned char character) {
          return std::isspace(character) != 0;
        }).base();
    if (first >= last) {
      candidate_series.emplace_back();
      continue;
    }

    found_expression = true;
    const std::string_view trimmed(&*first,
                                   static_cast<std::size_t>(last - first));
    std::vector<plainroot_graph_sample_v1> samples;
    std::vector<double> function_y_values;
    if (!sample_graph_domain(trimmed, series->id, x_min, x_max, deadline,
                             &samples, &function_y_values, error)) {
      if (error != nullptr && !error->empty()) {
        std::array<char, 640> message{};
        const auto ordinal = series->ordinal;
        std::snprintf(message.data(), message.size(), _("Function %u: %s"),
                      ordinal, error->c_str());
        *error = message.data();
      }
      return false;
    }
    candidate_series.push_back(std::move(samples));
    candidate_y_values.insert(candidate_y_values.end(),
                              function_y_values.begin(),
                              function_y_values.end());
  }

  if (!found_expression) {
    if (error != nullptr)
      *error = _("Enter at least one function and choose Plot.");
    return false;
  }
  series_samples->swap(candidate_series);
  y_values->swap(candidate_y_values);
  return true;
}

void CalculatorGraphView::rebuild_flat_samples() {
  std::size_t total = 0;
  for (const auto& series : function_series_) {
    if (series != nullptr) total += series->samples.size();
  }
  samples_.clear();
  samples_.reserve(total);
  for (const auto& series : function_series_) {
    if (series == nullptr) continue;
    samples_.insert(samples_.end(), series->samples.begin(),
                    series->samples.end());
  }
}

std::vector<const std::vector<plainroot_graph_sample_v1>*>
CalculatorGraphView::plotted_series_views() const {
  std::vector<const std::vector<plainroot_graph_sample_v1>*> views;
  views.reserve(function_series_.size());
  for (const auto& series : function_series_) {
    if (series != nullptr) views.push_back(&series->samples);
  }
  return views;
}

bool CalculatorGraphView::refresh_samples_for_x_view(bool force,
                                                     bool refit_y) {
  if (samples_.empty()) return true;

  const double view_min = x_scale_.domain_min;
  const double view_max = x_scale_.domain_max;
  const double view_span = view_max - view_min;
  if (!std::isfinite(view_span) || view_span <= 0.0) return false;

  const bool extends_sample_domain =
      view_min < sampled_x_min_ || view_max > sampled_x_max_;
  std::size_t visible_samples = 0;
  for (const auto& sample : samples_) {
    if (sample.valid != 0 && sample.x >= view_min && sample.x <= view_max)
      ++visible_samples;
  }
  constexpr std::size_t kMinimumVisibleSamples = 96;
  if (!force && !extends_sample_domain &&
      visible_samples >= kMinimumVisibleSamples) {
    if (refit_y) {
      Scale fitted_y;
      const auto views = plotted_series_views();
      if (!fit_y_to_visible_samples(views, view_min, view_max, nullptr,
                                    &fitted_y))
        return false;
      y_scale_.domain_min = fitted_y.domain_min;
      y_scale_.domain_max = fitted_y.domain_max;
    }
    return true;
  }

  // Resample around the visible window with spare domain on both sides. This
  // keeps panning and zooming continuous without imposing a fixed x boundary,
  // while avoiding a resample for every small pointer movement.
  constexpr double kCoordinateLimit =
      std::numeric_limits<double>::max() / 4.0;
  const long double margin =
      force ? 0.0L : static_cast<long double>(view_span) * 0.5L;
  const long double low = std::max(
      -static_cast<long double>(kCoordinateLimit),
      static_cast<long double>(view_min) - margin);
  const long double high = std::min(
      static_cast<long double>(kCoordinateLimit),
      static_cast<long double>(view_max) + margin);
  const double sample_x_min = static_cast<double>(low);
  const double sample_x_max = static_cast<double>(high);
  if (!std::isfinite(sample_x_min) || !std::isfinite(sample_x_max) ||
      sample_x_min >= sample_x_max)
    return false;

  std::vector<std::vector<plainroot_graph_sample_v1>> candidate_series;
  std::vector<double> y_values;
  std::string error;
  if (!sample_all_graph_domain(sample_x_min, sample_x_max, &candidate_series,
                               &y_values, &error)) {
    set_status(error.empty() ? _("Unable to plot this function.")
                             : error.c_str());
    return false;
  }

  std::vector<const std::vector<plainroot_graph_sample_v1>*> candidate_views;
  candidate_views.reserve(candidate_series.size());
  for (const auto& series_samples : candidate_series)
    candidate_views.push_back(&series_samples);

  Scale fitted_y;
  const bool should_refit_y = refit_y;
  if (should_refit_y &&
      !fit_y_to_visible_samples(candidate_views, view_min, view_max,
                                &y_values, &fitted_y))
    return false;

  double selected_x = view_min * 0.5 + view_max * 0.5;
  const bool had_selection = selected_datum_id_ != 0;
  const std::uint64_t selected_series_id =
      datum_series_id(selected_datum_id_);
  for (const auto& sample : samples_) {
    if (sample.datum_id == selected_datum_id_ && sample.valid != 0) {
      if (sample.x >= view_min && sample.x <= view_max) selected_x = sample.x;
      break;
    }
  }
  for (std::size_t index = 0; index < function_series_.size(); ++index)
    function_series_[index]->samples.swap(candidate_series[index]);
  rebuild_flat_samples();
  sampled_x_min_ = sample_x_min;
  sampled_x_max_ = sample_x_max;
  if (should_refit_y) {
    y_scale_.domain_min = fitted_y.domain_min;
    y_scale_.domain_max = fitted_y.domain_max;
  }

  const plainroot_graph_sample_v1* closest = nullptr;
  double closest_distance = std::numeric_limits<double>::infinity();
  if (had_selection) {
    for (const auto& sample : samples_) {
      if (sample.valid == 0 ||
          datum_series_id(sample.datum_id) != selected_series_id)
        continue;
      const double distance = std::abs(sample.x - selected_x);
      if (distance < closest_distance) {
        closest = &sample;
        closest_distance = distance;
      }
    }
    selected_datum_id_ = closest == nullptr ? 0 : closest->datum_id;
  }
  update_selection_text();
  request_redraw();
  return true;
}

void CalculatorGraphView::set_axis_ranges(
    double x_min, double x_max, const std::vector<double>& finite_y) {
  x_scale_ = {ScaleType::linear, x_min, x_max, 0.0, 1.0};
  y_scale_ = {ScaleType::linear, -1.0, 1.0, 1.0, 0.0};
  const auto views = plotted_series_views();
  (void)fit_y_to_visible_samples(views, x_min, x_max, &finite_y, &y_scale_);
  reset_x_min_ = x_scale_.domain_min;
  reset_x_max_ = x_scale_.domain_max;
  reset_y_min_ = y_scale_.domain_min;
  reset_y_max_ = y_scale_.domain_max;
}

bool CalculatorGraphView::prepare_frame(Rect bounds, float label_size,
                                        PlotFrame* frame) {
  if (frame == nullptr || samples_.size() < 2 || bounds.width < 120.0 ||
      bounds.height < 100.0)
    return false;

  frame->bounds = bounds;
  const bool compact = bounds.width < 420.0;
  const double label_scale =
      std::max(1.0, label_size / (compact ? 12.0 : 14.0));
  const double top = std::min(16.0 * label_scale, bounds.height * 0.20);
  const double bottom = std::min((compact ? 34.0 : 40.0) * label_scale,
                                 bounds.height * 0.30);
  const double available_height = bounds.height - top - bottom;
  const std::uint32_t y_max_ticks = static_cast<std::uint32_t>(
      std::clamp(available_height / (52.0 * label_scale), 3.0, 6.0));
  frame->y_ticks.resize(PLAINROOT_GRAPH_MAX_TICKS_V1);
  const auto& y_ticks_scale = middle_preview_.active && middle_preview_.valid
                                  ? middle_preview_.preview_y_scale : y_scale_;
  if (y_ticks_scale.ticks(y_max_ticks, frame->y_ticks, &frame->y_tick_count) !=
      PLAINROOT_GRAPH_RESULT_OK)
    return false;

  // Keep a data region even when a tick has a very long decimal expansion.
  const double gutter_limit = bounds.width * 0.40;
  double left = compact ? 52.0 : 62.0;
  for (std::uint32_t index = 0; index < frame->y_tick_count; ++index) {
    const auto* label = text_layout(format_number(frame->y_ticks[index]),
                                    label_size);
    if (label == nullptr) return false;
    const double required = label->metrics.ink_width + 2.0 * kAxisLabelGap;
    if (required <= gutter_limit) left = std::max(left, required);
  }
  left = std::min(left, gutter_limit);
  const double right = compact ? 12.0 : 20.0;
  frame->plot = {bounds.x + left, bounds.y + top, bounds.width - left - right,
                 available_height};
  if (frame->plot.width < 24.0 || frame->plot.height < 24.0) return false;

  frame->transform.x = middle_preview_.active && middle_preview_.valid
                           ? middle_preview_.preview_x_scale
                           : x_scale_;
  frame->transform.y = middle_preview_.active && middle_preview_.valid
                           ? middle_preview_.preview_y_scale
                           : y_scale_;
  frame->transform.x.range_min = frame->plot.x;
  frame->transform.x.range_max = frame->plot.x + frame->plot.width;
  frame->transform.y.range_min = frame->plot.y + frame->plot.height;
  frame->transform.y.range_max = frame->plot.y;
  last_plot_width_ = static_cast<float>(frame->plot.width);
  last_plot_height_ = static_cast<float>(frame->plot.height);

  std::array<Layer, kMaximumFunctions> layers{};
  std::size_t layer_count = 0;
  std::size_t geometry_capacity = 0;
  for (const auto& series : function_series_) {
    if (series == nullptr || series->samples.empty()) continue;
    if (layer_count >= layers.size()) return false;
    layers[layer_count++] = {sizeof(plainroot_graph_layer_v1),
                             PLAINROOT_GRAPH_LAYER_LINE,
                             series->id,
                             series->samples.data(),
                             static_cast<std::uint32_t>(series->samples.size()),
                             0.0,
                             0.0,
                             0.0};
    geometry_capacity += series->samples.size();
  }
  if (layer_count == 0 ||
      geometry_capacity > std::numeric_limits<std::uint32_t>::max())
    return false;
  data_geometry_.resize(geometry_capacity);
  if (plainroot::graph::layout_cartesian(
          frame->transform,
          std::span<const Layer>(layers.data(), layer_count), data_geometry_,
          &data_geometry_count_) != PLAINROOT_GRAPH_RESULT_OK)
    return false;

  const std::uint32_t x_max_ticks = static_cast<std::uint32_t>(
      std::clamp(frame->plot.width / (74.0 * label_scale), 3.0, 12.0));
  frame->x_ticks.resize(PLAINROOT_GRAPH_MAX_TICKS_V1);
  if (frame->transform.x.ticks(x_max_ticks, frame->x_ticks,
                               &frame->x_tick_count) !=
      PLAINROOT_GRAPH_RESULT_OK)
    return false;

  grid_geometry_.resize(frame->x_tick_count + frame->y_tick_count);
  if (plainroot::graph::cartesian_grid(
          frame->transform,
          std::span<const double>(frame->x_ticks.data(), frame->x_tick_count),
          std::span<const double>(frame->y_ticks.data(), frame->y_tick_count),
          true, true, grid_geometry_, &grid_geometry_count_) !=
      PLAINROOT_GRAPH_RESULT_OK)
    return false;

  axis_geometry_.resize(2);
  if (plainroot::graph::cartesian_axes(frame->transform, axis_geometry_,
                                       &axis_geometry_count_) !=
      PLAINROOT_GRAPH_RESULT_OK)
    return false;
  return true;
}

int CalculatorGraphView::draw_graph(
    void* user_data, const plainroot_ui_rect_v1* widget_bounds,
    const plainroot_ui_theme_v1* theme,
    plainroot_render_command_list_v2* commands) {
  auto* self = static_cast<CalculatorGraphView*>(user_data);
  if (self == nullptr || widget_bounds == nullptr || commands == nullptr)
    return 0;

  const Rect bounds{widget_bounds->x, widget_bounds->y,
                    widget_bounds->width, widget_bounds->height};
  Canvas2D canvas(commands, bounds);
  if (!canvas.ok()) return 0;

  const Color surface = theme_color(
      theme, PLAINROOT_UI_COLOR_SURFACE,
      {0.075F, 0.085F, 0.11F, 1.0F});
  const Color grid = theme_color(
      theme, PLAINROOT_UI_COLOR_SURFACE_VARIANT,
      {0.20F, 0.22F, 0.26F, 1.0F}, 0.72F);
  const Color axis = theme_color(
      theme, PLAINROOT_UI_COLOR_TEXT_SECONDARY,
      {0.72F, 0.74F, 0.78F, 1.0F});
  const Color focus = theme_color(
      theme, PLAINROOT_UI_COLOR_FOCUS,
      {0.72F, 0.78F, 1.0F, 1.0F});
  std::array<Color, kMaximumFunctions> graph_colors{};
  for (std::size_t index = 0; index < graph_colors.size(); ++index)
    graph_colors[index] = series_color(self->context_, index);
  if (!canvas.fill_rect(bounds, surface, 16.0F)) return 0;

  if (self->samples_.empty()) {
    auto* cached = self->text_layout(
        _("Enter a function and choose Plot."),
        bounds.width < 420.0 ? 12.0F : 14.0F);
    if (cached == nullptr) return 0;
    return canvas.draw_text_layout(
        cached->layout,
        {bounds.x + (bounds.width - cached->metrics.advance_x) * 0.5,
         bounds.y + bounds.height * 0.5},
        axis);
  }

  const float font_size = theme == nullptr ? 16.0F : theme->font_size;
  self->last_font_size_ = font_size;
  const float label_size = font_size * (bounds.width < 420.0 ? 0.75F : 0.875F);
  PlotFrame frame;
  if (!self->prepare_frame(bounds, label_size, &frame)) return 0;

  const float grid_width = bounds.width < 420.0 ? 1.0F : 1.25F;
  {
    auto plot_clip = canvas.push_clip(frame.plot);
    if (!plot_clip) return 0;
    for (std::uint32_t index = 0; index < self->grid_geometry_count_; ++index) {
      const auto& line = self->grid_geometry_[index];
      if (!canvas.stroke_line({line.points[0], line.points[1]},
                              {line.points[2], line.points[3]}, grid,
                              grid_width))
        return 0;
    }

    for (std::uint32_t index = 0; index < self->data_geometry_count_; ++index) {
      const auto& segment = self->data_geometry_[index];
      if (segment.type != PLAINROOT_GRAPH_GEOMETRY_LINE_SEGMENT) continue;
      const std::size_t color_index =
          segment.layer_id == 0
              ? 0
              : static_cast<std::size_t>(segment.layer_id - 1) %
                    kMaximumFunctions;
      const Color color = graph_colors[color_index];
      if (!canvas.stroke_line({segment.points[0], segment.points[1]},
                              {segment.points[2], segment.points[3]}, color,
                              2.5F))
        return 0;
    }

    for (std::uint32_t index = 0; index < self->axis_geometry_count_; ++index) {
      const auto& line = self->axis_geometry_[index];
      if (!canvas.stroke_line({line.points[0], line.points[1]},
                              {line.points[2], line.points[3]}, axis, 1.5F))
        return 0;
    }
  }

  const double label_left = bounds.x + kAxisLabelGap;
  const double label_right = bounds.x + bounds.width - kAxisLabelGap;
  const double label_top = bounds.y + kAxisLabelGap;
  const double plot_bottom = frame.plot.y + frame.plot.height;
  const double x_label_top = plot_bottom + kAxisLabelGap;
  double previous_right = label_left - kAxisLabelGap;
  for (std::uint32_t index = 0; index < frame.x_tick_count; ++index) {
    double x = 0.0;
    if (frame.transform.x.map(frame.x_ticks[index], &x) !=
        PLAINROOT_GRAPH_RESULT_OK)
      return 0;
    const auto* label = self->text_layout(
        self->format_number(frame.x_ticks[index]), label_size);
    if (label == nullptr) return 0;
    const auto& ink = label->metrics;
    if (ink.ink_width > label_right - label_left ||
        x_label_top + ink.ink_height > bounds.y + bounds.height - kAxisLabelGap)
      continue;
    const double left = std::clamp(x - ink.ink_width * 0.5, label_left,
                                   label_right - ink.ink_width);
    if (left < previous_right + kAxisLabelGap) continue;
    if (!canvas.draw_text_layout(label->layout,
                                 {left - ink.ink_x, x_label_top - ink.ink_y},
                                 axis))
      return 0;
    previous_right = left + ink.ink_width;
  }

  double previous_top = x_label_top;
  for (std::uint32_t index = 0; index < frame.y_tick_count; ++index) {
    double y = 0.0;
    if (frame.transform.y.map(frame.y_ticks[index], &y) !=
        PLAINROOT_GRAPH_RESULT_OK)
      return 0;
    const auto* label = self->text_layout(
        self->format_number(frame.y_ticks[index]), label_size);
    if (label == nullptr) return 0;
    const auto& ink = label->metrics;
    const double left = frame.plot.x - kAxisLabelGap - ink.ink_width;
    if (left < label_left || ink.ink_height > plot_bottom - label_top)
      continue;
    const double top = std::clamp(y - ink.ink_height * 0.5, label_top,
                                  plot_bottom - ink.ink_height);
    if (top + ink.ink_height + kAxisLabelGap > previous_top) continue;
    if (!canvas.draw_text_layout(label->layout,
                                 {left - ink.ink_x, top - ink.ink_y}, axis))
      return 0;
    previous_top = top;
  }

  {
    auto marker_clip = canvas.push_clip(frame.plot);
    if (!marker_clip) return 0;
    for (const auto& sample : self->samples_) {
      if (sample.datum_id != self->selected_datum_id_ || sample.valid == 0)
        continue;
      plainroot_graph_point_v1 graph_position{};
      if (frame.transform.map({sample.x, sample.y}, &graph_position) !=
          PLAINROOT_GRAPH_RESULT_OK)
        break;
      const Point position{graph_position.x, graph_position.y};
      const std::uint64_t series_id = datum_series_id(sample.datum_id);
      const std::size_t color_index =
          series_id == 0
              ? 0
              : static_cast<std::size_t>(series_id - 1) %
                    kMaximumFunctions;
      const Color selected_color = graph_colors[color_index];
      if (!canvas.stroke_line(
              {position.x, frame.plot.y},
              {position.x, frame.plot.y + frame.plot.height},
              {selected_color.red, selected_color.green, selected_color.blue,
               selected_color.alpha * 0.45F},
              1.0F) ||
          !canvas.fill_ellipse(
              {position.x - 6.0, position.y - 6.0, 12.0, 12.0}, surface) ||
          !canvas.fill_ellipse(
              {position.x - 3.5, position.y - 3.5, 7.0, 7.0},
              selected_color))
        return 0;
      break;
    }
  }

  const float focus_width = theme == nullptr ? 2.0F : theme->focus_width;
  if (self->focused_ && focus_width > 0.0F) {
    const double inset = 2.0 + focus_width * 0.5;
    const Point top_left{bounds.x + inset, bounds.y + inset};
    const Point top_right{bounds.x + bounds.width - inset, bounds.y + inset};
    const Point bottom_left{bounds.x + inset, bounds.y + bounds.height - inset};
    const Point bottom_right{bounds.x + bounds.width - inset,
                             bounds.y + bounds.height - inset};
    if (!canvas.stroke_line(top_left, top_right, focus, focus_width) ||
        !canvas.stroke_line(top_right, bottom_right, focus, focus_width) ||
        !canvas.stroke_line(bottom_right, bottom_left, focus, focus_width) ||
        !canvas.stroke_line(bottom_left, top_left, focus, focus_width))
      return 0;
  }
  return canvas.finish();
}

plainroot_ui_result_v1 CalculatorGraphView::handle_graph_input(
    void* user_data, plainroot_ui_widget*, const plainroot_ui_event_v1* event,
    std::uint8_t* handled) {
  auto* self = static_cast<CalculatorGraphView*>(user_data);
  if (self == nullptr || event == nullptr || handled == nullptr)
    return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  *handled = 0;

  if (event->type == PLAINROOT_UI_EVENT_FOCUS_LOST) {
    self->focused_ = false;
    self->cancel_middle_preview();
    self->request_redraw();
    *handled = 1;
    return PLAINROOT_UI_RESULT_OK;
  }
  if (self->middle_preview_.active &&
      (event->type == PLAINROOT_UI_EVENT_POINTER_DOWN ||
       event->type == PLAINROOT_UI_EVENT_POINTER_MOVE ||
       event->type == PLAINROOT_UI_EVENT_POINTER_UP)) {
    *handled = 1;
    return PLAINROOT_UI_RESULT_OK;
  }
  if (event->type == PLAINROOT_UI_EVENT_KEY_DOWN) {
    self->cancel_middle_preview();
    const bool shift = (event->modifiers & PLAINROOT_UI_MODIFIER_SHIFT) != 0;
    if (shift && event->key == PLAINROOT_UI_KEY_LEFT) {
      self->pan(0.1, 0.0);
    } else if (shift && event->key == PLAINROOT_UI_KEY_RIGHT) {
      self->pan(-0.1, 0.0);
    } else if (shift && event->key == PLAINROOT_UI_KEY_UP) {
      self->pan(0.0, -0.1);
    } else if (shift && event->key == PLAINROOT_UI_KEY_DOWN) {
      self->pan(0.0, 0.1);
    } else if (event->key == PLAINROOT_UI_KEY_LEFT ||
               event->key == PLAINROOT_UI_KEY_RIGHT ||
               event->key == PLAINROOT_UI_KEY_HOME ||
               event->key == PLAINROOT_UI_KEY_END) {
      std::uint64_t active_series_id =
          datum_series_id(self->selected_datum_id_);
      if (active_series_id == 0) {
        const auto first = std::find_if(
            self->samples_.begin(), self->samples_.end(),
            [](const auto& sample) { return sample.valid != 0; });
        if (first != self->samples_.end())
          active_series_id = datum_series_id(first->datum_id);
      }
      const auto is_visible_sample = [self, active_series_id](
                                         std::size_t index) {
        const auto& sample = self->samples_[index];
        return datum_series_id(sample.datum_id) == active_series_id &&
               sample.valid != 0 &&
               sample.x >= self->x_scale_.domain_min &&
               sample.x <= self->x_scale_.domain_max;
      };
      std::size_t first_visible = self->samples_.size();
      std::size_t last_visible = self->samples_.size();
      std::size_t current = self->samples_.size();
      for (std::size_t index = 0; index < self->samples_.size(); ++index) {
        if (!is_visible_sample(index)) continue;
        if (first_visible == self->samples_.size()) first_visible = index;
        last_visible = index;
        if (self->samples_[index].datum_id == self->selected_datum_id_)
          current = index;
      }
      if (first_visible == self->samples_.size())
        return PLAINROOT_UI_RESULT_OK;
      const bool has_current = current != self->samples_.size();
      std::size_t next = current;
      if (!has_current) {
        next = event->key == PLAINROOT_UI_KEY_END ? last_visible
                                                   : first_visible;
      } else if (event->key == PLAINROOT_UI_KEY_HOME) {
        next = first_visible;
      } else if (event->key == PLAINROOT_UI_KEY_END) {
        next = last_visible;
      } else if (event->key == PLAINROOT_UI_KEY_LEFT) {
        while (next > first_visible) {
          --next;
          if (is_visible_sample(next)) break;
        }
      } else {
        while (next < last_visible) {
          ++next;
          if (is_visible_sample(next)) break;
        }
      }
      if (is_visible_sample(next))
        self->update_selection(self->samples_[next].datum_id);
    } else if (event->key == PLAINROOT_UI_KEY_CHARACTER_BASE_V1 + '+' ||
               event->key == PLAINROOT_UI_KEY_CHARACTER_BASE_V1 + '=') {
      const bool alt = (event->modifiers & PLAINROOT_UI_MODIFIER_ALT) != 0;
      const bool shift =
          (event->modifiers & PLAINROOT_UI_MODIFIER_SHIFT) != 0;
      self->zoom(1.25, !alt || !shift, !alt || shift);
      self->set_status(_("Graph zoomed in."));
    } else if (event->key == PLAINROOT_UI_KEY_CHARACTER_BASE_V1 + '-') {
      const bool alt = (event->modifiers & PLAINROOT_UI_MODIFIER_ALT) != 0;
      const bool shift =
          (event->modifiers & PLAINROOT_UI_MODIFIER_SHIFT) != 0;
      self->zoom(0.8, !alt || !shift, !alt || shift);
      self->set_status(_("Graph zoomed out."));
    } else {
      return PLAINROOT_UI_RESULT_OK;
    }
    self->focused_ = true;
    self->request_redraw();
    *handled = 1;
    return PLAINROOT_UI_RESULT_OK;
  }

  if (event->type == PLAINROOT_UI_EVENT_POINTER_DOWN) {
    self->focused_ = true;
    self->dragging_ = true;
    self->drag_moved_ = false;
    self->last_pointer_x_ = event->x;
    self->last_pointer_y_ = event->y;
    self->request_redraw();
    *handled = 1;
    return PLAINROOT_UI_RESULT_OK;
  }
  if (event->type == PLAINROOT_UI_EVENT_POINTER_MOVE && self->dragging_) {
    const float delta_x = event->x - self->last_pointer_x_;
    const float delta_y = event->y - self->last_pointer_y_;
    if (std::abs(delta_x) > 1.0F || std::abs(delta_y) > 1.0F) {
      self->drag_moved_ = true;
      if (self->last_plot_width_ > 0.0F && self->last_plot_height_ > 0.0F)
        self->pan(-static_cast<double>(delta_x / self->last_plot_width_),
                  static_cast<double>(delta_y / self->last_plot_height_));
      self->last_pointer_x_ = event->x;
      self->last_pointer_y_ = event->y;
      self->request_redraw();
    }
    *handled = 1;
    return PLAINROOT_UI_RESULT_OK;
  }
  if (event->type != PLAINROOT_UI_EVENT_POINTER_UP)
    return PLAINROOT_UI_RESULT_OK;

  self->dragging_ = false;
  if (!self->drag_moved_ && !self->samples_.empty()) {
    plainroot_graph_hit_result_v1 hit{};
    hit.struct_size = sizeof(hit);
    const std::span<const plainroot_graph_geometry_v1> geometry(
        self->data_geometry_.data(), self->data_geometry_count_);
    if (plainroot::graph::hit_test(geometry, event->x, event->y, 10.0,
                                   &hit) == PLAINROOT_GRAPH_RESULT_OK) {
      std::uint64_t selected = hit.datum_id;
      if (hit.geometry_index < self->data_geometry_count_) {
        const auto& segment = self->data_geometry_[hit.geometry_index];
        const double first_distance = std::abs(event->x - segment.points[0]);
        const double second_distance = std::abs(event->x - segment.points[2]);
        if (second_distance < first_distance) selected = hit.next_datum_id;
      }
      self->update_selection(selected);
    }
  }
  self->request_redraw();
  *handled = 1;
  return PLAINROOT_UI_RESULT_OK;
}

plainroot_ui_result_v1 CalculatorGraphView::handle_graph_scroll(
    void* user_data, plainroot_ui_widget*, float, float delta_y,
    std::uint8_t* handled) {
  auto* self = static_cast<CalculatorGraphView*>(user_data);
  if (self == nullptr || handled == nullptr)
    return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  *handled = 0;
  if (delta_y == 0.0F || self->samples_.empty())
    return PLAINROOT_UI_RESULT_OK;
  constexpr double kScrollZoomFactor = 1.05;
  self->zoom(delta_y > 0.0F ? kScrollZoomFactor
                            : 1.0 / kScrollZoomFactor);
  self->set_status(delta_y > 0.0F ? _("Graph zoomed in.")
                                  : _("Graph zoomed out."));
  *handled = 1;
  return PLAINROOT_UI_RESULT_OK;
}

plainroot_ui_result_v1 CalculatorGraphView::handle_contextual_graph_scroll(
    void* user_data, plainroot_ui_widget* widget,
    const plainroot_ui_scroll_input_v1* event, std::uint8_t* consumed) {
  auto* self = static_cast<CalculatorGraphView*>(user_data);
  if (self == nullptr || widget == nullptr || event == nullptr ||
      consumed == nullptr)
    return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  *consumed = 0;
  if (event->struct_size < sizeof(*event) ||
      event->modifiers != PLAINROOT_UI_MODIFIER_CONTROL ||
      event->delta_y == 0.0F || event->delta_x != 0.0F ||
      self->samples_.empty() || !std::isfinite(event->x) ||
      !std::isfinite(event->y) || !std::isfinite(event->delta_y))
    return PLAINROOT_UI_RESULT_OK;

  plainroot_ui_rect_v1 widget_bounds{};
  widget_bounds.struct_size = sizeof(widget_bounds);
  if (plainroot_ui_widget_bounds_v1(widget, &widget_bounds) !=
      PLAINROOT_UI_RESULT_OK)
    return PLAINROOT_UI_RESULT_OK;
  PlotFrame frame{};
  if (!self->prepare_frame(
          {widget_bounds.x, widget_bounds.y, widget_bounds.width,
           widget_bounds.height},
          self->last_font_size_ * (widget_bounds.width < 420.0F ? 0.75F : 0.875F),
          &frame))
    return PLAINROOT_UI_RESULT_OK;
  const bool inside_plot =
      event->x >= frame.plot.x &&
      event->x <= frame.plot.x + frame.plot.width &&
      event->y >= frame.plot.y &&
      event->y <= frame.plot.y + frame.plot.height;
  if (!inside_plot) return PLAINROOT_UI_RESULT_OK;

  plainroot::graph::Point anchor{};
  if (frame.transform.invert({event->x, event->y}, &anchor) !=
      PLAINROOT_GRAPH_RESULT_OK)
    return PLAINROOT_UI_RESULT_OK;

  *consumed = 1;
  constexpr double kScrollZoomFactor = 1.05;
  const double factor = event->delta_y > 0.0F
                            ? kScrollZoomFactor
                            : 1.0 / kScrollZoomFactor;
  if (self->zoom_at(anchor.x, anchor.y, factor))
    self->set_status(event->delta_y > 0.0F ? _("Graph zoomed in.")
                                           : _("Graph zoomed out."));
  return PLAINROOT_UI_RESULT_OK;
}

void CalculatorGraphView::handle_graph_middle(void* user_data,
                                              plainroot_ui_widget* widget,
                                              std::uint32_t phase, float x,
                                              float y) {
  auto* self = static_cast<CalculatorGraphView*>(user_data);
  if (self == nullptr || widget == nullptr) return;
  if (phase == PLAINROOT_UI_MIDDLE_CANCEL) {
    self->cancel_middle_preview();
    return;
  }
  if (phase == PLAINROOT_UI_MIDDLE_BEGIN) {
    self->cancel_middle_preview();
    if (self->dragging_ || self->samples_.empty() || !std::isfinite(x) ||
        !std::isfinite(y))
      return;
    plainroot_ui_rect_v1 widget_bounds{};
    widget_bounds.struct_size = sizeof(widget_bounds);
    if (plainroot_ui_widget_bounds_v1(widget, &widget_bounds) !=
        PLAINROOT_UI_RESULT_OK)
      return;
    PlotFrame frame{};
    if (!self->prepare_frame(
            {widget_bounds.x, widget_bounds.y, widget_bounds.width,
             widget_bounds.height},
            self->last_font_size_ * (widget_bounds.width < 420.0F ? 0.75F : 0.875F),
            &frame) ||
        x < frame.plot.x || x > frame.plot.x + frame.plot.width ||
        y < frame.plot.y || y > frame.plot.y + frame.plot.height)
      return;
    plainroot::graph::Point anchor{};
    if (frame.transform.invert({x, y}, &anchor) !=
        PLAINROOT_GRAPH_RESULT_OK)
      return;
    self->middle_preview_.base_x_scale = self->x_scale_;
    self->middle_preview_.base_y_scale = self->y_scale_;
    self->middle_preview_.preview_x_scale = self->x_scale_;
    self->middle_preview_.preview_y_scale = self->y_scale_;
    self->middle_preview_.start_x = x;
    self->middle_preview_.start_y = y;
    self->middle_preview_.current_x = x;
    self->middle_preview_.current_y = y;
    self->middle_preview_.plot_width =
        static_cast<float>(frame.plot.width);
    self->middle_preview_.plot_height =
        static_cast<float>(frame.plot.height);
    self->middle_preview_.baseline_auto_fit_y = self->auto_fit_y_;
    self->middle_preview_.active = true;
    self->middle_preview_.valid = true;
    self->focused_ = true;
    self->request_redraw();
    return;
  }
  if (!self->middle_preview_.active) return;
  if (phase == PLAINROOT_UI_MIDDLE_UPDATE) {
    if (std::isfinite(x) && std::isfinite(y))
      (void)self->update_middle_preview(x, y);
    return;
  }
  if (phase == PLAINROOT_UI_MIDDLE_END) {
    const float start_x = self->middle_preview_.start_x;
    const float start_y = self->middle_preview_.start_y;
    const float plot_width = self->middle_preview_.plot_width;
    const float plot_height = self->middle_preview_.plot_height;
    const bool valid = std::isfinite(x) && std::isfinite(y) &&
                       self->update_middle_preview(x, y);
    self->cancel_middle_preview();
    if (!valid || plot_width <= 0.0F || plot_height <= 0.0F) return;
    const double delta_x = static_cast<double>(x - start_x);
    const double delta_y = static_cast<double>(y - start_y);
    if (delta_x != 0.0 || delta_y != 0.0)
      self->pan(-delta_x / plot_width, delta_y / plot_height);
  }
}

void CalculatorGraphView::update_selection(std::uint64_t datum_id) {
  const auto sample = std::find_if(
      samples_.begin(), samples_.end(), [datum_id](const auto& candidate) {
        return candidate.datum_id == datum_id && candidate.valid != 0;
      });
  if (sample == samples_.end()) return;
  selected_datum_id_ = datum_id;
  update_selection_text();
  request_redraw();
}

void CalculatorGraphView::update_selection_text() {
  if (selection_label_ == nullptr) return;
  const auto sample = std::find_if(
      samples_.begin(), samples_.end(), [this](const auto& candidate) {
        return candidate.datum_id == selected_datum_id_ && candidate.valid != 0;
      });
  if (sample == samples_.end()) {
    (void)plainroot_ui_rich_text_set_plain_text_v1(selection_label_, nullptr, 0);
    return;
  }
  const std::string x_text = format_number(sample->x);
  const std::string y_text = format_number(sample->y);
  const auto series = std::find_if(
      function_series_.begin(), function_series_.end(), [this](const auto& item) {
        return item != nullptr &&
               item->id == datum_series_id(selected_datum_id_);
      });
  const unsigned ordinal = static_cast<unsigned>(
      series == function_series_.end()
          ? 0U
          : (*series)->ordinal);
  std::array<char, 320> message{};
  std::snprintf(message.data(), message.size(),
                _("Selected point: x = %s, y = %s (function %u)"),
                x_text.c_str(), y_text.c_str(), ordinal);
  (void)plainroot_ui_rich_text_set_plain_text_v1(selection_label_, message.data(),
                                                length(message.data()));
}

void CalculatorGraphView::set_status(const char* message) {
  if (status_label_ != nullptr && message != nullptr)
    (void)plainroot_ui_widget_set_text_v1(status_label_, message, length(message));
  request_redraw();
}

void CalculatorGraphView::request_redraw() {
  if (window_ != nullptr)
    (void)plainroot_toolkit_window_request_redraw(window_);
}

void CalculatorGraphView::zoom(double factor, bool zoom_x, bool zoom_y) {
  if (samples_.empty() || (!zoom_x && !zoom_y) || !std::isfinite(factor) ||
      factor <= 0.0)
    return;
  const auto previous_x = x_scale_;
  const auto previous_y = y_scale_;
  const bool previous_auto_fit_y = auto_fit_y_;
  const double x_anchor =
      x_scale_.domain_min * 0.5 + x_scale_.domain_max * 0.5;
  if (zoom_x &&
      x_scale_.zoom(x_anchor, factor) != PLAINROOT_GRAPH_RESULT_OK) {
    x_scale_ = previous_x;
    y_scale_ = previous_y;
    return;
  }
  if (zoom_y) {
    const double y_anchor =
        y_scale_.domain_min * 0.5 + y_scale_.domain_max * 0.5;
    if (y_scale_.zoom(y_anchor, factor) != PLAINROOT_GRAPH_RESULT_OK) {
      x_scale_ = previous_x;
      y_scale_ = previous_y;
      auto_fit_y_ = previous_auto_fit_y;
      request_redraw();
      return;
    }
  }
  if (zoom_y) auto_fit_y_ = false;
  if (zoom_x &&
      !refresh_samples_for_x_view(false, auto_fit_y_)) {
    x_scale_ = previous_x;
    y_scale_ = previous_y;
    auto_fit_y_ = previous_auto_fit_y;
    request_redraw();
    return;
  }
  request_redraw();
}

bool CalculatorGraphView::zoom_at(double world_x, double world_y,
                                 double factor) {
  if (samples_.empty() || !std::isfinite(world_x) ||
      !std::isfinite(world_y) || !std::isfinite(factor) || factor <= 0.0)
    return false;
  const auto previous_x = x_scale_;
  const auto previous_y = y_scale_;
  const bool previous_auto_fit_y = auto_fit_y_;
  if (x_scale_.zoom(world_x, factor) != PLAINROOT_GRAPH_RESULT_OK ||
      y_scale_.zoom(world_y, factor) != PLAINROOT_GRAPH_RESULT_OK) {
    x_scale_ = previous_x;
    y_scale_ = previous_y;
    return false;
  }
  auto_fit_y_ = false;
  if (!refresh_samples_for_x_view(false, false)) {
    x_scale_ = previous_x;
    y_scale_ = previous_y;
    auto_fit_y_ = previous_auto_fit_y;
    request_redraw();
    return false;
  }
  request_redraw();
  return true;
}

bool CalculatorGraphView::update_middle_preview(float x, float y) {
  if (!middle_preview_.active || !std::isfinite(x) || !std::isfinite(y) ||
      middle_preview_.plot_width <= 0.0F ||
      middle_preview_.plot_height <= 0.0F)
    return false;

  auto preview_x = middle_preview_.base_x_scale;
  auto preview_y = middle_preview_.base_y_scale;
  const double delta_x = static_cast<double>(x - middle_preview_.start_x);
  const double delta_y = static_cast<double>(y - middle_preview_.start_y);
  if (delta_x != 0.0 &&
      preview_x.pan(-delta_x / middle_preview_.plot_width) !=
          PLAINROOT_GRAPH_RESULT_OK)
    return false;
  if (delta_x != 0.0 && middle_preview_.baseline_auto_fit_y) {
    Scale fitted_y;
    const auto views = plotted_series_views();
    if (!fit_y_to_visible_samples(views, preview_x.domain_min,
                                  preview_x.domain_max, nullptr, &fitted_y))
      return false;
    preview_y.domain_min = fitted_y.domain_min;
    preview_y.domain_max = fitted_y.domain_max;
  }
  if (delta_y != 0.0 &&
      preview_y.pan(delta_y / middle_preview_.plot_height) !=
          PLAINROOT_GRAPH_RESULT_OK)
    return false;

  middle_preview_.current_x = x;
  middle_preview_.current_y = y;
  middle_preview_.preview_x_scale = preview_x;
  middle_preview_.preview_y_scale = preview_y;
  middle_preview_.valid = true;
  request_redraw();
  return true;
}

void CalculatorGraphView::cancel_middle_preview() {
  if (!middle_preview_.active) return;
  middle_preview_ = {};
  request_redraw();
}

void CalculatorGraphView::pan(double x_fraction, double y_fraction) {
  if (samples_.empty()) return;
  const auto previous_x = x_scale_;
  const auto previous_y = y_scale_;
  const bool previous_auto_fit_y = auto_fit_y_;
  if (x_fraction != 0.0 &&
      x_scale_.pan(x_fraction) != PLAINROOT_GRAPH_RESULT_OK) {
    x_scale_ = previous_x;
    return;
  }
  if (x_fraction != 0.0 &&
      !refresh_samples_for_x_view(false, auto_fit_y_)) {
    x_scale_ = previous_x;
    y_scale_ = previous_y;
    auto_fit_y_ = previous_auto_fit_y;
    return;
  }
  if (y_fraction != 0.0) {
    if (y_scale_.pan(y_fraction) != PLAINROOT_GRAPH_RESULT_OK) {
      x_scale_ = previous_x;
      y_scale_ = previous_y;
      auto_fit_y_ = previous_auto_fit_y;
      return;
    }
    auto_fit_y_ = false;
  }
  request_redraw();
}

std::string CalculatorGraphView::format_number(double value) const {
  std::array<char, 512> buffer{};
  std::size_t output_length = 0;
  if (plainroot_i18n_format_number_for_tag_v1(
          language_tag_.c_str(), value, 1, 0, 6, 0, buffer.data(),
          buffer.size(), &output_length) == PLAINROOT_I18N_RESULT_OK)
    return std::string(buffer.data(), output_length);
  std::array<char, 48> fallback{};
  std::snprintf(fallback.data(), fallback.size(), "%.4g", value);
  return fallback.data();
}

CalculatorGraphView::CachedText* CalculatorGraphView::text_layout(
    std::string_view text, float font_size) {
  if (text_context_ == nullptr ||
      text.size() > std::numeric_limits<std::uint32_t>::max())
    return nullptr;
  for (auto& cached : text_cache_) {
    if (cached.text == text && cached.font_size == font_size) return &cached;
  }

  if (text_cache_.size() >= kMaximumCachedText) {
    for (auto& cached : text_cache_) {
      if (cached.layout != nullptr)
        plainroot_render_text_layout_destroy(cached.layout);
    }
    text_cache_.clear();
  }

  plainroot_render_text_layout_options_v1 options{};
  options.struct_size = sizeof(options);
  options.utf8 = text.data();
  options.utf8_length = static_cast<std::uint32_t>(text.size());
  options.font_size = font_size;
  options.direction = PLAINROOT_RENDER_TEXT_LTR;
  options.language = language_tag_.c_str();
  auto* layout =
      plainroot_render_text_layout_create_v1(text_context_, &options);
  if (layout == nullptr) return nullptr;

  plainroot_render_text_metrics_v1 metrics{};
  metrics.struct_size = sizeof(metrics);
  if (!plainroot_render_text_layout_metrics_v1(layout, &metrics)) {
    plainroot_render_text_layout_destroy(layout);
    return nullptr;
  }
  try {
    text_cache_.push_back({std::string(text), font_size, layout, metrics});
  } catch (...) {
    plainroot_render_text_layout_destroy(layout);
    return nullptr;
  }
  return &text_cache_.back();
}

}  // namespace plainroot::calculator
