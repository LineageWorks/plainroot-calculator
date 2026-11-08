#include "calculator_graph_view.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/render/canvas.hpp>
#include <plainroot/ui/theme.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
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

constexpr std::uint64_t kFunctionLayerId = 1;
constexpr std::uint64_t kFirstSampleId = 1;
constexpr std::size_t kMaximumCachedText = 64;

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

double y_fit_padding(const std::vector<plainroot_graph_sample_v1>& samples,
                     double x_min, double x_max) {
  // Padding makes asymptotic branches appear to stop short of the plot edges.
  return has_internal_gap(samples, x_min, x_max) ? 0.0 : 0.12;
}

bool fit_y_to_visible_samples(
    const std::vector<plainroot_graph_sample_v1>& samples, double x_min,
    double x_max, const std::vector<double>* fallback_values, Scale* output) {
  if (output == nullptr) return false;
  std::vector<double> visible_values;
  visible_values.reserve(samples.size());
  for (const auto& sample : samples) {
    if (sample.valid != 0 && sample.x >= x_min && sample.x <= x_max)
      visible_values.push_back(sample.y);
  }
  if (visible_values.empty() && fallback_values != nullptr)
    visible_values = *fallback_values;
  if (visible_values.empty()) return false;

  Scale fitted{ScaleType::linear, -1.0, 1.0, 1.0, 0.0};
  if (fitted.fit_values(visible_values, y_fit_padding(samples, x_min, x_max),
                        false) !=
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
  // The graph renderer owns a single-face text context. Passing a full
  // language-region tag such as ar-EG to Fontconfig can put a Latin-only face
  // first in the fallback list. Use the primary language to choose the face,
  // while keeping the complete tag for shaping and locale-aware formatting.
  const std::size_t language_end = language_tag_.find_first_of("-_");
  const std::string font_language = language_tag_.substr(0, language_end);
  font_options.language = font_language.c_str();
  font_options.font_file_utf8 = font_path.empty() ? nullptr : font_path.c_str();
  auto* fonts = plainroot_toolkit_font_set_create_v1(&font_options);
  if (fonts == nullptr || plainroot_toolkit_font_set_face_count(fonts) == 0) {
    if (fonts != nullptr) plainroot_toolkit_font_set_destroy(fonts);
    if (error != nullptr)
      *error = _("Unable to resolve fonts for the graph view.");
    return false;
  }

  plainroot_toolkit_font_face_info_v1 face{};
  face.struct_size = sizeof(face);
  const bool face_ready = plainroot_toolkit_font_set_face_v1(fonts, 0, &face);
  if (face_ready) {
    plainroot_render_text_context_options_v1 text_options{};
    text_options.struct_size = sizeof(text_options);
    text_options.font_data = face.font_data;
    text_options.font_data_size = face.font_data_size;
    text_options.face_index = face.face_index;
    text_context_ = plainroot_render_text_context_create_v1(&text_options);
  }
  plainroot_toolkit_font_set_destroy(fonts);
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
  auto* graph_actions = plainroot_ui_box_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, 8.0F, 0.0F);
  const char* function_label = _("Function");
  const char* function_help =
      _("Enter a function of x, such as x^2 or sin(x).");
  const char* function_placeholder = _("For example: x^2");
  auto* function_form = plainroot_ui_form_field_create_v1(
      context_, function_label, length(function_label), function_help,
      length(function_help), 4.0F, 1.0F);
  function_field_ = plainroot_ui_text_field_create_v1(
      context_, "x^2", 3, function_placeholder, length(function_placeholder),
      256, 0.0F, nullptr, nullptr);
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
  selection_label_ = plainroot_ui_label_create_v1(
      context_, "", 0, PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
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
      graph_actions == nullptr || function_form == nullptr ||
      function_field_ == nullptr || plot_button == nullptr ||
      zoom_in_button == nullptr || zoom_out_button == nullptr ||
      reset_button == nullptr || chart_ == nullptr ||
      selection_label_ == nullptr || status_label_ == nullptr ||
      plainroot_ui_widget_set_text_direction_v1(
          root_, plainroot_i18n_get_layout_direction_for_tag_v1(
                     language_tag_.c_str()) ==
                         PLAINROOT_I18N_LAYOUT_DIRECTION_RTL
                     ? PLAINROOT_UI_TEXT_RTL
                     : PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_text_direction_v1(
          function_field_, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(
          function_field_, function_label, length(function_label)) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(
          chart_, chart_name, length(chart_name)) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_description_v1(
          chart_, chart_description, length(chart_description)) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_minimum_size_v1(chart_, 0.0F, 520.0F) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_render_callback_v1(
          chart_, draw_graph, this) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_input_callbacks_v1(
          chart_, handle_graph_input, nullptr, handle_graph_scroll, this) !=
          PLAINROOT_UI_RESULT_OK ||
      !append(root_, controls, error) ||
      !append(controls, function_form, error) ||
      !append(function_form, function_field_, error) ||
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

  return true;
}

bool CalculatorGraphView::plot() {
  if (engine_ == nullptr || function_field_ == nullptr) return false;

  const double x_min =
      samples_.empty() ? reset_x_min_ : x_scale_.domain_min;
  const double x_max =
      samples_.empty() ? reset_x_max_ : x_scale_.domain_max;
  std::vector<plainroot_graph_sample_v1> graph_samples;
  std::vector<double> y_values;
  std::string error;
  if (!sample_graph_domain(x_min, x_max, &graph_samples, &y_values, &error)) {
    set_status(error.empty() ? _("Unable to plot this function.")
                             : error.c_str());
    return false;
  }

  samples_.swap(graph_samples);
  set_axis_ranges(x_min, x_max, y_values);
  auto_fit_y_ = true;
  selected_datum_id_ = 0;
  update_selection_text();
  set_status(_("Graph updated."));
  return true;
}

bool CalculatorGraphView::sample_graph_domain(
    double x_min, double x_max,
    std::vector<plainroot_graph_sample_v1>* graph_samples,
    std::vector<double>* y_values, std::string* error) {
  if (engine_ == nullptr || function_field_ == nullptr ||
      graph_samples == nullptr || y_values == nullptr)
    return false;

  const std::string expression = copied_text(function_field_);
  const std::size_t sample_count =
      graph_sample_count(expression, x_min, x_max, angle_unit_);
  std::vector<CalculatorEngine::FunctionSample> function_samples;
  if (!engine_->sample_function(
          expression, x_min, x_max, sample_count, &function_samples, error,
          angle_unit_))
    return false;
  mark_discontinuities(&function_samples);

  std::vector<plainroot_graph_sample_v1> candidate_samples;
  std::vector<double> candidate_y_values;
  candidate_samples.reserve(function_samples.size());
  candidate_y_values.reserve(function_samples.size());
  for (std::size_t index = 0; index < function_samples.size(); ++index) {
    const auto& sample = function_samples[index];
    candidate_samples.push_back(
        {sample.x, sample.y, kFirstSampleId + index,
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

bool CalculatorGraphView::refresh_samples_for_x_view(bool force,
                                                     bool refit_y) {
  if (samples_.empty()) return true;

  const double view_min = x_scale_.domain_min;
  const double view_max = x_scale_.domain_max;
  const double view_span = view_max - view_min;
  if (!std::isfinite(view_span) || view_span <= 0.0) return false;

  const double sample_min = samples_.front().x;
  const double sample_max = samples_.back().x;
  const bool extends_sample_domain =
      view_min < sample_min || view_max > sample_max;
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
      if (!fit_y_to_visible_samples(samples_, view_min, view_max, nullptr,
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

  std::vector<plainroot_graph_sample_v1> candidate_samples;
  std::vector<double> y_values;
  std::string error;
  if (!sample_graph_domain(sample_x_min, sample_x_max, &candidate_samples,
                           &y_values, &error)) {
    set_status(error.empty() ? _("Unable to plot this function.")
                             : error.c_str());
    return false;
  }

  Scale fitted_y;
  const bool should_refit_y = refit_y;
  if (should_refit_y &&
      !fit_y_to_visible_samples(candidate_samples, view_min, view_max,
                                &y_values, &fitted_y))
    return false;

  double selected_x = view_min * 0.5 + view_max * 0.5;
  const bool had_selection = selected_datum_id_ != 0;
  for (const auto& sample : samples_) {
    if (sample.datum_id == selected_datum_id_ && sample.valid != 0) {
      if (sample.x >= view_min && sample.x <= view_max) selected_x = sample.x;
      break;
    }
  }
  samples_.swap(candidate_samples);
  if (should_refit_y) {
    y_scale_.domain_min = fitted_y.domain_min;
    y_scale_.domain_max = fitted_y.domain_max;
  }

  const plainroot_graph_sample_v1* closest = nullptr;
  double closest_distance = std::numeric_limits<double>::infinity();
  if (had_selection) {
    for (const auto& sample : samples_) {
      if (sample.valid == 0) continue;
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
  (void)y_scale_.fit_values(finite_y, y_fit_padding(samples_, x_min, x_max),
                            false);
  reset_x_min_ = x_scale_.domain_min;
  reset_x_max_ = x_scale_.domain_max;
  reset_y_min_ = y_scale_.domain_min;
  reset_y_max_ = y_scale_.domain_max;
}

bool CalculatorGraphView::prepare_frame(Rect bounds, PlotFrame* frame) {
  if (frame == nullptr || samples_.size() < 2 || bounds.width < 120.0 ||
      bounds.height < 100.0)
    return false;

  frame->bounds = bounds;
  const bool compact = bounds.width < 420.0;
  const double left = compact ? 52.0 : 62.0;
  const double right = compact ? 12.0 : 20.0;
  const double top = 16.0;
  const double bottom = compact ? 34.0 : 40.0;
  const double available_width =
      std::max(0.0, bounds.width - left - right);
  const double available_height =
      std::max(0.0, bounds.height - top - bottom);
  frame->plot = {bounds.x + left, bounds.y + top, available_width,
                 available_height};
  if (frame->plot.width < 24.0 || frame->plot.height < 24.0) return false;

  frame->transform.x = x_scale_;
  frame->transform.y = y_scale_;
  frame->transform.x.range_min = frame->plot.x;
  frame->transform.x.range_max = frame->plot.x + frame->plot.width;
  frame->transform.y.range_min = frame->plot.y + frame->plot.height;
  frame->transform.y.range_max = frame->plot.y;
  last_plot_width_ = static_cast<float>(frame->plot.width);
  last_plot_height_ = static_cast<float>(frame->plot.height);

  const Layer layer{sizeof(plainroot_graph_layer_v1),
                    PLAINROOT_GRAPH_LAYER_LINE,
                    kFunctionLayerId,
                    samples_.data(),
                    static_cast<std::uint32_t>(samples_.size()),
                    0.0,
                    0.0,
                    0.0};
  data_geometry_.resize(samples_.size());
  if (plainroot::graph::layout_cartesian(
          frame->transform, std::span<const Layer>(&layer, 1), data_geometry_,
          &data_geometry_count_) != PLAINROOT_GRAPH_RESULT_OK)
    return false;

  const std::uint32_t x_max_ticks = static_cast<std::uint32_t>(
      std::clamp(static_cast<int>(frame->plot.width / 74.0), 3, 12));
  const std::uint32_t y_max_ticks = static_cast<std::uint32_t>(
      std::clamp(static_cast<int>(frame->plot.height / 52.0), 3, 6));
  frame->x_ticks.resize(PLAINROOT_GRAPH_MAX_TICKS_V1);
  frame->y_ticks.resize(PLAINROOT_GRAPH_MAX_TICKS_V1);
  if (frame->transform.x.ticks(x_max_ticks, frame->x_ticks,
                               &frame->x_tick_count) !=
          PLAINROOT_GRAPH_RESULT_OK ||
      frame->transform.y.ticks(y_max_ticks, frame->y_ticks,
                               &frame->y_tick_count) !=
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
  const Color primary = theme_color(
      theme, PLAINROOT_UI_COLOR_ACCENT,
      {0.55F, 0.72F, 1.0F, 1.0F});
  const Color focus = theme_color(
      theme, PLAINROOT_UI_COLOR_FOCUS,
      {0.72F, 0.78F, 1.0F, 1.0F});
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

  PlotFrame frame;
  if (!self->prepare_frame(bounds, &frame)) return 0;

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
      if (!canvas.stroke_line({segment.points[0], segment.points[1]},
                              {segment.points[2], segment.points[3]}, primary,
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

  const float label_size = bounds.width < 420.0 ? 12.0F : 14.0F;
  for (std::uint32_t index = 0; index < frame.x_tick_count; ++index) {
    double x = 0.0;
    if (frame.transform.x.map(frame.x_ticks[index], &x) !=
        PLAINROOT_GRAPH_RESULT_OK)
      return 0;
    const std::string text = self->format_number(frame.x_ticks[index]);
    auto* cached = self->text_layout(text, label_size);
    if (cached == nullptr) return 0;
    if (!canvas.draw_text_layout(
            cached->layout,
            {x - static_cast<double>(cached->metrics.advance_x) * 0.5,
             frame.plot.y + frame.plot.height + 17.0},
            axis))
      return 0;
  }

  for (std::uint32_t index = 0; index < frame.y_tick_count; ++index) {
    double y = 0.0;
    if (frame.transform.y.map(frame.y_ticks[index], &y) !=
        PLAINROOT_GRAPH_RESULT_OK)
      return 0;
    const std::string text = self->format_number(frame.y_ticks[index]);
    auto* cached = self->text_layout(text, label_size);
    if (cached == nullptr) return 0;
    const double baseline =
        y + (static_cast<double>(cached->metrics.ascent) -
             static_cast<double>(cached->metrics.descent)) *
                0.5;
    if (!canvas.draw_text_layout(
            cached->layout,
            {frame.plot.x - 8.0 -
                 static_cast<double>(cached->metrics.advance_x),
             baseline},
            axis))
      return 0;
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
      if (!canvas.stroke_line(
              {position.x, frame.plot.y},
              {position.x, frame.plot.y + frame.plot.height},
              {focus.red, focus.green, focus.blue, focus.alpha * 0.45F}, 1.0F) ||
          !canvas.fill_ellipse(
              {position.x - 6.0, position.y - 6.0, 12.0, 12.0}, surface) ||
          !canvas.fill_ellipse(
              {position.x - 3.5, position.y - 3.5, 7.0, 7.0}, focus))
        return 0;
      break;
    }
  }

  if (self->focused_) {
    constexpr double inset = 3.0;
    const Point top_left{bounds.x + inset, bounds.y + inset};
    const Point top_right{bounds.x + bounds.width - inset, bounds.y + inset};
    const Point bottom_left{bounds.x + inset, bounds.y + bounds.height - inset};
    const Point bottom_right{bounds.x + bounds.width - inset,
                             bounds.y + bounds.height - inset};
    if (!canvas.stroke_line(top_left, top_right, focus, 2.0F) ||
        !canvas.stroke_line(top_right, bottom_right, focus, 2.0F) ||
        !canvas.stroke_line(bottom_right, bottom_left, focus, 2.0F) ||
        !canvas.stroke_line(bottom_left, top_left, focus, 2.0F))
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
    self->request_redraw();
    *handled = 1;
    return PLAINROOT_UI_RESULT_OK;
  }
  if (event->type == PLAINROOT_UI_EVENT_KEY_DOWN) {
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
      const auto is_visible_sample = [self](std::size_t index) {
        const auto& sample = self->samples_[index];
        return sample.valid != 0 &&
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
    (void)plainroot_ui_widget_set_text_v1(selection_label_, "", 0);
    return;
  }
  const std::string x_text = format_number(sample->x);
  const std::string y_text = format_number(sample->y);
  std::array<char, 256> message{};
  std::snprintf(message.data(), message.size(),
                _("Selected point: x = %s, y = %s"), x_text.c_str(),
                y_text.c_str());
  (void)plainroot_ui_widget_set_text_v1(selection_label_, message.data(),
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
