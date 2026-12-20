#pragma once

#include "calculator_engine.hpp"

#include <plainroot/graph/graph.hpp>
#include <plainroot/render/canvas.hpp>
#include <plainroot/render/text.h>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/ui/widgets.h>

#include <array>
#include <chrono>
#include <optional>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace plainroot::calculator {

struct CalculatorGraphViewTestAccess;

class CalculatorGraphView final {
 public:
  CalculatorGraphView() = default;
  ~CalculatorGraphView();
  CalculatorGraphView(const CalculatorGraphView&) = delete;
  CalculatorGraphView& operator=(const CalculatorGraphView&) = delete;

  bool initialize(plainroot_ui_context* context, CalculatorEngine* engine,
                  const std::string& font_path, const char* language_tag,
                  CalculatorEngine::AngleUnit angle_unit,
                  std::string* error);
  plainroot_ui_widget* widget() const { return root_; }
  void set_window(plainroot_toolkit_window* window) { window_ = window; }
  void set_angle_unit(CalculatorEngine::AngleUnit angle_unit);
  bool modal_open() const { return inspector_open_; }

 private:
  friend struct CalculatorGraphViewTestAccess;

  struct CachedText {
    std::string text;
    float font_size = 0.0F;
    plainroot_render_text_layout* layout = nullptr;
    plainroot_render_text_metrics_v1 metrics{};
  };

  struct AxisLabel {
    std::string text;
    plainroot::render::Point origin;
  };

  struct PlotFrame {
    plainroot::graph::CartesianTransform transform{};
    plainroot::render::Rect bounds{};
    plainroot::render::Rect plot{};
    std::vector<double> x_ticks;
    std::vector<double> y_ticks;
    std::uint32_t x_tick_count = 0;
    std::uint32_t y_tick_count = 0;
    std::vector<AxisLabel> x_labels;
    std::vector<AxisLabel> y_labels;
  };

  struct SampledDefinition {
    std::string raw;
    std::size_t first = 0;
    std::size_t length = 0;
    CalculatorEngine::AngleUnit angle = CalculatorEngine::AngleUnit::degrees;
    std::uint64_t revision = 0;
  };

  struct FunctionSeries {
    CalculatorGraphView* owner = nullptr;
    std::uint64_t id = 0;
    std::uint32_t color_index = 0;
    std::uint32_t ordinal = 0;
    plainroot_ui_widget* row = nullptr;
    plainroot_ui_widget* field = nullptr;
    plainroot_ui_widget* legend_item = nullptr;
    plainroot_ui_widget* legend_chip = nullptr;
    std::optional<SampledDefinition> definition;
    std::vector<plainroot_graph_sample_v1> samples;
  };

  struct MiddlePreview {
    plainroot::graph::Scale base_x_scale{};
    plainroot::graph::Scale base_y_scale{};
    plainroot::graph::Scale preview_x_scale{};
    plainroot::graph::Scale preview_y_scale{};
    float start_x = 0.0F;
    float start_y = 0.0F;
    float current_x = 0.0F;
    float current_y = 0.0F;
    float plot_width = 0.0F;
    float plot_height = 0.0F;
    bool baseline_auto_fit_y = false;
    bool active = false;
    bool valid = false;
  };

  static void plot_activated(void* user_data, plainroot_ui_widget* button);
  static void add_function_activated(void* user_data,
                                     plainroot_ui_widget* button);
  static void remove_function_activated(void* user_data,
                                        plainroot_ui_widget* button);
  static void zoom_in_activated(void* user_data,
                                plainroot_ui_widget* button);
  static void zoom_out_activated(void* user_data,
                                 plainroot_ui_widget* button);
  static void reset_activated(void* user_data, plainroot_ui_widget* button);
  static int draw_graph(void* user_data,
                       const plainroot_ui_rect_v1* widget_bounds,
                       const plainroot_ui_theme_v1* theme,
                       plainroot_render_command_list_v2* commands);
  static plainroot_ui_result_v1 handle_graph_input(
      void* user_data, plainroot_ui_widget* widget,
      const plainroot_ui_event_v1* event, std::uint8_t* handled);
  static plainroot_ui_result_v1 handle_graph_scroll(
      void* user_data, plainroot_ui_widget* widget, float delta_x,
      float delta_y, std::uint8_t* handled);
  static plainroot_ui_result_v1 handle_contextual_graph_scroll(
      void* user_data, plainroot_ui_widget* widget,
      const plainroot_ui_scroll_input_v1* event, std::uint8_t* consumed);
  static void handle_graph_middle(void* user_data, plainroot_ui_widget* widget,
                                  std::uint32_t phase, float x, float y);

  bool build(std::string* error);
  bool build_inspector(std::string* error);
  void toggle_chart_focus();
  void select_series(FunctionSeries& series);
  void update_legend();
  void open_inspector();
  bool prepare_inspector();
  static plainroot_ui_result_v1 inspector_input(void*, plainroot_ui_widget*,
      const plainroot_ui_event_v1*, std::uint8_t*);
  void commit_samples(std::vector<std::vector<plainroot_graph_sample_v1>>&,
      std::vector<std::optional<SampledDefinition>>&);
  bool prepare_axis_labels(const plainroot::graph::Scale&, bool horizontal,
      std::uint32_t maximum, const PlotFrame&, float, std::vector<double>&,
      std::uint32_t&, std::vector<AxisLabel>&);

  bool append(plainroot_ui_widget* parent, plainroot_ui_widget* child,
              std::string* error);
  bool append_function(std::string_view initial, std::string* error);
  void remove_function(std::uint64_t id);
  bool plot();
  bool sample_graph_domain(
      std::string_view expression, std::uint64_t series_id, double x_min,
      double x_max, std::chrono::steady_clock::time_point deadline,
      std::vector<plainroot_graph_sample_v1>* graph_samples,
      std::vector<double>* y_values, std::string* error);
  bool sample_all_graph_domain(
      double x_min, double x_max,
      std::vector<std::vector<plainroot_graph_sample_v1>>* series_samples,
      std::vector<double>* y_values, std::string* error,
      std::vector<std::optional<SampledDefinition>>* definitions);
  void rebuild_flat_samples();
  bool refresh_samples_for_x_view(bool force = false, bool refit_y = false);
  bool prepare_frame(plainroot::render::Rect bounds, float label_size,
                     PlotFrame* frame);
  void update_selection(std::uint64_t datum_id);
  void update_selection_text();
  void set_status(const char* message);
  void request_redraw();
  void zoom(double factor, bool zoom_x = true, bool zoom_y = true);
  bool zoom_at(double world_x, double world_y, double factor);
  void pan(double x_fraction, double y_fraction);
  bool update_middle_preview(float x, float y);
  void cancel_middle_preview();
  void set_axis_ranges(double x_min, double x_max,
                       const std::vector<double>& finite_y);
  std::vector<const std::vector<plainroot_graph_sample_v1>*>
  plotted_series_views() const;
  std::string format_number(double value) const;
  CachedText* text_layout(std::string_view text, float font_size);

  plainroot_ui_context* context_ = nullptr;
  CalculatorEngine* engine_ = nullptr;
  plainroot_toolkit_window* window_ = nullptr;
  plainroot_ui_widget* root_ = nullptr;
  plainroot_ui_widget* function_list_ = nullptr;
  plainroot_ui_widget* functions_disclosure_ = nullptr;
  plainroot_ui_widget* focus_button_ = nullptr;
  plainroot_ui_widget* add_button_ = nullptr;
  plainroot_ui_widget* legend_ = nullptr;
  plainroot_ui_widget* pan_menu_ = nullptr;
  plainroot_ui_widget* inspector_content_ = nullptr;
  plainroot_ui_widget* inspector_status_ = nullptr;
  std::array<plainroot_ui_widget*,6> inspector_blocks_{};
  std::array<plainroot_ui_widget*,6> inspector_values_{};
  std::array<plainroot_ui_widget*,4> inspector_sample_labels_{};
  plainroot_ui_widget* chart_ = nullptr;
  plainroot_ui_widget* selection_label_ = nullptr;
  plainroot_ui_widget* status_label_ = nullptr;
  plainroot_render_text_context* text_context_ = nullptr;
  std::vector<CachedText> text_cache_;
  std::vector<std::unique_ptr<FunctionSeries>> function_series_;
  std::uint32_t next_function_ordinal_ = 1;
  std::vector<plainroot_graph_sample_v1> samples_;
  std::vector<plainroot_graph_geometry_v1> data_geometry_;
  std::vector<plainroot_graph_geometry_v1> grid_geometry_;
  std::vector<plainroot_graph_geometry_v1> axis_geometry_;
  std::uint32_t data_geometry_count_ = 0;
  std::uint32_t grid_geometry_count_ = 0;
  std::uint32_t axis_geometry_count_ = 0;
  double sampled_x_min_ = -100.0;
  double sampled_x_max_ = 100.0;
  plainroot::graph::Scale x_scale_{};
  plainroot::graph::Scale y_scale_{};
  double reset_x_min_ = -100.0;
  double reset_x_max_ = 100.0;
  double reset_y_min_ = -1.0;
  double reset_y_max_ = 1.0;
  std::uint64_t selected_datum_id_ = 0;
  std::uint64_t sample_revision_ = 0;
  double gutter_width_ = 0.0;
  double gutter_height_ = 0.0;
  float gutter_font_ = 0.0F;
  double gutter_left_ = 0.0;
  double gutter_right_ = 0.0;
  double gutter_top_ = 0.0;
  double gutter_bottom_ = 0.0;
  bool chart_focus_ = false;
  bool inspector_open_ = false;
  std::string language_tag_ = "en";
  CalculatorEngine::AngleUnit angle_unit_ =
      CalculatorEngine::AngleUnit::degrees;
  float last_pointer_x_ = 0.0F;
  float last_pointer_y_ = 0.0F;
  float last_font_size_ = 16.0F;
  float last_plot_width_ = 0.0F;
  float last_plot_height_ = 0.0F;
  bool focused_ = false;
  bool dragging_ = false;
  bool drag_moved_ = false;
  MiddlePreview middle_preview_{};
  bool auto_fit_y_ = true;
};

}  // namespace plainroot::calculator
