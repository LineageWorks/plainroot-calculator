#pragma once

#include "calculator_engine.hpp"

#include <plainroot/graph/graph.hpp>
#include <plainroot/render/canvas.hpp>
#include <plainroot/render/text.h>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/ui/widgets.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace plainroot::calculator {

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

 private:
  struct CachedText {
    std::string text;
    float font_size = 0.0F;
    plainroot_render_text_layout* layout = nullptr;
    plainroot_render_text_metrics_v1 metrics{};
  };

  struct PlotFrame {
    plainroot::graph::CartesianTransform transform{};
    plainroot::render::Rect bounds{};
    plainroot::render::Rect plot{};
    std::vector<double> x_ticks;
    std::vector<double> y_ticks;
    std::uint32_t x_tick_count = 0;
    std::uint32_t y_tick_count = 0;
  };

  static void plot_activated(void* user_data, plainroot_ui_widget* button);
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

  bool build(std::string* error);
  bool append(plainroot_ui_widget* parent, plainroot_ui_widget* child,
              std::string* error);
  bool plot();
  bool sample_graph_domain(
      double x_min, double x_max,
      std::vector<plainroot_graph_sample_v1>* graph_samples,
      std::vector<double>* y_values, std::string* error);
  bool refresh_samples_for_x_view(bool force = false, bool refit_y = false);
  bool prepare_frame(plainroot::render::Rect bounds, PlotFrame* frame);
  void update_selection(std::uint64_t datum_id);
  void update_selection_text();
  void set_status(const char* message);
  void request_redraw();
  void zoom(double factor, bool zoom_x = true, bool zoom_y = false);
  void pan(double x_fraction, double y_fraction);
  void set_axis_ranges(double x_min, double x_max,
                       const std::vector<double>& finite_y);
  std::string format_number(double value) const;
  CachedText* text_layout(std::string_view text, float font_size);

  plainroot_ui_context* context_ = nullptr;
  CalculatorEngine* engine_ = nullptr;
  plainroot_toolkit_window* window_ = nullptr;
  plainroot_ui_widget* root_ = nullptr;
  plainroot_ui_widget* function_field_ = nullptr;
  plainroot_ui_widget* chart_ = nullptr;
  plainroot_ui_widget* selection_label_ = nullptr;
  plainroot_ui_widget* status_label_ = nullptr;
  plainroot_render_text_context* text_context_ = nullptr;
  std::vector<CachedText> text_cache_;
  std::vector<plainroot_graph_sample_v1> samples_;
  std::vector<plainroot_graph_geometry_v1> data_geometry_;
  std::vector<plainroot_graph_geometry_v1> grid_geometry_;
  std::vector<plainroot_graph_geometry_v1> axis_geometry_;
  std::uint32_t data_geometry_count_ = 0;
  std::uint32_t grid_geometry_count_ = 0;
  std::uint32_t axis_geometry_count_ = 0;
  plainroot::graph::Scale x_scale_{};
  plainroot::graph::Scale y_scale_{};
  double reset_x_min_ = -1000.0;
  double reset_x_max_ = 1000.0;
  double reset_y_min_ = -1.0;
  double reset_y_max_ = 1.0;
  std::uint64_t selected_datum_id_ = 0;
  std::string language_tag_ = "en";
  CalculatorEngine::AngleUnit angle_unit_ =
      CalculatorEngine::AngleUnit::degrees;
  float last_pointer_x_ = 0.0F;
  float last_pointer_y_ = 0.0F;
  float last_plot_width_ = 0.0F;
  float last_plot_height_ = 0.0F;
  bool focused_ = false;
  bool dragging_ = false;
  bool drag_moved_ = false;
  bool auto_fit_y_ = true;
};

}  // namespace plainroot::calculator
