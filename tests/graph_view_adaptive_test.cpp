#include "calculator_engine.hpp"
#include "calculator_graph_view.hpp"
#include "calculator_ui.hpp"

#include <plainroot/i18n/i18n.h>
#include <plainroot/render/render.h>
#include <plainroot/render/text.h>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/ui/widgets.h>
#include <plainroot/ui/motion.h>
#include <plainroot/ui/content.h>
#include <plainroot/ui/accessibility.h>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <limits>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

struct CalculatorGraphViewTestSnapshot {
  plainroot::graph::Scale x;
  plainroot::graph::Scale y;
  plainroot::render::Rect plot;
};

namespace plainroot::calculator {

struct CalculatorGraphViewTestAccess {
  static bool capture(CalculatorGraphView& view,
                      plainroot::render::Rect bounds,
                      CalculatorGraphViewTestSnapshot* snapshot) {
    if (snapshot == nullptr) return false;
    CalculatorGraphView::PlotFrame frame{};
    if (!view.prepare_frame(bounds, view.last_font_size_ * (bounds.width < 420.0 ? 0.75F : 0.875F), &frame)) return false;
    snapshot->x = frame.transform.x;
    snapshot->y = frame.transform.y;
    snapshot->plot = frame.plot;
    return true;
  }
  static std::string fingerprint(CalculatorGraphView& view) {
    std::string result;
    const auto number = [&](auto value) {
      result.append(reinterpret_cast<const char*>(&value), sizeof(value));
    };
    number(view.x_scale_.domain_min);
    number(view.x_scale_.domain_max);
    number(view.y_scale_.domain_min);
    number(view.y_scale_.domain_max);
    number(view.selected_datum_id_);
    for (const auto& series : view.function_series_) {
      const char* text = nullptr;
      std::uint32_t length = 0;
      if (plainroot_ui_text_field_get_text_v1(series->field, &text, &length) ==
          PLAINROOT_UI_RESULT_OK) result.append(text, length);
      result += '|';
      for (const auto& sample : series->samples) {
        number(sample.x);
        number(sample.y);
        number(sample.datum_id);
        number(sample.valid);
      }
    }
    return result;
  }

  static std::string composition_fingerprint(CalculatorGraphView& view) {
    auto result=fingerprint(view);
    const auto number=[&](auto value){result.append(reinterpret_cast<const char*>(&value),sizeof(value));};
    number(view.sample_revision_);number(view.sampled_x_min_);number(view.sampled_x_max_);
    number(view.reset_x_min_);number(view.reset_x_max_);number(view.reset_y_min_);number(view.reset_y_max_);
    number(view.chart_focus_);number(view.angle_unit_);
    uint32_t expanded=0; (void)plainroot_ui_disclosure_get_expanded_v1(view.functions_disclosure_,&expanded);number(expanded);
    for(const auto& series:view.function_series_) {
      number(series->id);number(series->ordinal);
      if(series->definition) {
        result+=series->definition->raw;number(series->definition->first);number(series->definition->length);
        number(series->definition->revision);number(series->definition->angle);
      }
      plainroot_ui_accessible_details_v1 details{};details.struct_size=sizeof(details);
      if(plainroot_ui_widget_accessible_details_v1(series->field,&details)==PLAINROOT_UI_RESULT_OK) {
        number(details.anchor_byte);number(details.caret_byte);
      }
    }
    return result;
  }
  static auto chart(CalculatorGraphView& view) { return view.chart_; }
  static auto disclosure(CalculatorGraphView& view) { return view.functions_disclosure_; }
  static auto focus_button(CalculatorGraphView& view) { return view.focus_button_; }
  static auto pan_menu(CalculatorGraphView& view) { return view.pan_menu_; }
  static auto legend(CalculatorGraphView& view, std::size_t index) { return view.function_series_.at(index)->legend_chip; }
  static auto inspector(CalculatorGraphView& view) { return view.inspector_content_; }
  static auto inspector_text(CalculatorGraphView& view, std::size_t index) { return view.inspector_values_.at(index); }
  static auto inspector_block(CalculatorGraphView& view, std::size_t index) { return view.inspector_blocks_.at(index); }
  static auto inspector_status(CalculatorGraphView& view) { return view.inspector_status_; }
  static auto sample_revision(CalculatorGraphView& view) { return view.sample_revision_; }
  static auto series_count(CalculatorGraphView& view) { return view.function_series_.size(); }
  static auto definition(CalculatorGraphView& view, std::size_t index) { return view.function_series_.at(index)->definition; }
  static auto samples(CalculatorGraphView& view, std::size_t index) { return view.function_series_.at(index)->samples; }
  static bool inspector_open(CalculatorGraphView& view) { return view.inspector_open_; }
  static bool chart_focus(CalculatorGraphView& view) { return view.chart_focus_; }
  static void select(CalculatorGraphView& view,std::uint64_t datum) { view.update_selection(datum); }
  static void remove(CalculatorGraphView& view,std::size_t index) { view.remove_function(view.function_series_.at(index)->id); }
  static void zoom(CalculatorGraphView& view,double factor,bool x=true,bool y=true) { view.zoom(factor,x,y); }
  static void pan(CalculatorGraphView& view,double x,double y) { view.pan(x,y); }
  static bool refresh(CalculatorGraphView& view,bool force) { return view.refresh_samples_for_x_view(force); }
  static void set_domain(CalculatorGraphView& view,double xmin,double xmax,double ymin,double ymax) {
    view.x_scale_.domain_min=xmin;view.x_scale_.domain_max=xmax;
    view.y_scale_.domain_min=ymin;view.y_scale_.domain_max=ymax;
  }
  static void seed_axis_data(CalculatorGraphView& view,double xmin,double xmax,double ymin,double ymax) {
    set_domain(view,xmin,xmax,ymin,ymax);
    auto& series=*view.function_series_.front();
    series.samples.clear();
    for(std::uint64_t i=0;i<5;++i) {
      const double fraction=static_cast<double>(i)/4.0;
      series.samples.push_back({std::lerp(xmin,xmax,fraction),std::lerp(ymin,ymax,fraction),
          (series.id<<32U)|(i+1),1});
    }
    view.rebuild_flat_samples();
  }
  static void seed_negative_zero(CalculatorGraphView& view) {
    auto& sample=view.function_series_.front()->samples.at(128);
    sample.x=-0.0;sample.y=-0.0;
    view.rebuild_flat_samples();
    view.update_selection(sample.datum_id);
  }
  static void seed_revision(CalculatorGraphView& view,std::uint64_t revision) { view.sample_revision_=revision; }
  static bool show_inspector(CalculatorGraphView& view) {
    if (view.inspector_open_ || !view.prepare_inspector()) return false;
    plainroot_ui_modal_options_v1 options{};
    options.struct_size=sizeof(options);options.dismiss_on_escape=1;options.dismiss_on_backdrop=1;
    view.inspector_open_=true;
    if(plainroot_ui_context_show_sheet_v1(view.context_,view.inspector_content_,PLAINROOT_UI_SHEET_BOTTOM,
        &options,[](void* data,std::uint32_t){static_cast<CalculatorGraphView*>(data)->inspector_open_=false;},
        &view)!=PLAINROOT_UI_RESULT_OK){view.inspector_open_=false;return false;}
    return true;
  }
  static bool axis_witness(CalculatorGraphView& view,plainroot::render::Rect bounds,float font,
      std::vector<std::string>& x,std::vector<std::string>& y) {
    CalculatorGraphView::PlotFrame frame{};
    if(!view.prepare_frame(bounds,font,&frame))return false;
    x.clear();y.clear();
    for(const auto& value:frame.x_labels)x.push_back(value.text);
    for(const auto& value:frame.y_labels)y.push_back(value.text);
    return frame.plot.width>=24&&frame.plot.height>=24;
  }
  static bool plot(CalculatorGraphView& view) { return view.plot(); }
  static bool cached_middle_delta(CalculatorGraphView& view,double width) {
    const double target=view.x_scale_.domain_min-31.0/width*
        (view.x_scale_.domain_max-view.x_scale_.domain_min);
    return target>=view.sampled_x_min_;
  }
  static bool disclose(CalculatorGraphView& view) {
    return plainroot_ui_disclosure_set_expanded_v1(view.functions_disclosure_,1)==PLAINROOT_UI_RESULT_OK;
  }

  static bool add(CalculatorGraphView& view, const char* text) {
    std::string error;
    return view.append_function(text, &error);
  }

  static std::uint64_t selected(CalculatorGraphView& view) {
    return view.selected_datum_id_;
  }

  static plainroot_ui_widget* field(CalculatorGraphView& view,
                                    std::size_t index) {
    return view.function_series_.at(index)->field;
  }
};

struct CalculatorUiTestAccess {
  static auto state(CalculatorUi& ui) {
    std::vector<std::string> values{
        ui.expression_, ui.last_result_, ui.memory_value_,
        std::to_string(ui.has_memory_), std::to_string(ui.result_shown_),
        std::to_string(static_cast<int>(ui.angle_unit_))};
    for (const auto& row : ui.history_) {
      values.push_back(row.expression);
      values.push_back(row.result);
    }
    return values;
  }
  static std::uint64_t history_id(const CalculatorUi& ui, std::size_t index) {
    return ui.history_.at(index).id;
  }
  static auto history_angle(const CalculatorUi& ui, std::size_t index) {
    return ui.history_.at(index).angle;
  }
  static void seed_history_id(CalculatorUi& ui, std::uint64_t id) {
    ui.next_history_id_ = id;
  }
  static void seed_history_expression(CalculatorUi& ui, std::size_t index, std::string value) {
    ui.history_.at(index).expression = std::move(value);
    ui.update_history_view();
  }
  static std::uint64_t history_selection(const CalculatorUi& ui) {
    return ui.selected_history_id_;
  }
  static bool pending(const CalculatorUi& ui) { return ui.pending_history_transfer_.has_value(); }
  static void seed_dismiss_requested(CalculatorUi& ui) { ui.history_dismiss_requested_ = true; }
  static bool transfer_fixture(CalculatorUi& ui, int action, std::uint32_t flags = 0,
      std::uint64_t window_id = 17,
      plainroot_toolkit_sheet_dismiss_reason_v1 reason = PLAINROOT_TOOLKIT_SHEET_DISMISS_PROGRAMMATIC) {
    if (!ui.history_transfer_eligible()) return false;
    const auto* row = ui.selected_history();
    const auto intent = static_cast<CalculatorUi::HistoryTransfer>(action);
    ui.pending_history_transfer_ = CalculatorUi::PendingHistoryTransfer{
        intent, row->id, ui.workspace_, ui.scientific_enabled_, nullptr, 17,
        intent == CalculatorUi::HistoryTransfer::result ? row->result : row->expression};
    plainroot_toolkit_window_state_v1 state{};
    state.struct_size = sizeof(state);
    state.window_id = window_id;
    state.flags = flags;
    // This is a synthetic completion-state control, not a native window witness.
    ui.complete_history_transfer(nullptr, reason, state);
    return !ui.pending_history_transfer_;
  }
  static auto history_value(CalculatorUi& ui, bool result) {
    return result ? ui.history_result_text_ : ui.history_expression_text_;
  }
  static auto history_block(CalculatorUi& ui, bool result) {
    return result ? ui.history_result_block_ : ui.history_expression_block_;
  }
  static auto history_tile(CalculatorUi& ui, std::size_t index) {
    return ui.history_selectors_.at(index);
  }
  static auto history_button(CalculatorUi& ui, std::size_t index) {
    return ui.history_transfer_buttons_.at(index);
  }
  static void select_history(CalculatorUi& ui, std::size_t index) { ui.select_history(index); }
  static auto history_inspect(CalculatorUi& ui) { return ui.history_inspect_; }
  static auto history_clear(CalculatorUi& ui) { return ui.history_clear_; }
  static auto history_back(CalculatorUi& ui) { return ui.history_back_; }
  static auto history_confirm(CalculatorUi& ui) { return ui.history_confirm_clear_; }
  static auto history_close(CalculatorUi& ui) { return ui.history_close_; }
  static auto history_cancel(CalculatorUi& ui) { return ui.history_cancel_clear_; }
  static auto memory_body(CalculatorUi& ui) { return ui.memory_content_; }
  static bool memory_open(const CalculatorUi& ui) { return ui.memory_open_; }
  static auto memory_text(CalculatorUi& ui) { return ui.memory_text_; }
  static auto memory_block(CalculatorUi& ui) { return ui.memory_block_; }
  static auto memory_button(CalculatorUi& ui) { return ui.memory_button_; }
  static auto memory_presence(CalculatorUi& ui) { return ui.memory_presence_; }
  static bool show_memory(CalculatorUi& ui) {
    if (ui.modal_open() || !ui.prepare_memory()) return false;
    ui.memory_open_ = true;
    plainroot_ui_modal_options_v1 options{};
    options.struct_size = sizeof(options);
    options.dismiss_on_escape = 1;
    options.dismiss_on_backdrop = 1;
    if (plainroot_ui_context_show_sheet_v1(ui.context_, ui.memory_content_,
        PLAINROOT_UI_SHEET_BOTTOM, &options,
        [](void* data, std::uint32_t) { static_cast<CalculatorUi*>(data)->memory_open_ = false; },
        &ui) != PLAINROOT_UI_RESULT_OK) {
      ui.memory_open_ = false;
      return false;
    }
    return true;
  }
  static void seed_invalid_result(CalculatorUi& ui) {
    ui.last_result_ = "sin()";
    ui.result_shown_ = true;
  }
  static void store_memory(CalculatorUi& ui) {
    ui.activate({&ui, nullptr, nullptr, CalculatorUi::KeyAction::memory_store});
  }
  static std::size_t history_size(const CalculatorUi& ui) {
    return ui.history_.size();
  }
  static CalculatorGraphView& graph(CalculatorUi& ui) { return *ui.graph_view_; }
  static plainroot_ui_widget* history(CalculatorUi& ui) {
    return ui.history_content_;
  }
  static bool history_open(const CalculatorUi& ui) { return ui.history_open_; }
  static void action(CalculatorUi& ui, CalculatorUi::KeyAction action) {
    ui.activate({&ui, nullptr, nullptr, action});
  }
  static void text(CalculatorUi& ui, std::string_view value) {
    ui.insert_text(value.data(), value.size());
  }
  static const char* context_text(const CalculatorUi& ui) {
    return ui.result_context_text();
  }
  static plainroot_ui_widget* scientific(CalculatorUi& ui) { return ui.scientific_panel_; }
  static bool inspector_open(const CalculatorUi& ui) { return ui.inspector_open_; }
  static plainroot_ui_widget* inspector(CalculatorUi& ui) { return ui.inspector_content_; }
  static plainroot_ui_widget* inspector_text(CalculatorUi& ui, bool result) {
    return result ? ui.inspector_result_text_ : ui.inspector_expression_text_;
  }
  static plainroot_ui_widget* inspector_block(CalculatorUi& ui, bool result) {
    return result ? ui.inspector_result_block_ : ui.inspector_expression_block_;
  }
  static bool show_inspector(CalculatorUi& ui) {
    if (ui.modal_open()) return false;
    ui.inspector_open_ = true;
    plainroot_ui_modal_options_v1 options{};
    options.struct_size = sizeof(options);
    options.dismiss_on_escape = 1;
    options.dismiss_on_backdrop = 1;
    if (!ui.prepare_inspector() || plainroot_ui_context_show_sheet_v1(
          ui.context_, ui.inspector_content_, PLAINROOT_UI_SHEET_BOTTOM,
          &options, [](void* data, std::uint32_t) {
            static_cast<CalculatorUi*>(data)->inspector_open_ = false;
          }, &ui) != PLAINROOT_UI_RESULT_OK) {
      ui.inspector_open_ = false;
      return false;
    }
    return true;
  }
  static auto selector(CalculatorUi& ui) { return ui.workspace_selector_; }
  static auto switcher(CalculatorUi& ui) { return ui.view_switcher_; }
  static auto page_padding(CalculatorUi& ui) { return ui.page_padding_; }
  static auto menu(CalculatorUi& ui) { return ui.memory_menu_; }
  static auto angle(CalculatorUi& ui) { return ui.angle_button_; }
  static auto binding_count(const CalculatorUi& ui) { return ui.key_binding_count_; }
  static void stale_key(CalculatorUi& ui, std::size_t index) {
    CalculatorUi::key_activated(&ui.key_bindings_.at(index),nullptr);
  }
  static void request_extension(CalculatorUi& ui, bool selected) {
    (void)plainroot_ui_chip_set_selected_v1(ui.scientific_toggle_,selected);
    CalculatorUi::scientific_activated(&ui,ui.scientific_toggle_);
  }
  static bool wrong_activation_completion(CalculatorUi& ui) {
    if (!ui.history_transfer_eligible()) return false;
    const auto* row=ui.selected_history();
    ui.pending_history_transfer_=CalculatorUi::PendingHistoryTransfer{
        CalculatorUi::HistoryTransfer::expression,row->id,ui.workspace_,
        !ui.scientific_enabled_,nullptr,17,row->expression};
    plainroot_toolkit_window_state_v1 state{}; state.struct_size=sizeof(state);state.window_id=17;
    ui.complete_history_transfer(nullptr,PLAINROOT_TOOLKIT_SHEET_DISMISS_PROGRAMMATIC,state);
    return !ui.pending_history_transfer_;
  }
  static auto composition_state(CalculatorUi& ui) {
    auto values=state(ui);
    values.push_back(std::to_string(static_cast<int>(ui.result_angle_unit_)));
    values.push_back(std::to_string(ui.next_history_id_));
    values.push_back(std::to_string(ui.selected_history_id_));
    for(const auto& row:ui.history_) {
      values.push_back(std::to_string(row.id));
      values.push_back(std::to_string(static_cast<int>(row.angle)));
    }
    plainroot_ui_accessible_details_v1 status{};status.struct_size=sizeof(status);
    if(plainroot_ui_widget_accessible_details_v1(ui.status_label_,&status)==PLAINROOT_UI_RESULT_OK && status.text_utf8)
      values.emplace_back(status.text_utf8,status.text_length);
    return values;
  }
  static bool scientific_enabled(const CalculatorUi& ui) { return ui.scientific_enabled_; }
  static auto scientific_toggle(CalculatorUi& ui) { return ui.scientific_toggle_; }
  static int workspace(const CalculatorUi& ui) {
    return static_cast<int>(ui.workspace_);
  }
  // Use the actual detached consumer subtree and the same UI bottom-sheet
  // primitive as the Toolkit. Native qualification exercises the Toolkit
  // entry point and consumer lifecycle callback separately.
  static bool show_sheet(CalculatorUi& ui) {
    if (ui.modal_open()) return false;
    ui.reset_history_presentation();
    plainroot_ui_modal_options_v1 options{};
    options.struct_size = sizeof(options);
    options.dismiss_on_escape = 1;
    options.dismiss_on_backdrop = 1;
    if (plainroot_ui_context_show_sheet_v1(
            ui.context_, ui.history_content_, PLAINROOT_UI_SHEET_BOTTOM,
            &options, [](void* data, std::uint32_t) {
              static_cast<CalculatorUi*>(data)->history_open_ = false;
            }, &ui) != PLAINROOT_UI_RESULT_OK)
      return false;
    ui.history_open_ = true;
    ui.update_history_actions();
    return true;
  }
};

}  // namespace plainroot::calculator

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

using GraphSnapshot = ::CalculatorGraphViewTestSnapshot;

bool map_world_point(const GraphSnapshot& snapshot, double world_x,
                     double world_y, double* pixel_x, double* pixel_y) {
  return pixel_x != nullptr && pixel_y != nullptr &&
         snapshot.x.map(world_x, pixel_x) == PLAINROOT_GRAPH_RESULT_OK &&
         snapshot.y.map(world_y, pixel_y) == PLAINROOT_GRAPH_RESULT_OK;
}

bool world_at_point(const GraphSnapshot& snapshot, double pixel_x,
                    double pixel_y, double* world_x, double* world_y) {
  return world_x != nullptr && world_y != nullptr &&
         snapshot.x.invert(pixel_x, world_x) == PLAINROOT_GRAPH_RESULT_OK &&
         snapshot.y.invert(pixel_y, world_y) == PLAINROOT_GRAPH_RESULT_OK;
}

bool capture_graph(CalculatorGraphView* view,
                   const std::vector<AccessibleNode>& nodes,
                   GraphSnapshot* snapshot) {
  if (view == nullptr || snapshot == nullptr) return false;
  const auto* chart = find_named(nodes, "Function plot");
  if (chart == nullptr || chart->role != PLAINROOT_UI_WIDGET_CHART) return false;
  return plainroot::calculator::CalculatorGraphViewTestAccess::capture(
      *view,
      {chart->bounds.x, chart->bounds.y, chart->bounds.width,
       chart->bounds.height},
      snapshot);
}

bool test_combined_graph_input(plainroot_ui_context* context,
                               plainroot_ui_widget* scroll,
                               CalculatorGraphView* view,
                               std::vector<AccessibleNode>* nodes) {
  if (context == nullptr || scroll == nullptr || view == nullptr ||
      nodes == nullptr)
    return false;
  const auto chart_rect = [nodes]() -> plainroot_ui_rect_v1 {
    const auto* chart = find_named(*nodes, "Function plot");
    return chart == nullptr ? plainroot_ui_rect_v1{} : chart->bounds;
  };
  const auto layout_and_read = [&]() {
    return layout_at(context, {0.0F, 0.0F, 358.0F, 760.0F}, nodes);
  };
  const auto scroll_input = [context](float x, float y, std::uint32_t modifiers,
                                      float dx, float dy) {
    plainroot_ui_scroll_input_v1 input{};
    input.struct_size = sizeof(input);
    input.modifiers = modifiers;
    input.x = x;
    input.y = y;
    input.delta_x = dx;
    input.delta_y = dy;
    return plainroot_ui_context_handle_scroll_v2(context, &input) ==
           PLAINROOT_UI_RESULT_OK;
  };
  const auto pointer = [context](std::uint32_t type, float x, float y) {
    plainroot_ui_event_v1 event{};
    event.struct_size = sizeof(event);
    event.type = type;
    event.x = x;
    event.y = y;
    std::uint8_t handled = 0;
    return plainroot_ui_context_handle_event_v2(context, &event, &handled) ==
               PLAINROOT_UI_RESULT_OK &&
           handled != 0;
  };
  const auto middle = [context](std::uint32_t phase, float x, float y,
                                std::uint8_t* delivered) {
    return plainroot_ui_context_handle_middle_v1(context, phase, x, y,
                                                  delivered) ==
           PLAINROOT_UI_RESULT_OK;
  };
  const auto close_to = [](double actual, double expected, double tolerance) {
    return std::isfinite(actual) && std::isfinite(expected) &&
           std::abs(actual - expected) <= tolerance;
  };
  const auto span = [](const plainroot::graph::Scale& scale) {
    return scale.domain_max - scale.domain_min;
  };
  const auto offsets = [scroll](float* x, float* y) {
    return plainroot_ui_scroll_area_get_offset_v1(scroll, x, y) ==
           PLAINROOT_UI_RESULT_OK;
  };

  if (!layout_and_read())
    return expect(false, "lays out the populated graph before input qualification");
  if (!expect(plainroot_ui_scroll_area_set_offset_v1(scroll, 0.0F, 24.0F) ==
                      PLAINROOT_UI_RESULT_OK &&
                  layout_and_read(),
              "establishes a nonzero ancestor scroll offset"))
    return false;
  // The chart now comes first and the enlarged reference page can fit.
  // Exercise the same ancestor route at an actual compact overflowing
  // viewport, with a witnessed point outside the chart on its action strip.
  const std::array<float,4> compact_view{0,0,358,520};
  if (!layout_at(context,compact_view,nodes))return false;
  const auto* plot_action=find_named_role(*nodes,"Plot",PLAINROOT_UI_WIDGET_BUTTON);
  const auto plot_bounds=plot_action?plot_action->bounds:plainroot_ui_rect_v1{};
  const auto chart_bounds=chart_rect();
  const float outside_x=plot_bounds.x+plot_bounds.width*0.5F;
  const float outside_y=plot_bounds.y+plot_bounds.height*0.5F;
  if(!expect(plot_action&&outside_y>=chart_bounds.y+chart_bounds.height&&outside_y<520.0F,
      "actual action-strip point outside chart"))return false;
  float ancestor_before_x=0.0F,ancestor_before_y=0.0F;
  if(!offsets(&ancestor_before_x,&ancestor_before_y)||
      !expect(scroll_input(outside_x,outside_y,0,0.0F,5.0F)&&layout_at(context,compact_view,nodes),
          "routes an outside-chart wheel event through its ancestor"))return false;
  float ancestor_after_x=0.0F,ancestor_after_y=0.0F;
  if(!expect(offsets(&ancestor_after_x,&ancestor_after_y)&&
        (std::abs(ancestor_after_y-ancestor_before_y)>0.01F||
         std::abs(ancestor_after_x-ancestor_before_x)>0.01F),
        "scrolls the ancestor outside the plotted chart")||!layout_and_read())return false;

  GraphSnapshot initial{};
  auto rect = chart_rect();
  if (!expect(rect.width >= 250.0F && rect.height >= 240.0F &&
                  capture_graph(view, *nodes, &initial),
              "captures the rendered graph transform and plot bounds"))
    return false;
  const double center_x = initial.plot.x + initial.plot.width * 0.5;
  const double center_y = initial.plot.y + initial.plot.height * 0.5;
  double center_world_x = 0.0;
  double center_world_y = 0.0;
  if (!world_at_point(initial, center_x, center_y, &center_world_x,
                      &center_world_y))
    return expect(false, "inverts the graph center through the shared transform");
  float wheel_before_x = 0.0F;
  float wheel_before_y = 0.0F;
  if (!offsets(&wheel_before_x, &wheel_before_y) ||
      !expect(scroll_input(static_cast<float>(center_x),
                           static_cast<float>(center_y), 0, 0.0F, 5.0F) &&
                  layout_and_read(),
              "dispatches one ordinary vertical wheel event over the plot"))
    return false;
  GraphSnapshot centered{};
  float wheel_after_x = 0.0F;
  float wheel_after_y = 0.0F;
  if (!capture_graph(view, *nodes, &centered) ||
      !offsets(&wheel_after_x, &wheel_after_y) ||
      !expect(close_to(span(centered.x) / span(initial.x), 1.0 / 1.05,
                       0.0005) &&
                  close_to(span(centered.y) / span(initial.y), 1.0 / 1.05,
                           0.0005) &&
                  close_to(centered.x.domain_min * 0.5 +
                               centered.x.domain_max * 0.5,
                           center_world_x, std::abs(span(initial.x) * 0.001)) &&
                  close_to(centered.y.domain_min * 0.5 +
                               centered.y.domain_max * 0.5,
                           center_world_y, std::abs(span(initial.y) * 0.001)) &&
                  std::abs(wheel_after_x - wheel_before_x) < 0.01F &&
                  std::abs(wheel_after_y - wheel_before_y) < 0.01F,
              "keeps legacy wheel zoom centered and does not scroll its ancestor"))
    return false;

  const double anchor_x = centered.plot.x + centered.plot.width * 0.73;
  const double anchor_y = centered.plot.y + centered.plot.height * 0.36;
  double anchor_world_x = 0.0;
  double anchor_world_y = 0.0;
  if (!world_at_point(centered, anchor_x, anchor_y, &anchor_world_x,
                      &anchor_world_y))
    return expect(false, "inverts the Ctrl-scroll cursor anchor");
  if (!expect(scroll_input(static_cast<float>(anchor_x),
                           static_cast<float>(anchor_y),
                           PLAINROOT_UI_MODIFIER_CONTROL, 0.0F, 5.0F) &&
                  layout_and_read(),
              "dispatches one Ctrl vertical scroll over the plot"))
    return false;
  GraphSnapshot anchored{};
  double anchored_x = 0.0;
  double anchored_y = 0.0;
  const bool captured_anchor =
      capture_graph(view, *nodes, &anchored) &&
      map_world_point(anchored, anchor_world_x, anchor_world_y, &anchored_x,
                      &anchored_y);
  const bool ctrl_zoom_qualified =
      captured_anchor &&
      close_to(span(anchored.x) / span(centered.x), 1.0 / 1.05, 0.0005) &&
      close_to(span(anchored.y) / span(centered.y), 1.0 / 1.05, 0.0005) &&
      std::abs(anchored_x - anchor_x) <= 0.5 &&
      std::abs(anchored_y - anchor_y) <= 0.5;
  if (!ctrl_zoom_qualified)
    std::fprintf(stderr,
                 "Ctrl anchor: capture=%d scale ratios x=%.9f y=%.9f, "
                 "mapped=(%.3f, %.3f), target=(%.3f, %.3f), error=(%.3f, "
                 "%.3f)\n",
                 captured_anchor,
                 captured_anchor ? span(anchored.x) / span(centered.x) : 0.0,
                 captured_anchor ? span(anchored.y) / span(centered.y) : 0.0,
                 anchored_x, anchored_y, anchor_x, anchor_y,
                 captured_anchor ? anchored_x - anchor_x : 0.0,
                 captured_anchor ? anchored_y - anchor_y : 0.0);
  if (!expect(ctrl_zoom_qualified,
              "zooms both axes once with no fallback and at most 0.5 px anchor error"))
    return false;

  if (!expect(scroll_input(static_cast<float>(anchor_x),
                           static_cast<float>(anchor_y),
                           PLAINROOT_UI_MODIFIER_CONTROL, 5.0F, 0.0F) &&
                  layout_and_read(),
              "dispatches a horizontal Ctrl scroll over the plot"))
    return false;
  GraphSnapshot horizontal{};
  if (!capture_graph(view, *nodes, &horizontal) ||
      !expect(close_to(span(horizontal.x), span(anchored.x), 0.000001) &&
                  close_to(span(horizontal.y), span(anchored.y), 0.000001),
              "leaves both graph axes unchanged for horizontal Ctrl scrolling"))
    return false;

  const auto* selection_before_drag = find_selection(*nodes);
  if (!expect(selection_before_drag != nullptr,
              "retains the primary-pointer sample selection before drag"))
    return false;
  const std::string selection_name = selection_before_drag->name;
  GraphSnapshot before_primary_drag{};
  if (!capture_graph(view, *nodes, &before_primary_drag))
    return expect(false, "captures the graph before primary drag");
  const double drag_x = before_primary_drag.plot.x +
                        before_primary_drag.plot.width * 0.5;
  const double drag_y = before_primary_drag.plot.y +
                        before_primary_drag.plot.height * 0.5;
  double drag_world_x = 0.0;
  double drag_world_y = 0.0;
  if (!world_at_point(before_primary_drag, drag_x, drag_y, &drag_world_x,
                      &drag_world_y) ||
      !expect(pointer(PLAINROOT_UI_EVENT_POINTER_DOWN, drag_x, drag_y) &&
                  pointer(PLAINROOT_UI_EVENT_POINTER_MOVE, drag_x + 18.0,
                          drag_y + 9.0) &&
                  pointer(PLAINROOT_UI_EVENT_POINTER_UP, drag_x + 18.0,
                          drag_y + 9.0) &&
                  layout_and_read(),
              "preserves primary-button graph drag dispatch"))
    return false;
  GraphSnapshot after_primary_drag{};
  double dragged_x = 0.0;
  double dragged_y = 0.0;
  const bool primary_state_captured =
      capture_graph(view, *nodes, &after_primary_drag) &&
      map_world_point(after_primary_drag, drag_world_x, drag_world_y,
                      &dragged_x, &dragged_y);
  const auto series_label = [](std::string_view label) {
    const auto start = label.rfind("(function ");
    return start == std::string_view::npos ? std::string_view{} :
                                             label.substr(start);
  };
  const auto* selection_after_drag = find_selection(*nodes);
  const bool primary_selection_preserved =
      selection_after_drag != nullptr &&
      !series_label(selection_name).empty() &&
      series_label(selection_after_drag->name) == series_label(selection_name);
  const bool primary_drag_qualified =
      primary_state_captured &&
      close_to(dragged_x - drag_x, 18.0, 0.5) &&
      close_to(dragged_y - drag_y, 9.0, 0.5) &&
      primary_selection_preserved;
  if (!primary_drag_qualified)
    std::fprintf(stderr,
                 "primary drag: captured=%d pixel delta=(%.3f, %.3f), "
                 "selection series preserved=%d\n",
                 primary_state_captured, dragged_x - drag_x,
                 dragged_y - drag_y, primary_selection_preserved);
  if (!expect(primary_drag_qualified,
              "moves the view by the primary drag delta without changing selection"))
    return false;

  GraphSnapshot before_middle{};
  if (!capture_graph(view, *nodes, &before_middle))
    return expect(false, "captures the graph before middle-button input");
  // Stable measured gutters can keep the primary drag inside the old cache,
  // whereas the prior dynamic gutter triggered a margin refresh. Establish
  // the original cached-pan precondition with ordinary named navigation so
  // the existing exact middle-selection oracle still tests the same case.
  if (!plainroot::calculator::CalculatorGraphViewTestAccess::cached_middle_delta(*view,before_middle.plot.width)) {
    const auto key = [&](std::uint32_t value) {
      plainroot_ui_event_v1 event{};
      event.struct_size=sizeof(event);
      event.type=PLAINROOT_UI_EVENT_KEY_DOWN;
      event.key=value;event.modifiers=PLAINROOT_UI_MODIFIER_SHIFT;
      std::uint8_t handled=0;
      return plainroot_ui_context_handle_event_v2(context,&event,&handled)==PLAINROOT_UI_RESULT_OK&&handled;
    };
    for(int n=0;n<3;++n)if(!key(PLAINROOT_UI_KEY_RIGHT))return false;
    for(int n=0;n<3;++n)if(!key(PLAINROOT_UI_KEY_LEFT))return false;
    if(!layout_and_read()||!capture_graph(view,*nodes,&before_middle)||
        !expect(plainroot::calculator::CalculatorGraphViewTestAccess::cached_middle_delta(*view,before_middle.plot.width),
            "ordinary navigation establishes cached middle-delta precondition"))return false;
  }
  const auto* selected_before_middle = find_selection(*nodes);
  if (!expect(selected_before_middle != nullptr,
              "retains a sample selection before middle input"))
    return false;
  const std::string middle_selection_name = selected_before_middle->name;
  const double middle_x = before_middle.plot.x + before_middle.plot.width * 0.5;
  const double middle_y = before_middle.plot.y + before_middle.plot.height * 0.5;
  double middle_world_x = 0.0;
  double middle_world_y = 0.0;
  if (!world_at_point(before_middle, middle_x, middle_y, &middle_world_x,
                      &middle_world_y))
    return expect(false, "inverts the middle-button anchor");
  std::uint8_t delivered = 0;
  if (!expect(middle(PLAINROOT_UI_MIDDLE_BEGIN, middle_x, middle_y,
                     &delivered) && delivered,
              "begins middle-button view ownership inside the plot"))
    return false;
  delivered = 0;
  if (!expect(middle(PLAINROOT_UI_MIDDLE_UPDATE, middle_x + 10.0,
                     middle_y + 5.0, &delivered) && delivered,
              "updates the middle-button preview"))
    return false;
  if (!expect(pointer(PLAINROOT_UI_EVENT_POINTER_DOWN, middle_x + 48.0,
                      middle_y + 32.0) &&
                  pointer(PLAINROOT_UI_EVENT_POINTER_MOVE, middle_x + 66.0,
                          middle_y + 41.0) &&
                  pointer(PLAINROOT_UI_EVENT_POINTER_UP, middle_x + 66.0,
                          middle_y + 41.0),
              "keeps primary input from taking ownership during middle preview"))
    return false;
  delivered = 0;
  if (!expect(middle(PLAINROOT_UI_MIDDLE_UPDATE, middle_x + 31.0,
                     middle_y + 17.0, &delivered) && delivered &&
                  layout_and_read(),
              "uses the final pointer position for the preview"))
    return false;
  GraphSnapshot preview{};
  double preview_x = 0.0;
  double preview_y = 0.0;
  const bool preview_captured =
      capture_graph(view, *nodes, &preview) &&
      map_world_point(preview, middle_world_x, middle_world_y, &preview_x,
                      &preview_y);
  const auto* selection_during_preview = find_selection(*nodes);
  const bool preview_selection_preserved =
      selection_during_preview != nullptr &&
      selection_during_preview->name == middle_selection_name;
  const bool preview_qualified =
      preview_captured && close_to(preview_x - middle_x, 31.0, 0.5) &&
      close_to(preview_y - middle_y, 17.0, 0.5) &&
      preview_selection_preserved;
  if (!preview_qualified)
    std::fprintf(stderr,
                 "middle preview: captured=%d delta=(%.3f, %.3f), "
                 "selection preserved=%d\n",
                 preview_captured, preview_x - middle_x,
                 preview_y - middle_y, preview_selection_preserved);
  if (!expect(preview_qualified,
              "previews total middle delta without mutating sample selection"))
    return false;

  plainroot_ui_event_v1 focus_lost{};
  focus_lost.struct_size = sizeof(focus_lost);
  focus_lost.type = PLAINROOT_UI_EVENT_FOCUS_LOST;
  std::uint8_t focus_handled = 0;
  if (!expect(plainroot_ui_context_handle_event_v2(context, &focus_lost,
                                                   &focus_handled) ==
                      PLAINROOT_UI_RESULT_OK &&
                  layout_and_read(),
              "delivers focus loss while a middle interaction is active"))
    return false;
  GraphSnapshot canceled{};
  double canceled_x = 0.0;
  double canceled_y = 0.0;
  if (!capture_graph(view, *nodes, &canceled) ||
      !map_world_point(canceled, middle_world_x, middle_world_y, &canceled_x,
                       &canceled_y) ||
      !expect(close_to(canceled_x, middle_x, 0.5) &&
                  close_to(canceled_y, middle_y, 0.5) &&
                  find_selection(*nodes) != nullptr &&
                  find_selection(*nodes)->name == middle_selection_name,
              "restores the baseline view and selection on loss-first cancel"))
    return false;
  delivered = 0;
  if (!expect(middle(PLAINROOT_UI_MIDDLE_UPDATE, middle_x + 80.0,
                     middle_y + 45.0, &delivered) && delivered == 0 &&
                  layout_and_read(),
              "ignores late middle updates after cancellation"))
    return false;
  GraphSnapshot late{};
  double late_x = 0.0;
  double late_y = 0.0;
  if (!capture_graph(view, *nodes, &late) ||
      !map_world_point(late, middle_world_x, middle_world_y, &late_x, &late_y) ||
      !expect(close_to(late_x, middle_x, 0.5) &&
                  close_to(late_y, middle_y, 0.5),
              "keeps late canceled input from editing the graph"))
    return false;

  delivered = 0;
  if (!expect(middle(PLAINROOT_UI_MIDDLE_BEGIN, middle_x, middle_y,
                     &delivered) && delivered,
              "starts a fresh middle interaction after cancellation"))
    return false;
  delivered = 0;
  if (!expect(middle(PLAINROOT_UI_MIDDLE_UPDATE, middle_x + 31.0,
                     middle_y + 17.0, &delivered) && delivered &&
                  layout_and_read(),
              "previews the middle delta before commit"))
    return false;
  GraphSnapshot final_preview{};
  if (!capture_graph(view, *nodes, &final_preview))
    return expect(false, "captures middle preview before release");
  delivered = 0;
  if (!expect(middle(PLAINROOT_UI_MIDDLE_END, middle_x + 31.0,
                     middle_y + 17.0, &delivered) && delivered &&
                  layout_and_read(),
              "commits one effective middle delta on release"))
    return false;
  GraphSnapshot committed{};
  if (!capture_graph(view, *nodes, &committed)) return false;
  if (!expect(close_to(committed.x.domain_min, final_preview.x.domain_min,
                       std::abs(span(final_preview.x)) * 1.0e-10) &&
                  close_to(committed.x.domain_max, final_preview.x.domain_max,
                           std::abs(span(final_preview.x)) * 1.0e-10) &&
                  close_to(committed.y.domain_min, final_preview.y.domain_min,
                           std::abs(span(final_preview.y)) * 1.0e-10) &&
                  close_to(committed.y.domain_max, final_preview.y.domain_max,
                           std::abs(span(final_preview.y)) * 1.0e-10) &&
                  find_selection(*nodes) != nullptr &&
                  find_selection(*nodes)->name == middle_selection_name,
              "commits the rendered preview once without changing selection"))
    return false;
  delivered = 0;
  if (!expect(middle(PLAINROOT_UI_MIDDLE_CANCEL, middle_x + 31.0,
                     middle_y + 17.0, &delivered) && delivered == 0 &&
                  layout_and_read(),
              "does not cancel a release that already committed"))
    return false;
  GraphSnapshot release_then_cancel{};
  if (!capture_graph(view, *nodes, &release_then_cancel) ||
      !expect(close_to(release_then_cancel.x.domain_min,
                       committed.x.domain_min,
                       std::abs(span(committed.x)) * 1.0e-10) &&
                  close_to(release_then_cancel.y.domain_min,
                           committed.y.domain_min,
                           std::abs(span(committed.y)) * 1.0e-10),
              "preserves the documented release-before-cancel limitation"))
    return false;
  delivered = 0;
  if (!expect(middle(PLAINROOT_UI_MIDDLE_END, middle_x + 31.0,
                     middle_y + 17.0, &delivered) && delivered == 0 &&
                  layout_and_read(),
              "ignores a duplicate release after commit"))
    return false;

  return true;
}

bool scaled_contextual_anchor(plainroot_ui_context* context,
                              CalculatorGraphView* view,
                              std::vector<AccessibleNode>* nodes,
                              const std::array<float, 4>& viewport) {
  if (!layout_at(context, viewport, nodes)) return expect(false, "scaled chart layout");
  auto* commands = plainroot_render_command_list_v2_create();
  if (commands == nullptr) return false;
  const auto emitted = plainroot_ui_context_emit_v1(context, commands);
  plainroot_render_command_list_v2_destroy(commands);
  if (emitted != PLAINROOT_UI_RESULT_OK) return expect(false, "scaled chart emission");
  GraphSnapshot before{};
  if (!capture_graph(view, *nodes, &before)) return expect(false, "scaled initial snapshot");
  const auto x = before.plot.x + .73 * before.plot.width;
  const auto y = before.plot.y + .36 * before.plot.height;
  double wx=0.0, wy=0.0;
  if (!world_at_point(before, x, y, &wx, &wy)) return expect(false, "scaled invert");
  plainroot_ui_scroll_input_v1 event{};
  event.struct_size = sizeof(event);
  event.modifiers = PLAINROOT_UI_MODIFIER_CONTROL;
  event.x = x;
  event.y = y;
  event.delta_y = 5.0F;
  if (plainroot_ui_context_handle_scroll_v2(context, &event) != PLAINROOT_UI_RESULT_OK ||
      !layout_at(context, viewport, nodes))
    return expect(false, "scaled scroll dispatch/layout");
  GraphSnapshot after{};
  double px=0.0, py=0.0;
  if (!capture_graph(view, *nodes, &after) || !map_world_point(after, wx, wy, &px, &py)) return expect(false, "scaled post snapshot");
  const auto x_factor = (after.x.domain_max - after.x.domain_min) /
                        (before.x.domain_max - before.x.domain_min);
  const auto y_factor = (after.y.domain_max - after.y.domain_min) /
                        (before.y.domain_max - before.y.domain_min);
  const bool passed = std::abs(px - x) <= 0.5 && std::abs(py - y) <= 0.5 &&
                      std::abs(x_factor - 1.0 / 1.05) <= 1e-8 &&
                      std::abs(y_factor - 1.0 / 1.05) <= 1e-8;
  if (!passed)
    std::fprintf(stderr, "scaled Ctrl zoom: pixel errors %.6f %.6f ratios %.9f %.9f\n",
                 px - x, py - y, x_factor, y_factor);
  return expect(passed, "scaled text Ctrl zoom preserves rendered anchor");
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
        command.layout == nullptr || command.base.x < bounds.x ||
        command.base.x >= bounds.x + bounds.width || command.base.y < bounds.y ||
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
                 chart->bounds.height < 240.0F) {
        std::fprintf(stderr,
                     "calculator graph view: chart bounds at width %.0f are %.1f x %.1f\n",
                     viewport.width, chart->bounds.width,
                     chart->bounds.height);
      }
      if (!expect(chart != nullptr && chart->bounds.width >= 250.0F &&
                      chart->bounds.height >= 240.0F,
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

    if (!rtl && !test_combined_graph_input(context, scroll, &view, &nodes))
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
        !chart_text_respects_theme(context, {0.0F, 0.0F, 736.0F, 940.0F}, 21.0F) ||
        (!rtl && !scaled_contextual_anchor(context, &view, &nodes, {0.0F,0.0F,736.0F,940.0F})))
      return false;
    large_text.font_size = 32.0F;
    if (plainroot_ui_context_set_theme_v1(context, &large_text) != PLAINROOT_UI_RESULT_OK ||
        !chart_text_respects_theme(context, {0.0F, 0.0F, 358.0F, 760.0F}, 24.0F) ||
        !chart_text_respects_theme(context, {0.0F, 0.0F, 1334.0F, 680.0F}, 28.0F) ||
        (!rtl && !scaled_contextual_anchor(context, &view, &nodes, {0.0F,0.0F,1334.0F,940.0F})))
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

  if (!expect(activate(find_named(nodes,"Functions")) && layout_at(ui.context(),viewport,&nodes), "explicitly disclose function editor")) return false;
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
  if (!plainroot::calculator::CalculatorGraphViewTestAccess::disclose(view))return false;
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

using plainroot::calculator::CalculatorUiTestAccess;
using plainroot::calculator::CalculatorGraphViewTestAccess;

std::string translated(const char* text) {
  return plainroot_i18n_gettext_v1("plainroot-calculator", text);
}

bool focused(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return widget != nullptr &&
      plainroot_ui_widget_accessibility_v1(widget, &info) ==
          PLAINROOT_UI_RESULT_OK &&
      (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0;
}

bool focus_node(const AccessibleNode* node) {
  return node != nullptr && plainroot_ui_widget_accessibility_perform_action_v1(
      const_cast<plainroot_ui_widget*>(node->widget),
      PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK;
}

void send_shortcut(CalculatorUi& ui, const char* action) {
  CalculatorUi::keyboard_shortcut(&ui, nullptr, nullptr, action);
}

void send_key(CalculatorUi& ui, std::uint32_t key) {
  plainroot_ui_event_v1 event{};
  event.struct_size = sizeof(event);
  event.type = PLAINROOT_UI_EVENT_KEY_DOWN;
  event.key = key;
  (void)plainroot_ui_context_handle_event_v1(ui.context(), &event);
}

// Preserve the original Standard/Scientific scenario IDs while driving the
// actual two-route selector and independent Scientific activation control.
bool matches_route(const CalculatorUi& ui, int scenario) {
  return scenario == 2 ? CalculatorUiTestAccess::workspace(ui) == 2 :
      CalculatorUiTestAccess::workspace(ui) == 0 &&
      CalculatorUiTestAccess::scientific_enabled(ui) == (scenario == 1);
}

bool switch_to(CalculatorUi& ui, const char* name,
               const std::array<float, 4>& viewport,
               std::vector<AccessibleNode>* nodes) {
  const bool graph = std::string_view(name) == "Graph";
  const bool scientific = std::string_view(name) == "Scientific";
  const bool previous_activation = CalculatorUiTestAccess::scientific_enabled(ui);
  if (!expect(layout_at(ui.context(), viewport, nodes), "layout before route")) return false;
  const auto* selector=find_named(*nodes, translated("Calculator workspace"));
  if (!expect(selector != nullptr && focus_node(selector), "focus selector before route") ||
      !expect(layout_at(ui.context(), viewport, nodes), "layout focused selector") ||
      !expect(activate(find_named(*nodes, translated("Calculator workspace"))), "open selector") ||
      !expect(layout_at(ui.context(), viewport, nodes), "layout open selector") ||
      !expect(find_named_role(*nodes, translated("Scientific"), PLAINROOT_UI_WIDGET_LIST_BOX_OPTION)==nullptr,
              "Scientific is absent from the view selector")) return false;
  const auto* choice = find_named_role(*nodes, translated(graph ? "Graph" : "Standard"),
                                        PLAINROOT_UI_WIDGET_LIST_BOX_OPTION);
  if (!expect(activate(choice), "activate route option") ||
      !expect(layout_at(ui.context(), viewport, nodes), "land in route")) return false;
  if (graph) return expect(CalculatorUiTestAccess::scientific_enabled(ui)==previous_activation &&
                           matches_route(ui,2), "Graph retains extension activation");
  if (CalculatorUiTestAccess::scientific_enabled(ui) != scientific) {
    if (!expect(activate(find_named(*nodes,translated("Scientific controls"))), "activate Scientific chip") ||
        !layout_at(ui.context(),viewport,nodes)) return false;
  }
  return expect(matches_route(ui,scientific ? 1 : 0), "ordinary view and extension state");
}

bool finish_sheet(CalculatorUi& ui) {
  for (int n = 0; n < 300 && CalculatorUiTestAccess::history_open(ui); ++n) {
    uint32_t redraw = 0, active = 0;
    if (plainroot_ui_context_advance_animations_v1(ui.context(), 0.016F, &redraw,
                                                &active) !=
        PLAINROOT_UI_RESULT_OK) return false;
  }
  return !CalculatorUiTestAccess::history_open(ui);
}

bool keypad_geometry(const std::vector<AccessibleNode>& nodes,
                     float width, bool scientific, float font_size) {
  const auto* first = find_named(nodes, "7");
  const auto* second = find_named(nodes, "8");
  const auto* third = find_named(nodes, "9");
  const auto* divide = find_named(nodes, translated("Multiply"));
  const auto* final = find_named(nodes, translated("Calculate"));
  if (!first || !second || !third || !divide || !final) return false;
  const float left = first->bounds.x;
  const float right = divide->bounds.x + divide->bounds.width;
  if (!expect(first->bounds.width >= 1 && second->bounds.x > left &&
                  third->bounds.x > second->bounds.x &&
                  divide->bounds.x > third->bounds.x &&
                  std::abs(first->bounds.y - divide->bounds.y) < 0.5F &&
                  final->bounds.y > first->bounds.y && left >= -0.5F &&
                  right <= width + 0.5F,
              "four-column arithmetic keypad, stable order and horizontal bounds"))
    return false;
  if (!scientific)
    return expect(right - left <= 480.5F, "Standard useful width <=480");
  const auto* sine = find_named(nodes, translated("Sine"));
  const auto* tan = find_named(nodes, translated("Tangent"));
  if (!sine || !tan) return false;
  const bool stacked = sine->bounds.y < first->bounds.y - 180.0F;
  if (!expect(width >= 680.0F || stacked, "Scientific stacks under expanded floor"))
    return false;
  if (font_size == 16 && width >= 768)
    if (!expect(!stacked, "normal-text wide Scientific banks fit side by side"))
      return false;
  const float min_x = std::min(left, sine->bounds.x);
  const float max_x = std::max(right, sine->bounds.x + sine->bounds.width);
  return expect(max_x - min_x <= 976.5F, "Scientific useful content <=976");
}

bool test_history_limit(const char* language) {
  CalculatorEngine engine;
  CalculatorUi ui;
  std::string error;
  if (!engine.initialize(&error) || !ui.initialize({}, language, &engine, &error))
    return false;
  const std::array<float,4> viewport{0,0,390,844};
  std::vector<AccessibleNode> nodes;
  ui.on_window_resize(viewport[2]);
  if (!layout_at(ui.context(), viewport, &nodes) ||
      !CalculatorUiTestAccess::show_sheet(ui) ||
      !layout_at(ui.context(), viewport, &nodes)) return false;
  std::vector<AccessibleNode> sheet;
  collect_accessible_nodes(CalculatorUiTestAccess::history(ui),&sheet);
  if (!expect(find_named(sheet,translated("No calculations yet.")) != nullptr,
              "actual empty History presentation") ||
      plainroot_ui_context_dismiss_modal_immediately_v1(ui.context()) !=
          PLAINROOT_UI_RESULT_OK ||
      CalculatorUiTestAccess::history_open(ui)) return false;
  for (int value=1; value<=13; ++value) {
    send_shortcut(ui,"clear-escape");
    for (char digit : std::to_string(value)) {
      const auto action="insert-"+std::to_string(static_cast<int>(digit))+"-0";
      send_shortcut(ui,action.c_str());
    }
    send_shortcut(ui,"calculate-enter");
  }
  const auto state=CalculatorUiTestAccess::state(ui);
  if (!expect(CalculatorUiTestAccess::history_size(ui)==12,
              "original maximum 12 History rows")) return false;
  for (int index=0; index<12; ++index) {
    const auto value=std::to_string(13-index);
    std::string expected_result;
    if (!engine.evaluate(value, &expected_result, &error) ||
        !expect(state[6+2*index]==value && state[7+2*index]==expected_result,
                "History retains latest twelve evaluations and unchanged engine results in order")) {
      std::fprintf(stderr, "expected %s -> %s, actual %s -> %s\n",
                   value.c_str(), expected_result.c_str(),
                   state[6+2*index].c_str(),state[7+2*index].c_str());
      return false;
    }
  }
  // Leave the real detached content active when the owner context is
  // destroyed, exercising the lifetime boundary without opening a window.
  if (!expect(CalculatorUiTestAccess::show_sheet(ui),
              "History remains owned through parent context destruction") ||
      !layout_at(ui.context(), viewport, &nodes)) return false;
  std::printf("HISTORY_LIMIT\t%s\tempty_and_13_evaluations\tPASS\n",language);
  return true;
}

bool test_composition(const char* language) {
  if (!test_history_limit(language)) return false;
  constexpr std::array<std::array<float, 4>,4> viewports{{
      {0,0,360,520}, {0,0,390,844}, {0,0,768,1024}, {0,0,1366,768}}};
  const char* routes[]{"Standard", "Scientific", "Graph"};
  int ordinal = 0;
  for (auto color : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK}) {
    for (float font : {16.0F, 24.0F, 32.0F}) {
      for (const auto& viewport : viewports) {
        CalculatorEngine engine;
        CalculatorUi ui;
        std::string error;
        if (!expect(engine.initialize(&error) &&
                        ui.initialize({}, language, &engine, &error),
                    "creates Calculator composition context")) return false;
        plainroot_ui_theme_v5 theme{};
        theme.struct_size = sizeof(theme);
        if (plainroot_ui_theme_default_v5(color, &theme) != PLAINROOT_UI_RESULT_OK)
          return false;
        theme.base.base.base.base.font_size = font;
        if (plainroot_ui_context_set_theme_v5(ui.context(), &theme) !=
            PLAINROOT_UI_RESULT_OK) return false;
        ui.on_window_resize(viewport[2]);
        std::vector<AccessibleNode> nodes;
        if (!layout_at(ui.context(), viewport, &nodes)) return false;

        // Initial empty history and actual arithmetic actions.
        if (!expect(CalculatorUiTestAccess::history_size(ui) == 0,
                    "fresh history empty")) return false;
        for (const char* action : {"insert-49-0", "insert-50-0", "insert-56-0",
                                   "insert-42-0", "insert-52-0", "insert-46-0",
                                   "insert-53-0", "calculate-enter"})
          send_shortcut(ui, action);
        if (!expect(CalculatorUiTestAccess::state(ui)[0]=="128*4.5" &&
                        CalculatorUiTestAccess::state(ui)[1]=="576" &&
                        CalculatorUiTestAccess::history_size(ui)==1,
                    "original 128*4.5 result and history")) return false;
        CalculatorUiTestAccess::store_memory(ui);
        if (!expect(CalculatorUiTestAccess::state(ui)[2]=="576",
                    "stores actual evaluated value through Memory action")) return false;
        const auto calculation = CalculatorUiTestAccess::state(ui);
        const auto* old_key = find_named(nodes, "7");
        const auto* key_widget = old_key ? old_key->widget : nullptr;
        const int history_origin = ordinal % 3;
        for (int route=0; route<3; ++route) {
          if (!switch_to(ui, routes[route], viewport, &nodes)) {
            std::fprintf(stderr, "route failed %s\n", routes[route]);
            return false;
          }
          if (!expect(matches_route(ui,route) &&
                          CalculatorUiTestAccess::state(ui)==calculation &&
                          find_named(nodes, translated("History"))!=nullptr,
                      "correct route and common calculation state")) return false;
          if (route < 2) {
            const auto* key = find_named(nodes, "7");
            if (!expect(key != nullptr && key->widget==key_widget,
                        "stable arithmetic subtree") ||
                !keypad_geometry(nodes, viewport[2], route==1, font))
              return false;
          } else {
            if (!expect(find_named(nodes, translated("Function plot"))!=nullptr,
                        "Graph plot exists")) return false;
            auto& graph = CalculatorUiTestAccess::graph(ui);
            if (plainroot_ui_widget_set_text_v1(
                    CalculatorGraphViewTestAccess::field(graph,0),"sin(x)",6)!=
                    PLAINROOT_UI_RESULT_OK ||
                !activate(find_named(nodes, translated("Add function"))) ||
                !layout_at(ui.context(), viewport, &nodes) ||
                plainroot_ui_widget_set_text_v1(
                    CalculatorGraphViewTestAccess::field(graph,1),"cos(x)",6)!=
                    PLAINROOT_UI_RESULT_OK ||
                !activate(find_named(nodes, translated("Plot"))) ||
                !layout_at(ui.context(), viewport, &nodes)) return false;
            // Existing graph rendering and input oracle remains independent.
            if (!focus_node(find_named(nodes, translated("Function plot"))) ||
                !layout_at(ui.context(), viewport, &nodes)) return false;
            (void)emit_series_color_count(ui.context());
            // The chart can extend outside a compact scroll viewport. The
            // unchanged graph suite independently verifies rendered colors.
            // Here the oracle concerns the retained actual sample identity.
            send_key(ui, PLAINROOT_UI_KEY_RIGHT);
            if (!expect(CalculatorGraphViewTestAccess::selected(graph) != 0,
                        "actual graph sample selected")) return false;
          }
          const auto* resize_focus = find_named(nodes, route == 2
              ? translated("Function plot") : "7");
          if (!expect(focus_node(resize_focus), "eligible workspace focus before resize"))
            return false;
          const auto* focused_widget = resize_focus->widget;
          const auto before_resize = CalculatorUiTestAccess::state(ui);
          ui.on_window_resize(1366);
          if (!layout_at(ui.context(), {0,0,1366,768}, &nodes)) return false;
          ui.on_window_resize(viewport[2]);
          if (!layout_at(ui.context(), viewport, &nodes) ||
              !expect(CalculatorUiTestAccess::state(ui)==before_resize &&
                          matches_route(ui,route) &&
                          focused(focused_widget),
                      "resize preserves state, route and eligible focus")) return false;
          std::printf("WORKSPACE\t%s\t%d\t%.0f\t%.0fx%.0f\t%s\tPASS\n",
                      language, color, font, viewport[2], viewport[3], routes[route]);
        }

        // Establish the frozen origin and inspect the actual detached body.
        if (!switch_to(ui, routes[history_origin], viewport, &nodes)) return false;
        const auto baseline = CalculatorUiTestAccess::state(ui);
        const auto graph = CalculatorGraphViewTestAccess::fingerprint(
            CalculatorUiTestAccess::graph(ui));
        const auto* history_action = find_named(nodes, translated("History"));
        if (!expect(focus_node(history_action), "focus History before sheet")) return false;
        const auto* origin = history_action->widget;
        auto* body = CalculatorUiTestAccess::history(ui);
        for (int open=0; open<2; ++open) {
          // Exercise both actual exit-motion and reduced-motion dismissal.
          auto modal_theme = theme;
          modal_theme.base.base.base.base.reduced_motion = open == 1;
          if (plainroot_ui_context_set_theme_v5(ui.context(), &modal_theme) !=
              PLAINROOT_UI_RESULT_OK) return false;
          if (!expect(CalculatorUiTestAccess::show_sheet(ui),
                      "real detached History UI sheet opens") ||
              !layout_at(ui.context(), viewport, &nodes)) return false;
          std::vector<AccessibleNode> sheet;
          collect_accessible_nodes(body, &sheet);
          if (!expect(find_named(sheet, translated("Close History"))!=nullptr &&
                          find_named(sheet,"128*4.5")!=nullptr &&
                          find_named(sheet,"576")!=nullptr &&
                          !CalculatorUiTestAccess::show_sheet(ui),
                      "read-only complete History row, close action, duplicate modal rejected"))
            return false;
          for (const char* action : {"insert-55-0","calculate-enter",
                                     "calculate-ctrl-enter","erase-backspace",
                                     "erase-delete","clear-escape","clear-ctrl-l"})
            send_shortcut(ui, action);
          ui.on_window_resize(1366);
          if (!layout_at(ui.context(),{0,0,1366,768},&nodes)) return false;
          ui.on_window_resize(viewport[2]);
          if (!layout_at(ui.context(),viewport,&nodes)) return false;
          // Refresh the active theme while preserving the same content,
          // state, and motion policy.
          plainroot_ui_theme_v5 refreshed{};
          refreshed.struct_size = sizeof(refreshed);
          if (plainroot_ui_theme_default_v5(
                  color == PLAINROOT_UI_THEME_LIGHT ? PLAINROOT_UI_THEME_DARK
                                                  : PLAINROOT_UI_THEME_LIGHT,
                  &refreshed) != PLAINROOT_UI_RESULT_OK) return false;
          refreshed.base.base.base.base.font_size = font;
          refreshed.base.base.base.base.reduced_motion = open == 1;
          if (plainroot_ui_context_set_theme_v5(ui.context(), &refreshed) !=
                  PLAINROOT_UI_RESULT_OK ||
              !layout_at(ui.context(),viewport,&nodes) ||
              !expect(CalculatorUiTestAccess::state(ui)==baseline &&
                          CalculatorUiTestAccess::history(ui)==body,
                      "active theme refresh preserves model and detached body")) return false;
          // Request animated dismissal via the existing keyboard modal path;
          // guard remains set until its actual completed callback.
          for (int frame=0; frame<120; ++frame) {
            uint32_t redraw=0, active=0;
            if (plainroot_ui_context_advance_animations_v1(ui.context(),0.016F,&redraw,&active)
                != PLAINROOT_UI_RESULT_OK) return false;
            if (!active) break;
          }
          send_key(ui, PLAINROOT_UI_KEY_ESCAPE);
          // Verify which lifecycle actually occurred before exercising the
          // exit-motion guard. Reduced motion completes synchronously.
          if (!expect(CalculatorUiTestAccess::history_open(ui)==(open==0),
                      "animated dismissal remains guarded; reduced motion completes"))
            return false;
          if (CalculatorUiTestAccess::history_open(ui)) {
            send_shortcut(ui,"insert-57-0");
            send_shortcut(ui,"calculate-enter");
          }
          if (!expect(CalculatorUiTestAccess::state(ui)==baseline,
                      "active/dismissing modal suppresses mutation") ||
              !finish_sheet(ui) || !layout_at(ui.context(),viewport,&nodes) ||
              !expect(focused(origin) &&
                          CalculatorUiTestAccess::state(ui)==baseline &&
                          matches_route(ui,history_origin) &&
                          CalculatorGraphViewTestAccess::fingerprint(
                              CalculatorUiTestAccess::graph(ui))==graph &&
                          CalculatorUiTestAccess::history(ui)==body,
                      "same history subtree, focus restored, math and graph preserved"))
            return false;
        }
        std::printf("HISTORY\t%s\t%d\t%.0f\t%.0fx%.0f\t%s\tPASS\n",
                    language,color,font,viewport[2],viewport[3],routes[history_origin]);
        ++ordinal;
      }
    }
  }
  return true;
}

// The admitted DC2 oracle is independent of the Calculator key specifications.
struct ExpectedFace { const char* face; const char* name; };
constexpr ExpectedFace basic_faces[] = {
    {"AC","Clear expression"},{"⌫","Delete last character"},{"%","Percent"},{"÷","Divide"},
    {"7","7"},{"8","8"},{"9","9"},{"×","Multiply"},
    {"4","4"},{"5","5"},{"6","6"},{"−","Subtract"},
    {"1","1"},{"2","2"},{"3","3"},{"+","Add"},
    {"±","Change sign"},{"0","0"},{".","Decimal point"},{"=","Calculate"}};
constexpr ExpectedFace scientific_faces[] = {
    {"(","Open parenthesis"},{")","Close parenthesis"},{"sin","Sine"},{"cos","Cosine"},
    {"tan","Tangent"},{"asin","Inverse sine"},{"acos","Inverse cosine"},{"atan","Inverse tangent"},
    {"ln","Natural logarithm"},{"log","Common logarithm"},{"√","Square root"},{"x²","Square"},
    {"xʸ","Power"},{"1/x","Reciprocal"},{"π","Pi"},{"e","Euler's number"},
    {"!","Factorial"},{"%","Percent"},{"abs","Absolute value"},{"exp","Exponential"}};

std::string text_value(const plainroot_ui_widget* widget) {
  plainroot_ui_accessible_details_v1 detail{};
  detail.struct_size = sizeof(detail);
  if (plainroot_ui_widget_accessible_details_v1(widget, &detail) != PLAINROOT_UI_RESULT_OK)
    return {};
  return std::string(detail.text_utf8, detail.text_length);
}

bool text_ink_fits(plainroot_ui_context* context, const plainroot_ui_widget* widget,
                   std::string_view expected, float font_size) {
  plainroot_ui_rect_v1 bounds{}; bounds.struct_size=sizeof(bounds);
  if (plainroot_ui_widget_visual_bounds_v1(widget,&bounds)!=PLAINROOT_UI_RESULT_OK)
    return false;
  auto commands = std::unique_ptr<plainroot_render_command_list_v2,
      decltype(&plainroot_render_command_list_v2_destroy)>(
      plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
  if (!commands || plainroot_ui_context_emit_v1(context,commands.get())!=PLAINROOT_UI_RESULT_OK)
    return false;
  for (std::size_t i=0;i<plainroot_render_command_list_v2_count(commands.get());++i) {
    plainroot_render_command_v2 c{}; c.struct_size=sizeof(c);
    if (!plainroot_render_command_list_v2_get(commands.get(),i,&c) ||
        c.base.type!=PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT || !c.layout) continue;
    if (c.base.x < bounds.x-0.1F || c.base.y < bounds.y-0.1F ||
        c.base.x >= bounds.x+bounds.width || c.base.y >= bounds.y+bounds.height) continue;
    std::uint32_t n=0;
    const char* text=plainroot_render_text_layout_utf8(c.layout,&n);
    if (!text || std::string_view(text,n)!=expected) continue;
    plainroot_render_text_metrics_v1 m{};m.struct_size=sizeof(m);
    if (!plainroot_render_text_layout_metrics_v1(c.layout,&m) || !has_no_missing_glyphs(c.layout)) continue;
    const float left=c.base.x+m.ink_x, top=c.base.y+m.ink_y;
    const float right=left+m.ink_width, bottom=top+m.ink_height;
    const bool widget_fit=left>=bounds.x-0.1F && right<=bounds.x+bounds.width+0.1F &&
        top>=bounds.y-0.1F && bottom<=bounds.y+bounds.height+0.1F;
    const bool clip_fit=!c.base.has_clip ||
        (left>=c.base.clip_x-0.1F && top>=c.base.clip_y-0.1F &&
         right<=c.base.clip_x+c.base.clip_width+0.1F &&
         bottom<=c.base.clip_y+c.base.clip_height+0.1F);
    if (widget_fit && clip_fit && std::abs(m.font_size-font_size)<0.1F) return true;
    std::fprintf(stderr,"ink %.*s size %g expected %g bounds %.1f %.1f %.1f %.1f ink %.1f %.1f %.1f %.1f clip %.1f %.1f %.1f %.1f\n",
        static_cast<int>(expected.size()),expected.data(),m.font_size,font_size,
        bounds.x,bounds.y,bounds.width,bounds.height,left,top,right,bottom,
        c.base.clip_x,c.base.clip_y,c.base.clip_width,c.base.clip_height);
  }
  std::fprintf(stderr,"No complete visible measured label: %.*s in %.1f×%.1f at %.1f,%.1f\n",
      static_cast<int>(expected.size()),expected.data(),bounds.width,bounds.height,bounds.x,bounds.y);
  return false;
}

bool verify_faces(CalculatorUi& ui,const std::array<float,4>& viewport,
                  const std::vector<AccessibleNode>& nodes,
                  const ExpectedFace* faces,std::size_t count,float font) {
  std::vector<const plainroot_ui_widget*> widgets;
  for (std::size_t i=0;i<count;++i) {
    const auto* node=find_named_role(nodes,translated(faces[i].name),PLAINROOT_UI_WIDGET_BUTTON);
    if (!node) {
      std::fprintf(stderr,"missing key %s\n",faces[i].name);
      return false;
    }
    widgets.push_back(node->widget);
  }
  std::vector<AccessibleNode> refreshed;
  for (std::size_t i=0;i<count;++i) {
    if (!expect(plainroot_ui_widget_accessibility_perform_action_v1(
        const_cast<plainroot_ui_widget*>(widgets[i]),PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)==
          PLAINROOT_UI_RESULT_OK, "focus each original key") ||
        !layout_at(ui.context(),viewport,&refreshed) ||
        !expect(focused(widgets[i]),"actual stable key focus") ||
        !text_ink_fits(ui.context(),widgets[i],faces[i].face,font))
      return false;
  }
  return true;
}

bool dispatch_key(CalculatorUi& ui,std::uint32_t key,std::uint32_t modifiers,
                  std::uint8_t* handled=nullptr) {
  plainroot_ui_event_v1 e{};
  e.struct_size=sizeof(e); e.type=PLAINROOT_UI_EVENT_KEY_DOWN;
  e.key=key; e.modifiers=modifiers;
  std::uint8_t result=0;
  const auto ok=plainroot_ui_context_handle_event_v2(ui.context(),&e,&result);
  if (handled) *handled=result;
  return ok==PLAINROOT_UI_RESULT_OK;
}

bool selected_value(CalculatorUi& ui,std::string_view expected) {
  const char* text=nullptr;std::uint32_t length=0;
  return plainroot_ui_context_get_selection_v1(ui.context(),&text,&length)==PLAINROOT_UI_RESULT_OK &&
      std::string_view(text,length)==expected;
}

bool advance_modal(CalculatorUi& ui) {
  for (int frame=0;frame<600;++frame) {
    // Tooltip delay uses a real monotonic clock, unlike simulated animation frames.
    if (frame==300) std::this_thread::sleep_for(std::chrono::milliseconds(550));
    std::uint32_t redraw=0,active=0;
    if (plainroot_ui_context_advance_animations_v1(ui.context(),0.016F,&redraw,&active)!=PLAINROOT_UI_RESULT_OK)
      return false;
    if (!active) return true;
  }
  return false;
}

bool inspect_payload(CalculatorUi& ui,const std::array<float,4>& viewport,
                     bool result,std::string_view expected,bool check_scroll) {
  auto* block=CalculatorUiTestAccess::inspector_block(ui,result);
  auto* text=CalculatorUiTestAccess::inspector_text(ui,result);
  std::vector<AccessibleNode> nodes;
  plainroot_ui_accessible_details_v1 detail{};detail.struct_size=sizeof(detail);
  if (!expect(plainroot_ui_widget_accessible_details_v1(text,&detail)==PLAINROOT_UI_RESULT_OK &&
              detail.has_text && !detail.editable && detail.focusable &&
              std::string_view(detail.text_utf8,detail.text_length)==expected,
              "independent read-only complete text semantics")) return false;
  plainroot_ui_rect_v1 viewport_bounds{}, content_bounds{};
  viewport_bounds.struct_size=sizeof(viewport_bounds);
  content_bounds.struct_size=sizeof(content_bounds);
  if (plainroot_ui_widget_bounds_v1(block,&viewport_bounds)!=PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_bounds_v1(text,&content_bounds)!=PLAINROOT_UI_RESULT_OK) return false;
  // The same 60-digit vector fits some wider body-scale viewports.
  // Require independent scrolling when the complete content exceeds its viewport.
  if (check_scroll && content_bounds.width>viewport_bounds.width+0.1F) {
    float before=0,y=0,after=0;
    if (!expect(plainroot_ui_widget_accessibility_perform_action_v1(block,
           PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)==PLAINROOT_UI_RESULT_OK,
           "overflowing value viewport keyboard focus") ||
        !layout_at(ui.context(),viewport,&nodes) ||
        plainroot_ui_scroll_area_get_offset_v1(block,&before,&y)!=PLAINROOT_UI_RESULT_OK ||
        !dispatch_key(ui,PLAINROOT_UI_KEY_RIGHT,0) ||
        !layout_at(ui.context(),viewport,&nodes) ||
        plainroot_ui_scroll_area_get_offset_v1(block,&after,&y)!=PLAINROOT_UI_RESULT_OK ||
        !expect(after>before,"long unbroken value scrolls horizontally by keyboard"))
      return false;
    float end=0, home=0;
    if (!dispatch_key(ui,PLAINROOT_UI_KEY_END,0) ||
        !layout_at(ui.context(),viewport,&nodes) ||
        plainroot_ui_scroll_area_get_offset_v1(block,&end,&y)!=PLAINROOT_UI_RESULT_OK ||
        !expect(end>=after,"End reaches the later horizontal extent") ||
        !dispatch_key(ui,PLAINROOT_UI_KEY_HOME,0) ||
        !layout_at(ui.context(),viewport,&nodes) ||
        plainroot_ui_scroll_area_get_offset_v1(block,&home,&y)!=PLAINROOT_UI_RESULT_OK ||
        !expect(std::abs(home)<0.1F,"Home returns to the initial horizontal extent")) return false;
  }
  if (!expect(plainroot_ui_widget_accessibility_perform_action_v1(text,
      PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)==PLAINROOT_UI_RESULT_OK,
      "complete text keyboard focus") ||
      !layout_at(ui.context(),viewport,&nodes) ||
      !dispatch_key(ui,PLAINROOT_UI_KEY_SELECT_ALL,PLAINROOT_UI_MODIFIER_CONTROL) ||
      !expect(selected_value(ui,expected),"Select all preserves exact raw UTF-8")) return false;
  std::uint8_t handled=0;
  if (!dispatch_key(ui,PLAINROOT_UI_KEY_COPY,PLAINROOT_UI_MODIFIER_CONTROL,&handled) ||
      !expect(handled==PLAINROOT_UI_EVENT_HANDLED,"COPY requests Toolkit default handling") ||
      !dispatch_key(ui,PLAINROOT_UI_KEY_CUT,PLAINROOT_UI_MODIFIER_CONTROL,&handled) ||
      !expect(handled==PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT,"CUT suppresses clipboard default") ||
      !dispatch_key(ui,PLAINROOT_UI_KEY_PASTE,PLAINROOT_UI_MODIFIER_CONTROL,&handled) ||
      !expect(handled==PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT,"PASTE suppresses clipboard default") ||
      !expect(selected_value(ui,expected),"negative keys preserve selection and raw bytes")) return false;
  if (expected.size()>2) {
    const auto first=expected.size()-2;
    if (!expect(plainroot_ui_code_block_select_range_v1(block,expected.size(),first)==PLAINROOT_UI_RESULT_OK &&
                selected_value(ui,expected.substr(first)),
                "reversed byte range exposes logical substring")) return false;
    std::size_t anchor=0,caret=0;
    if (!expect(plainroot_ui_code_block_get_selection_v1(block,&anchor,&caret)==PLAINROOT_UI_RESULT_OK &&
                anchor==expected.size() && caret==first,
                "anchor/caret direction retained")) return false;
    if (!layout_at(ui.context(),{0,0,1366,768},&nodes) ||
        !layout_at(ui.context(),viewport,&nodes) ||
        !expect(plainroot_ui_code_block_get_selection_v1(block,&anchor,&caret)==PLAINROOT_UI_RESULT_OK &&
                anchor==expected.size() && caret==first &&
                selected_value(ui,expected.substr(first)),"resize preserves selection and focus")) return false;
  }
  return true;
}

bool test_dc2_state(const char* language) {
  CalculatorEngine engine;
  CalculatorUi ui;
  std::string error;
  if (!engine.initialize(&error)||!ui.initialize({},language,&engine,&error)) return false;
  using Action = CalculatorUi::KeyAction;
  const auto state=[&] {return CalculatorUiTestAccess::state(ui);};
  const auto context=[&] {return std::string(CalculatorUiTestAccess::context_text(ui));};
  const auto input=[&](std::string_view value) {CalculatorUiTestAccess::text(ui,value);};
  const auto act=[&](Action action) {CalculatorUiTestAccess::action(ui,action);};
  const auto clear=[&] {act(Action::clear);};
  const auto calc=[&] {act(Action::evaluate);};
  const auto record=[&](const char* id) {std::printf("DC2_STATE\t%s\t%s\tPASS\n",language,id);};
  calc();
  if (!expect(state()[0].empty() && state()[1].empty() && state()[4]=="0" &&
              context().empty() && CalculatorUiTestAccess::history_size(ui)==0,
              "M07 empty evaluation commits nothing")) return false;
  record("M07");
  input("128*4.5");calc();
  input("+");input("4");calc();
  if (!expect(state()[0]=="576+4" && state()[1]=="580" &&
              CalculatorUiTestAccess::history_size(ui)==2,"M10 continuation")) return false;
  input("2");
  if (!expect(state()[0]=="2" && state()[4]=="0" && context().empty(),
              "M10 fresh digit invalidates displayed result")) return false;
  record("M10");
  clear();input("128*4.5");calc();act(Action::memory_store);
  act(Action::erase);
  if (!expect(state()[0]=="128*4." && state()[4]=="0" && context().empty() &&
              state()[2]=="576","M11 tail erase invalidates context, preserves Memory")) return false;
  clear();
  if (!expect(state()[0].empty() && state()[1].empty() && state()[2]=="576" &&
              context().empty() && CalculatorUiTestAccess::history_size(ui)==3,
              "M11 clear only calculation")) return false;
  record("M11");
  input("7+8");calc();act(Action::memory_add);
  if (!expect(state()[2]=="591","M12 Memory add")) return false;
  act(Action::memory_subtract);
  if (!expect(state()[2]=="576","M12 Memory subtract")) return false;
  act(Action::memory_recall);
  if (!expect(state()[0]=="576" && state()[4]=="0" && context().empty(),
              "M12 Memory recall invalidates prior result")) return false;
  act(Action::memory_clear);
  if (!expect(state()[2].empty() && state()[3]=="0" &&
              CalculatorUiTestAccess::history_size(ui)==4,"M12 Memory arithmetic has no ordinary row")) return false;
  clear();input("2");act(Action::negate);
  if (!expect(state()[0]=="-(2)" && context().empty(),"M12 pre-evaluation sign")) return false;
  calc();act(Action::negate);
  if (!expect(state()[1]=="2" && context()==translated("Result evaluated with degrees.") &&
              CalculatorUiTestAccess::history_size(ui)==6,"M12 evaluated sign keeps original evaluation")) return false;
  record("M12");
  for (const auto& v : {std::pair{"1+","1"},std::pair{"1/0","1 / 0"},
                       std::pair{"123456789012345678901234567890*12345678901234567890","1.5241579E48"}}) {
    clear(); input(v.first); calc();
    if (!expect(state()[0]==v.first && state()[1]==v.second &&
                context()==translated("Result evaluated with degrees."),"M03/M05/M06 exact original value")) return false;
  }
  record("M03");record("M05");record("M06");
  const auto enter_codepoints=[&](std::u32string_view codepoints) {
    for (auto codepoint : codepoints) {
      const auto action="insert-"+std::to_string(static_cast<std::uint32_t>(codepoint))+"-0";
      send_shortcut(ui,action.c_str());
    }
  };
  clear();enter_codepoints(U"١٢٨*٤.٥");
  if (!expect(state()[0]=="١٢٨*٤.٥","M13 Arabic expression bytes")) return false;
  act(Action::erase);
  if (!expect(state()[0]=="١٢٨*٤.","M13 UTF-8 tail deletion")) return false;
  clear();enter_codepoints(U"۱۲۸*۴.۵");
  if (!expect(state()[0]=="۱۲۸*۴.۵","M13 Persian expression bytes")) return false;
  record("M13");
  clear();input("128*4.5");calc();
  const auto previous=CalculatorUiTestAccess::history_size(ui);
  input("sin()");calc();
  if (!expect(state()[0]=="sin()" && state()[4]=="0" && context().empty() &&
              CalculatorUiTestAccess::history_size(ui)==previous,"M14 failed calculation hides prior successful result")) return false;
  std::vector<AccessibleNode> nodes;
  if (!layout_at(ui.context(),{0,0,390,844},&nodes) ||
      !CalculatorUiTestAccess::show_inspector(ui) ||
      !layout_at(ui.context(),{0,0,390,844},&nodes) ||
      !expect(text_value(CalculatorUiTestAccess::inspector_text(ui,true)).empty(),
              "M14 inspector has no stale result bytes")) return false;
  send_key(ui,PLAINROOT_UI_KEY_ESCAPE);
  if (!advance_modal(ui)) return false;
  record("M14");

  const std::array<float,4> viewport{0,0,390,844};
  clear();
  if (!CalculatorUiTestAccess::show_inspector(ui) ||
      !layout_at(ui.context(),viewport,&nodes) ||
      !expect(text_value(CalculatorUiTestAccess::inspector_text(ui,false)).empty() &&
              text_value(CalculatorUiTestAccess::inspector_text(ui,true)).empty(),
              "V01 empty inspector has no stale payload")) return false;
  std::vector<AccessibleNode> sheet;
  collect_accessible_nodes(CalculatorUiTestAccess::inspector(ui),&sheet);
  if (!expect(find_named(sheet,translated("No expression entered.")) &&
              find_named(sheet,translated("No result available.")),
              "V01 named absence of expression and result") ||
      plainroot_ui_context_dismiss_modal_immediately_v1(ui.context())!=PLAINROOT_UI_RESULT_OK) return false;
  record("V01");

  input("128*4.5");calc();act(Action::memory_store);
  if (!switch_to(ui,"Graph",viewport,&nodes)) return false;
  auto& graph=CalculatorUiTestAccess::graph(ui);
  if (plainroot_ui_widget_set_text_v1(CalculatorGraphViewTestAccess::field(graph,0),"sin(x)",6)!=
        PLAINROOT_UI_RESULT_OK ||
      !activate(find_named(nodes,translated("Plot"))) ||
      !layout_at(ui.context(),viewport,&nodes) ||
      !focus_node(find_named(nodes,translated("Function plot")))) return false;
  send_key(ui,PLAINROOT_UI_KEY_RIGHT);
  if (!expect(CalculatorGraphViewTestAccess::selected(graph)!=0,"V09 populated graph sample") ||
      !switch_to(ui,"Scientific",viewport,&nodes)) return false;
  const auto saved=state();
  const auto graph_before=CalculatorGraphViewTestAccess::fingerprint(graph);
  const auto* origin=find_named(nodes,translated("Inspect calculation"));
  if (!focus_node(origin)) return false;
  const auto* origin_widget=origin->widget;
  if (!CalculatorUiTestAccess::show_inspector(ui) ||
      !layout_at(ui.context(),viewport,&nodes) ||
      !inspect_payload(ui,viewport,true,"576",false) ||
      plainroot_ui_context_dismiss_modal_immediately_v1(ui.context())!=PLAINROOT_UI_RESULT_OK ||
      !layout_at(ui.context(),viewport,&nodes) ||
      !expect(state()==saved && CalculatorGraphViewTestAccess::fingerprint(graph)==graph_before &&
              focused(origin_widget),"V09 populated Graph, selected sample, Memory and history retained")) return false;
  record("V09");

  auto* competing=plainroot_ui_box_create_v1(ui.context(),PLAINROOT_UI_AXIS_VERTICAL,0,0);
  plainroot_ui_modal_options_v1 options{};options.struct_size=sizeof(options);
  options.dismiss_on_escape=1;
  if (!competing ||
      plainroot_ui_context_show_modal_v1(ui.context(),competing,&options,nullptr,nullptr)!=PLAINROOT_UI_RESULT_OK ||
      !expect(!CalculatorUiTestAccess::show_inspector(ui) && !CalculatorUiTestAccess::inspector_open(ui),
              "V07 failed show releases consumer guard") ||
      plainroot_ui_context_dismiss_modal_immediately_v1(ui.context())!=PLAINROOT_UI_RESULT_OK ||
      !layout_at(ui.context(),viewport,&nodes) ||
      !expect(focused(origin_widget) && state()==saved,"V07 failed open preserves origin and values") ||
      !CalculatorUiTestAccess::show_inspector(ui) ||
      !layout_at(ui.context(),viewport,&nodes)) return false;
  // Destroy the owner with the detached inspector active, exercising its lifetime.
  record("V07");
  return true;
}

bool test_dc2(const char* language) {
  const std::string interval=std::string_view(language).starts_with("ru")
      ? "интервал(0.70710678; 0.70710679)" : "interval(0.70710678; 0.70710679)";
  const std::string radians=std::string_view(language).starts_with("ru")
      ? "интервал(0.85090352; 0.85090353)" : "interval(0.85090352; 0.85090353)";
  constexpr std::string_view long_expression=
      "123456789012345678901234567890123456789012345678901234567890";
  constexpr std::array<std::array<float,4>,4> viewports{{
      {0,0,360,520},{0,0,390,844},{0,0,768,1024},{0,0,1366,768}}};
  int ordinal=0;
  for (auto color : {PLAINROOT_UI_THEME_LIGHT,PLAINROOT_UI_THEME_DARK}) {
    for (float font : {16.0F,24.0F,32.0F}) {
      for (const auto& viewport : viewports) {
        CalculatorEngine engine;
        CalculatorUi ui;
        std::string error;
        if (!engine.initialize(&error)||!ui.initialize({},language,&engine,&error)) return false;
        plainroot_ui_theme_v5 theme{};theme.struct_size=sizeof(theme);
        if (plainroot_ui_theme_default_v5(color,&theme)!=PLAINROOT_UI_RESULT_OK) return false;
        theme.base.base.base.base.font_size=font;
        if (plainroot_ui_context_set_theme_v5(ui.context(),&theme)!=PLAINROOT_UI_RESULT_OK) return false;
        ui.on_window_resize(viewport[2]);
        std::vector<AccessibleNode> nodes;
        CalculatorUiTestAccess::text(ui,"128*4.5");
        send_shortcut(ui,"calculate-enter");
        const auto standard=CalculatorUiTestAccess::state(ui);
        if (!expect(standard[1]=="576" && CalculatorUiTestAccess::history_size(ui)==1 &&
              CalculatorUiTestAccess::context_text(ui)==translated("Result evaluated with degrees."),
              "M01 exact value, evaluation context and row count") ||
            !switch_to(ui,"Standard",viewport,&nodes) ||
            !verify_faces(ui,viewport,nodes,basic_faces,std::size(basic_faces),font) ||
            !expect(CalculatorUiTestAccess::state(ui)==standard,"Standard focus/geometry preserves state")) return false;
        std::printf("DC2_WORKSPACE\t%s\t%d\t%.0f\t%.0fx%.0f\tStandard\tPASS\n",
            language,color,font,viewport[2],viewport[3]);
        if (!switch_to(ui,"Scientific",viewport,&nodes)) return false;
        const auto* selector=find_named(nodes,translated("Scientific controls"));
        if (!focus_node(selector)||!layout_at(ui.context(),viewport,&nodes)||
            !text_ink_fits(ui.context(),find_named(nodes,translated("Scientific controls"))->widget,
                          std::string(" ")+translated("Scientific")+" ",font*14.0F/16.0F)) return false;
        std::vector<AccessibleNode> scientific;
        collect_accessible_nodes(CalculatorUiTestAccess::scientific(ui),&scientific);
        if (!verify_faces(ui,viewport,scientific,scientific_faces,std::size(scientific_faces),font) ||
            !expect(CalculatorUiTestAccess::state(ui)==standard,"Scientific focus/geometry preserves state")) return false;
        send_shortcut(ui,"clear-escape");
        CalculatorUiTestAccess::text(ui,"sin(45)");
        send_shortcut(ui,"calculate-enter");
        const auto degree=CalculatorUiTestAccess::state(ui);
        if (!expect(degree[1]==interval,"M02 locale-specific exact interval")) return false;
        CalculatorUiTestAccess::action(ui,CalculatorUi::KeyAction::toggle_angle_unit);
        if (!expect(CalculatorUiTestAccess::state(ui)[1]==interval &&
            CalculatorUiTestAccess::history_size(ui)==2 &&
            CalculatorUiTestAccess::context_text(ui)==translated("Result evaluated with degrees. Current mode: radians."),
            "M08 prior result preserved and two modes identified")) return false;
        send_shortcut(ui,"calculate-enter");
        if (!expect(CalculatorUiTestAccess::state(ui)[1]==radians &&
            CalculatorUiTestAccess::history_size(ui)==3 &&
            CalculatorUiTestAccess::context_text(ui)==translated("Result evaluated with radians."),
            "M09 explicit recalculation commits new angle and exact output")) return false;
        std::printf("DC2_WORKSPACE\t%s\t%d\t%.0f\t%.0fx%.0f\tScientific\tPASS\n",
            language,color,font,viewport[2],viewport[3]);
        CalculatorUiTestAccess::action(ui,CalculatorUi::KeyAction::toggle_angle_unit);
        const char* origin=ordinal++%2 ? "Scientific" : "Standard";
        // First inspect a long unbroken expression without an active result,
        // then explicitly evaluate a known interval and inspect its bytes.
        for (int pass=0;pass<2;++pass) {
          send_shortcut(ui,"clear-escape");
          CalculatorUiTestAccess::text(ui,pass==0?long_expression:std::string_view("sin(45)"));
          if (pass==1) send_shortcut(ui,"calculate-enter");
          if (!switch_to(ui,origin,viewport,&nodes)) return false;
          const auto baseline=CalculatorUiTestAccess::state(ui);
          const auto graph=CalculatorGraphViewTestAccess::fingerprint(CalculatorUiTestAccess::graph(ui));
          const auto* action=find_named(nodes,translated("Inspect calculation"));
          if (!expect(focus_node(action),"focus inspector action")) return false;
          const auto* origin_widget=action->widget;
          auto changed=theme;
          changed.base.base.base.base.reduced_motion=pass==1;
          if (plainroot_ui_context_set_theme_v5(ui.context(),&changed)!=PLAINROOT_UI_RESULT_OK ||
              !CalculatorUiTestAccess::show_inspector(ui) ||
              !layout_at(ui.context(),viewport,&nodes) || !advance_modal(ui) ||
              !layout_at(ui.context(),viewport,&nodes) ||
              !expect(!CalculatorUiTestAccess::show_inspector(ui) &&
                      !CalculatorUiTestAccess::show_sheet(ui),"duplicate and competing modal rejected")) return false;
          std::vector<AccessibleNode> modal_nodes;
          collect_accessible_nodes(CalculatorUiTestAccess::inspector(ui),&modal_nodes);
          const auto* heading=find_named_role(modal_nodes,translated("Calculation details"),PLAINROOT_UI_WIDGET_RICH_TEXT);
          if (!heading || heading->bounds.width<=0 || heading->bounds.height<=0) {
            for (const auto& node : modal_nodes)
              std::fprintf(stderr,"modal role %u name %s bounds %g,%g %gx%g\n",
                  node.role,node.name.c_str(),node.bounds.x,node.bounds.y,node.bounds.width,node.bounds.height);
          }
          if (!expect(heading && heading->bounds.width>0 && heading->bounds.height>0,
                      "inspector heading receives visible measured space")) return false;
          if (!inspect_payload(ui,viewport,false,baseline[0],pass==0)) return false;
          if (pass==1) {
            if (!inspect_payload(ui,viewport,true,interval,false)) return false;
            const auto* outer=find_named_role(modal_nodes,"",PLAINROOT_UI_WIDGET_SCROLL_AREA);
            plainroot_ui_accessible_details_v1 outer_detail{};
            outer_detail.struct_size=sizeof(outer_detail);
            if (!expect(outer && plainroot_ui_widget_accessible_details_v1(
                         outer->widget,&outer_detail)==PLAINROOT_UI_RESULT_OK,
                         "V02 independently scrollable inspector body")) return false;
            if (outer_detail.focusable) {
              float x=0,start=0,end=0;
              if (!focus_node(outer) ||
                  !dispatch_key(ui,PLAINROOT_UI_KEY_HOME,0) ||
                  !layout_at(ui.context(),viewport,&nodes) ||
                  plainroot_ui_scroll_area_get_offset_v1(outer->widget,&x,&start)!=PLAINROOT_UI_RESULT_OK ||
                  !dispatch_key(ui,PLAINROOT_UI_KEY_END,0) ||
                  !layout_at(ui.context(),viewport,&nodes) ||
                  plainroot_ui_scroll_area_get_offset_v1(outer->widget,&x,&end)!=PLAINROOT_UI_RESULT_OK ||
                  !expect(end>start,"V02 overflowing body reaches lower content by keyboard") ||
                  plainroot_ui_widget_accessibility_perform_action_v1(
                      CalculatorUiTestAccess::inspector_text(ui,true),
                      PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)!=PLAINROOT_UI_RESULT_OK)
                return false;
            }
          } else if (!expect(text_value(CalculatorUiTestAccess::inspector_text(ui,true)).empty(),
                             "hidden stale result cannot be selected")) return false;
          const auto expected_selection=pass==0?std::string(long_expression.substr(long_expression.size()-2)):
              interval.substr(interval.size()-2);
          plainroot_ui_theme_v5 refreshed{};refreshed.struct_size=sizeof(refreshed);
          if (plainroot_ui_theme_default_v5(
                color==PLAINROOT_UI_THEME_LIGHT?PLAINROOT_UI_THEME_DARK:PLAINROOT_UI_THEME_LIGHT,&refreshed)!=PLAINROOT_UI_RESULT_OK)
            return false;
          refreshed.base.base.base.base.font_size=font;
          refreshed.base.base.base.base.reduced_motion=pass==1;
          if (plainroot_ui_context_set_theme_v5(ui.context(),&refreshed)!=PLAINROOT_UI_RESULT_OK ||
              !layout_at(ui.context(),viewport,&nodes) ||
              !expect(selected_value(ui,expected_selection),"live theme refresh preserves selection")) return false;
          for (const char* id : {"insert-57-0","calculate-enter","calculate-ctrl-enter","erase-delete","erase-backspace","clear-escape","clear-ctrl-l"})
            send_shortcut(ui,id);
          send_key(ui,PLAINROOT_UI_KEY_ESCAPE);
          if (!expect(CalculatorUiTestAccess::inspector_open(ui)==(pass==0),
                      "actual animated versus reduced-motion dismissal")) return false;
          if (CalculatorUiTestAccess::inspector_open(ui)) {
            send_shortcut(ui,"insert-55-0");
            send_shortcut(ui,"calculate-enter");
          }
          if (!advance_modal(ui)||!layout_at(ui.context(),viewport,&nodes)||
              !expect(!CalculatorUiTestAccess::inspector_open(ui) && focused(origin_widget) &&
                      CalculatorUiTestAccess::state(ui)==baseline &&
                      CalculatorGraphViewTestAccess::fingerprint(CalculatorUiTestAccess::graph(ui))==graph,
                      "inspector completed dismissal restores focus and exact model")) return false;
          if (plainroot_ui_context_set_theme_v5(ui.context(),&theme)!=PLAINROOT_UI_RESULT_OK) return false;
        }
        std::printf("DC2_INSPECTOR\t%s\t%d\t%.0f\t%.0fx%.0f\t%s\tPASS\n",
            language,color,font,viewport[2],viewport[3],origin);
      }
    }
  }
  return true;
}

// Capture the unmodified evaluator's exact independently specified inputs,
// output bytes and error bytes before modifying the consumer.
bool capture_dc2_baseline(const char* language) {
  using Angle = CalculatorEngine::AngleUnit;
  const struct Vector {
    const char* id;
    const char* input;
    Angle angle;
  } vectors[] = {
    {"M01","128*4.5",Angle::degrees},
    {"M02","sin(45)",Angle::degrees},
    {"M03","123456789012345678901234567890*12345678901234567890",Angle::degrees},
    {"M05","1+",Angle::degrees}, {"M06","1/0",Angle::degrees},
    {"M07","",Angle::degrees}, {"M09","sin(45)",Angle::radians},
    {"M10","576+4",Angle::degrees}, {"M12a","576+15",Angle::degrees},
    {"M12b","591-(15)",Angle::degrees}, {"M12c","-(2)",Angle::degrees},
    {"M13","١٢٨*٤.٥",Angle::degrees}, {"M13b","۱۲۸*۴.۵",Angle::degrees},
    {"M14a","sin()",Angle::degrees}, {"M14b","sqrt(",Angle::degrees},
    {"M14c","1/)",Angle::degrees}, {"M14d","log(0)",Angle::degrees},
    {"M15a","sqrt(2)",Angle::degrees}, {"M15b","1/3",Angle::degrees},
    {"M15c","(-1)^(1/2)",Angle::degrees}, {"M15d","10^100",Angle::degrees},
    {"M15e","2+3*i",Angle::degrees}, {"M15f","2*m",Angle::degrees},
    {"M15g","x+1",Angle::degrees}
  };
  const auto print_hex = [](std::string_view text) {
    for (unsigned char byte : text) std::printf("%02x", byte);
  };
  for (const auto& vector : vectors) {
    CalculatorEngine engine;
    std::string result, error;
    if (!engine.initialize(&error)) return false;
    const bool ok = engine.evaluate(vector.input, &result, &error, vector.angle);
    std::printf("%s\t%s\t%s\t%d\t", language, vector.id,
                vector.angle == Angle::degrees ? "degrees" : "radians", ok);
    print_hex(vector.input);
    std::printf("\t");
    print_hex(result);
    std::printf("\t");
    print_hex(error);
    std::printf("\n");
  }
  return true;
}

bool ui_enabled(const plainroot_ui_widget* widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  return plainroot_ui_widget_accessibility_v1(widget, &info) == PLAINROOT_UI_RESULT_OK &&
      (info.state & PLAINROOT_UI_WIDGET_STATE_ENABLED);
}

bool action_widget(plainroot_ui_widget* widget) {
  return plainroot_ui_widget_accessibility_perform_action_v1(
      widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_DEFAULT) == PLAINROOT_UI_RESULT_OK;
}

bool copy_value(CalculatorUi& ui, plainroot_ui_widget* text,
                plainroot_ui_widget* block, std::string_view expected,
                const std::array<float,4>& viewport) {
  std::vector<AccessibleNode> nodes;
  plainroot_ui_accessible_details_v1 detail{};
  detail.struct_size = sizeof(detail);
  std::uint8_t handled = 0;
  if (!expect(plainroot_ui_widget_accessible_details_v1(text,&detail)==PLAINROOT_UI_RESULT_OK &&
              !detail.editable && detail.focusable && text_value(text)==expected,
              "complete read-only bytes") ||
      plainroot_ui_widget_accessibility_perform_action_v1(
          text,PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)!=PLAINROOT_UI_RESULT_OK ||
      !layout_at(ui.context(),viewport,&nodes) ||
      !dispatch_key(ui,PLAINROOT_UI_KEY_SELECT_ALL,PLAINROOT_UI_MODIFIER_CONTROL) ||
      !expect(selected_value(ui,expected),"full value selected") ||
      !dispatch_key(ui,PLAINROOT_UI_KEY_COPY,PLAINROOT_UI_MODIFIER_CONTROL,&handled) ||
      !expect(handled==PLAINROOT_UI_EVENT_HANDLED,"copy route") ||
      !dispatch_key(ui,PLAINROOT_UI_KEY_CUT,PLAINROOT_UI_MODIFIER_CONTROL,&handled) ||
      !expect(handled==PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT,"cut suppressed") ||
      !dispatch_key(ui,PLAINROOT_UI_KEY_PASTE,PLAINROOT_UI_MODIFIER_CONTROL,&handled) ||
      !expect(handled==PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT && selected_value(ui,expected),
              "paste suppressed")) return false;
  if (expected.size() > 2 && static_cast<unsigned char>(expected[expected.size()-2]) < 128) {
    if (plainroot_ui_code_block_select_range_v1(block,expected.size(),expected.size()-2)!=PLAINROOT_UI_RESULT_OK ||
        !selected_value(ui,expected.substr(expected.size()-2))) return false;
  }
  return true;
}

bool finish_memory_sheet(CalculatorUi& ui) {
  for (int n=0; n<300 && CalculatorUiTestAccess::memory_open(ui); ++n) {
    std::uint32_t redraw=0,active=0;
    if (plainroot_ui_context_advance_animations_v1(ui.context(),0.016F,&redraw,&active)!=PLAINROOT_UI_RESULT_OK) return false;
  }
  return !CalculatorUiTestAccess::memory_open(ui);
}

bool dc3_face(CalculatorUi& ui, plainroot_ui_widget* widget, const char* face,
              float font, const std::array<float,4>& viewport) {
  std::vector<AccessibleNode> nodes;
  return expect(plainroot_ui_widget_accessibility_perform_action_v1(
      widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) == PLAINROOT_UI_RESULT_OK, face) &&
      layout_at(ui.context(),viewport,&nodes) && focused(widget) &&
      text_ink_fits(ui.context(),widget,translated(face),font);
}

bool test_dc3_matrix(const char* language) {
  using A = CalculatorUiTestAccess;
  using Action = CalculatorUi::KeyAction;
  constexpr std::array<std::array<float,4>,4> viewports{{
      {0,0,360,520},{0,0,390,844},{0,0,768,1024},{0,0,1366,768}}};
  constexpr const char* routes[]{"Standard","Scientific","Graph"};
  for (auto color : {PLAINROOT_UI_THEME_LIGHT,PLAINROOT_UI_THEME_DARK})
    for (float font : {16.0F,24.0F,32.0F})
      for (const auto& viewport : viewports)
        for (int scenario=0;scenario<5;++scenario) {
          CalculatorEngine engine; CalculatorUi ui; std::string error;
          if (!engine.initialize(&error)||!ui.initialize({},language,&engine,&error)) return false;
          auto calculate = [&](std::string_view expr) {
            A::action(ui,Action::clear); A::text(ui,expr); A::action(ui,Action::evaluate);
          };
          plainroot_ui_theme_v5 theme{}; theme.struct_size=sizeof(theme);
          if (plainroot_ui_theme_default_v5(color,&theme)!=PLAINROOT_UI_RESULT_OK) return false;
          theme.base.base.base.base.font_size=font;
          if (plainroot_ui_context_set_theme_v5(ui.context(),&theme)!=PLAINROOT_UI_RESULT_OK) return false;
          ui.on_window_resize(viewport[2]);
          std::vector<AccessibleNode> nodes;
          if (!expect(layout_at(ui.context(),viewport,&nodes),"DC3 layout at source line 2408")) return false;
          if (scenario<3) {
            const std::string long_input="123456789012345678901234567890*12345678901234567890";
            calculate(long_input); calculate("128*4.5");
            if (!switch_to(ui,routes[scenario],viewport,&nodes)) return false;
            auto before=A::state(ui);
            const auto graph=CalculatorGraphViewTestAccess::fingerprint(A::graph(ui));
            const auto* origin=find_named(nodes,translated("History"));
            if (!expect(focus_node(origin),"focus origin")) return false;
            auto* origin_widget=origin->widget;
            if (!expect(A::show_sheet(ui),"show History")||!expect(layout_at(ui.context(),viewport,&nodes),"DC3 layout at source line 2418")) return false;
            collect_accessible_nodes(A::history(ui), &nodes);
            if (!dc3_face(ui,A::history_close(ui),"Close",font,viewport)) return false;
            if (!expect(A::history_selection(ui)==0 &&
                         !ui_enabled(A::history_inspect(ui)) &&
                         find_named(nodes,long_input) && find_named(nodes,"576"),
                         "unselected full independent rows") ||
                !expect(action_widget(A::history_tile(ui,1)), "activate selection tile") ||
                !expect(A::history_selection(ui)==A::history_id(ui,1),"select stable row") ||
                !dc3_face(ui,A::history_inspect(ui),"Inspect",font,viewport) ||
                !expect(layout_at(ui.context(),viewport,&nodes),"DC3 layout at source line 2426") ||
                !expect(action_widget(A::history_inspect(ui)), "activate inspect") ||
                !expect(layout_at(ui.context(),viewport,&nodes),"DC3 layout at source line 2428") ||
                !expect(copy_value(ui,A::history_value(ui,false),A::history_block(ui,false),long_input,viewport), "history expression copy") ||
                !expect(copy_value(ui,A::history_value(ui,true),A::history_block(ui,true),"1.5241579E48",viewport), "history result copy"))
              return false;
            const char* transfer_faces[]{"Use input","Use result","Reevaluate"};
            for (std::size_t i=0;i<3;++i) {
              if (!expect(ui_enabled(A::history_button(ui,i))==(scenario!=2),"route transfer eligibility"))return false;
              if (scenario!=2 && !dc3_face(ui,A::history_button(ui,i),transfer_faces[i],font,viewport))return false;
            }
            if (!dc3_face(ui,A::history_back(ui),"Back",font,viewport))return false;
            if (!expect(action_widget(A::history_back(ui)), "Back action") ||
                !expect(layout_at(ui.context(),viewport,&nodes),"DC3 layout at source line 2435") ||
                !expect(focused(A::history_tile(ui,1)),"Back restores selected row focus") ||
                !dc3_face(ui,A::history_clear(ui),"Clear",font,viewport) ||
                !expect(action_widget(A::history_clear(ui)), "activate clear") || !expect(layout_at(ui.context(),viewport,&nodes),"DC3 layout at source line 2437") ||
                !dc3_face(ui,A::history_confirm(ui),"Clear all",font,viewport) ||
                !dc3_face(ui,A::history_cancel(ui),"Cancel",font,viewport) ||
                !expect(action_widget(A::history_cancel(ui)), "Cancel action") ||
                !expect(layout_at(ui.context(),viewport,&nodes),"DC3 layout at source line 2439") ||
                !expect(A::history_selection(ui)==A::history_id(ui,1) &&
                    A::state(ui)==before,"clear cancellation and full values retained")) return false;
            send_shortcut(ui,"clear-ctrl-l");
            send_key(ui,PLAINROOT_UI_KEY_ESCAPE);
            if (!expect(finish_sheet(ui),"advance History modal")||!expect(layout_at(ui.context(),viewport,&nodes),"DC3 layout at source line 2444")||
                !expect(!A::history_open(ui)&&focused(origin_widget)&&A::state(ui)==before &&
                  CalculatorGraphViewTestAccess::fingerprint(A::graph(ui))==graph,
                  "History guard and restoration"))return false;
          } else {
            if (!switch_to(ui,routes[scenario-3],viewport,&nodes)) return false;
            for (bool stored : {false,true}) {
              if (stored) {calculate("1-1");A::action(ui,Action::memory_store);}
              const auto before=A::state(ui);
              const auto* origin=find_named(nodes,translated("Memory"));
              if (!expect(focus_node(origin),"focus origin")||!expect(A::show_memory(ui),"show Memory")||!expect(layout_at(ui.context(),viewport,&nodes),"DC3 layout at source line 2454")) return false;
              collect_accessible_nodes(A::memory_body(ui), &nodes);
              if (!expect(text_value(A::memory_presence(ui))==translated(stored?"Memory set":"Memory empty"),
                           "truthful Memory presence")) return false;
              if (stored) {
                if (!copy_value(ui,A::memory_text(ui),A::memory_block(ui),"0",viewport)) return false;
              } else if (!expect(text_value(A::memory_text(ui)).empty() &&
                                  find_named(nodes,translated("Memory is empty.")),
                                  "empty Memory has no value")) return false;
              send_shortcut(ui,"calculate-enter");
              send_key(ui,PLAINROOT_UI_KEY_ESCAPE);
              if (!expect(finish_memory_sheet(ui),"advance Memory modal")||!expect(layout_at(ui.context(),viewport,&nodes),"DC3 layout at source line 2465")||
                  !expect(focused(A::memory_button(ui))&&A::state(ui)==before,
                    "Memory closure and guard"))return false;
            }
          }
          std::printf("DC3_MATRIX\t%s\t%u\t%.0f\t%.0fx%.0f\t%d\tPASS\n",
                language,color,font,viewport[2],viewport[3],scenario);
        }
  return true;
}

bool test_dc3_state(const char* language) {
  using A=CalculatorUiTestAccess;
  using Action=CalculatorUi::KeyAction;
  using Angle=CalculatorEngine::AngleUnit;
  const std::array<float,4> viewport{0,0,390,844};
  const std::string degrees=std::string_view(language).starts_with("ru")
      ? "интервал(0.70710678; 0.70710679)" : "interval(0.70710678; 0.70710679)";
  const std::string radians=std::string_view(language).starts_with("ru")
      ? "интервал(0.85090352; 0.85090353)" : "interval(0.85090352; 0.85090353)";
  for (int group=0; group<32; ++group) {
    CalculatorEngine engine;CalculatorUi ui;std::string error;
    if (!engine.initialize(&error)||!ui.initialize({},language,&engine,&error)) return false;
    std::vector<AccessibleNode> nodes;
    ui.on_window_resize(viewport[2]);
    const auto layout=[&] {return layout_at(ui.context(),viewport,&nodes);};
    if (!layout()) return false;
    const auto act=[&](Action action){A::action(ui,action);};
    const auto calc=[&](std::string_view expr) {
      act(Action::clear);A::text(ui,expr);act(Action::evaluate);
    };
    const auto state=[&]{return A::state(ui);};
    const auto fingerprint=[&]{return CalculatorGraphViewTestAccess::fingerprint(A::graph(ui));};
    const auto open=[&]{return A::show_sheet(ui)&&layout();};
    const auto close=[&]{
      return plainroot_ui_context_dismiss_modal_immediately_v1(ui.context())==PLAINROOT_UI_RESULT_OK &&
          !A::history_open(ui)&&layout();
    };
    const auto select=[&](std::size_t i){
      return action_widget(A::history_tile(ui,i))&&layout()&&A::history_selection(ui)==A::history_id(ui,i);
    };
    const auto detail=[&]{return action_widget(A::history_inspect(ui))&&layout();};
    const auto record=[&](int index,std::string_view expr,std::string_view result){
      auto v=state(); return v.size()>static_cast<std::size_t>(7+index*2) &&
          v[6+index*2]==expr && v[7+index*2]==result;
    };
    bool ok=false;
    if (group==0) {
      const auto before=state();
      ok=true;
      for (auto route : {"Standard","Scientific","Graph"})
        ok=ok&&switch_to(ui,route,viewport,&nodes)&&open()&&
            !ui_enabled(A::history_inspect(ui))&&A::history_selection(ui)==0&&close()&&state()==before;
    } else if(group==1) {
      calc("128*4.5");calc("7+8");calc("9*9");
      ok=record(0,"9*9","81")&&record(1,"7+8","15")&&record(2,"128*4.5","576")&&
          A::history_id(ui,0)>A::history_id(ui,1)&&A::history_id(ui,1)>A::history_id(ui,2)&&
          A::history_angle(ui,0)==Angle::degrees;
    } else if(group==2) {
      calc("7+8");calc("7+8");calc("sin(45)");act(Action::toggle_angle_unit);calc("sin(45)");
      ok=record(0,"sin(45)",radians)&&record(1,"sin(45)",degrees)&&
          A::history_id(ui,2)!=A::history_id(ui,3)&&A::history_angle(ui,0)==Angle::radians&&
          A::history_angle(ui,1)==Angle::degrees;
    } else if(group==3) {
      calc("1");const auto retired=A::history_id(ui,0);
      calc("2");const auto survivor=A::history_id(ui,0);
      for(int i=3;i<=13;++i)calc(std::to_string(i));
      ok=A::history_size(ui)==12&&A::history_id(ui,11)==survivor&&survivor!=retired&&
          record(0,"13","13")&&record(11,"2","2")&&open();
      A::select_history(ui,12);
      ok=ok&&A::history_selection(ui)==0&&close();
    } else if(group==4) {
      calc("7+8");calc("9*9");const auto before=state();
      ok=open()&&plainroot_ui_widget_accessibility_perform_action_v1(A::history_tile(ui,1),
          PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)==PLAINROOT_UI_RESULT_OK&&A::history_selection(ui)==0&&
          select(1)&&detail()&&action_widget(A::history_back(ui))&&layout()&&
          focused(A::history_tile(ui,1))&&!A::show_sheet(ui)&&close()&&state()==before;
    } else if(group==5) {
      const std::string input="123456789012345678901234567890*12345678901234567890";
      calc(input);calc("128*4.5");
      ok=open()&&select(0)&&detail()&&text_value(A::history_value(ui,true))=="576"&&
          action_widget(A::history_back(ui))&&layout()&&select(1)&&detail()&&
          text_value(A::history_value(ui,false))==input&&text_value(A::history_value(ui,true))=="1.5241579E48"&&close();
    } else if(group==6 || group==7) {
      const std::string input=group==6?"١٢٨*٤.٥":"sin(45)";
      calc(input);const auto before=state();
      ok=open()&&select(0)&&detail()&&copy_value(ui,A::history_value(ui,group==7),
          A::history_block(ui,group==7),group==7?degrees:input,viewport)&&close()&&state()==before;
    } else if(group>=8 && group<=11) {
      calc("sin(45)");act(Action::memory_store);act(Action::toggle_angle_unit);
      calc("7+8");act(Action::clear);A::text(ui,"9+");
      if(group==11)A::seed_history_expression(ui,1,"sin()");
      const auto before=state();const auto g=fingerprint();
      ok=open()&&select(1)&&detail()&&A::transfer_fixture(ui,group==8?0:group==9?1:2)&&!A::pending(ui);
      const auto after=state();
      if(group==8||group==9)ok=ok&&after[0]==(group==8?"sin(45)":degrees)&&after[1].empty()&&after[4]=="0"&&after.size()==before.size();
      if(group==10)ok=ok&&after[0]=="sin(45)"&&after[1]==radians&&after[4]=="1"&&after.size()==before.size()+2&&record(2,"sin(45)",degrees);
      if(group==11)ok=ok&&after[0]=="sin()"&&after[4]=="0"&&after.size()==before.size();
      ok=ok&&after[2]==before[2]&&after[3]==before[3]&&after[5]==before[5]&&fingerprint()==g;
    } else if(group==12) {
      calc("7+8");const auto before=state();const auto g=fingerprint();
      ok=switch_to(ui,"Graph",viewport,&nodes)&&open()&&select(0)&&detail()&&
          !ui_enabled(A::history_button(ui,0))&&!A::transfer_fixture(ui,0)&&close()&&
          state()==before&&fingerprint()==g;
    } else if(group==13) {
      calc("7+8");const auto before=state();
      ok=open()&&!A::transfer_fixture(ui,0);
      A::select_history(ui,99);ok=ok&&A::history_selection(ui)==0&&close()&&state()==before;
    } else if(group==14) {
      calc("1+");calc("1/0");calc("sin()");calc("");act(Action::toggle_angle_unit);
      ok=A::history_size(ui)==2&&record(0,"1/0","1 / 0")&&record(1,"1+","1");
    } else if(group==15) {
      A::seed_history_id(ui,std::numeric_limits<std::uint64_t>::max());
      calc("1");calc("2");
      ok=A::history_size(ui)==1&&A::history_id(ui,0)==std::numeric_limits<std::uint64_t>::max()&&state()[1]=="2"&&state()[4]=="1"&&record(0,"1","1");
    } else if(group==16) {
      const auto before=state();act(Action::memory_recall);
      ok=state()==before&&A::show_memory(ui)&&layout()&&text_value(A::memory_text(ui)).empty()&&
          plainroot_ui_context_dismiss_modal_immediately_v1(ui.context())==PLAINROOT_UI_RESULT_OK&&state()==before;
    } else if(group==17) {
      calc("1-1");act(Action::memory_store);const auto before=state();
      ok=before[2]=="0"&&before[3]=="1"&&A::show_memory(ui)&&layout()&&
         copy_value(ui,A::memory_text(ui),A::memory_block(ui),"0",viewport)&&
         plainroot_ui_context_dismiss_modal_immediately_v1(ui.context())==PLAINROOT_UI_RESULT_OK;
      act(Action::memory_recall);ok=ok&&state()[0]=="0"&&state()[4]=="0";
      act(Action::memory_clear);ok=ok&&state()[3]=="0"&&state()[2].empty();
    } else if(group==18) {
      calc("7+8");act(Action::memory_add);ok=state()[2]=="15"&&state()[3]=="1";
      act(Action::memory_clear);act(Action::memory_subtract);
      ok=ok&&state()[2]=="-15"&&state()[3]=="1"&&state()[1]=="15"&&A::history_size(ui)==1;
    } else if(group==19) {
      calc("128*4.5");act(Action::memory_store);calc("7+8");act(Action::memory_add);
      ok=state()[2]=="591";act(Action::memory_subtract);ok=ok&&state()[2]=="576";
      act(Action::memory_recall);ok=ok&&state()[0]=="576"&&state()[4]=="0";
      act(Action::memory_clear);ok=ok&&state()[3]=="0"&&A::history_size(ui)==2;
    } else if(group==20) {
      calc("7+8");act(Action::memory_store);act(Action::clear);A::text(ui,"7+");act(Action::memory_recall);
      ok=state()[0]=="7+15"&&state()[4]=="0"&&A::history_size(ui)==1&&state()[2]=="15";
    } else if(group==21) {
      calc("sin(45)");act(Action::memory_store);act(Action::toggle_angle_unit);
      ok=switch_to(ui,"Scientific",viewport,&nodes)&&A::show_memory(ui)&&layout()&&
          copy_value(ui,A::memory_text(ui),A::memory_block(ui),degrees,viewport)&&
          plainroot_ui_context_dismiss_modal_immediately_v1(ui.context())==PLAINROOT_UI_RESULT_OK&&state()[2]==degrees;
    } else if(group==22) {
      const auto before=state();
      for(auto action:{Action::memory_store,Action::memory_add,Action::memory_subtract,Action::memory_recall,Action::memory_clear})act(action);
      ok=state()==before;
    } else if(group==23) {
      A::seed_invalid_result(ui);act(Action::memory_subtract);ok=state()[2].empty()&&state()[3]=="0";
      calc("7+8");act(Action::memory_store);A::seed_invalid_result(ui);
      act(Action::memory_add);ok=ok&&state()[2]=="15";act(Action::memory_subtract);ok=ok&&state()[2]=="15"&&state()[3]=="1";
    } else if(group==24) {
      calc("sin(45)");act(Action::memory_store);const auto before=state();
      ok=A::show_memory(ui)&&layout()&&copy_value(ui,A::memory_text(ui),A::memory_block(ui),degrees,viewport)&&
          layout_at(ui.context(),{0,0,768,1024},&nodes)&&state()==before&&
          plainroot_ui_context_dismiss_modal_immediately_v1(ui.context())==PLAINROOT_UI_RESULT_OK;
    } else if(group==25 || group==28) {
      calc("7+8");act(Action::memory_store);const auto g=fingerprint();const auto id=A::history_id(ui,0);
      ok=open()&&select(0)&&action_widget(A::history_clear(ui))&&layout()&&
        activate(find_named((collect_accessible_nodes(A::history(ui),&nodes),nodes),translated("Clear all calculations")))&&layout()&&
        A::history_size(ui)==0&&A::history_selection(ui)==0&&state()[2]=="15"&&state()[1]=="15"&&fingerprint()==g&&close();
      if(group==25){act(Action::memory_clear);ok=ok&&state()[3]=="0"&&state()[1]=="15";}
      else{calc("2");ok=ok&&A::history_id(ui,0)>id;}
    } else if(group==26) {
      calc("7+8");act(Action::memory_store);act(Action::clear);calc("sin()");act(Action::toggle_angle_unit);
      ok=A::history_size(ui)==1&&state()[2]=="15"&&state()[4]=="0";
    } else if(group==27) {
      calc("7+8");const auto before=state();
      ok=open()&&select(0)&&action_widget(A::history_clear(ui))&&layout()&&action_widget(A::history_cancel(ui))&&
          layout()&&A::history_selection(ui)==A::history_id(ui,0)&&close()&&open()&&A::history_selection(ui)==0&&close()&&state()==before;
    } else if(group==29) {
      calc("7+8");const auto before=state();
      ok=open()&&!A::show_sheet(ui)&&!A::show_memory(ui)&&!A::show_inspector(ui);
      send_shortcut(ui,"clear-ctrl-l");send_shortcut(ui,"calculate-enter");
      A::select_history(ui,0); A::seed_dismiss_requested(ui);
      ok=ok&&!A::transfer_fixture(ui,0)&&close()&&state()==before;
    } else if(group==30) {
      calc("7+8");const auto before=state();
      ok=open()&&select(0)&&A::transfer_fixture(ui,0,PLAINROOT_TOOLKIT_WINDOW_CLOSE_REQUESTED)&&state()==before;
      // The next synthetic fixture has a different window identity.
      plainroot_ui_context_dismiss_modal_immediately_v1(ui.context());
      ok=ok&&open()&&select(0)&&A::transfer_fixture(ui,0,0,18)&&state()==before;
      plainroot_ui_context_dismiss_modal_immediately_v1(ui.context());
      ok=ok&&open()&&select(0)&&A::transfer_fixture(ui,0,0,17,PLAINROOT_TOOLKIT_SHEET_DISMISS_ESCAPE)&&state()==before;
    } else {
      calc("7+8");act(Action::memory_store);
      CalculatorUi fresh;
      ok=fresh.initialize({},language,&engine,&error)&&A::history_size(fresh)==0&&A::state(fresh)[3]=="0"&&A::history_size(ui)==1;
    }
    char id[8]{};
    std::snprintf(id,sizeof(id),"%c%02d",group<16?'H':group<26?'M':'C',
        group<16?group+1:group<26?group-15:group-25);
    if(!expect(ok,id))return false;
    std::printf("DC3_STATE\t%s\t%s\tPASS\n",language,id);
  }
  return true;
}

bool graph_axes(CalculatorUi& ui, CalculatorGraphView& graph,
                const std::array<float,4>& viewport, float theme_font,
                bool ordinary=true) {
  using G=CalculatorGraphViewTestAccess;
  std::vector<AccessibleNode> nodes;
  if(!layout_at(ui.context(),viewport,&nodes))return false;
  plainroot_ui_rect_v1 bounds{};bounds.struct_size=sizeof(bounds);
  if(plainroot_ui_widget_bounds_v1(G::chart(graph),&bounds)!=PLAINROOT_UI_RESULT_OK)return false;
  const float font=theme_font*(bounds.width<420.0F?0.75F:0.875F);
  auto commands=std::unique_ptr<plainroot_render_command_list_v2,decltype(&plainroot_render_command_list_v2_destroy)>(
      plainroot_render_command_list_v2_create(),plainroot_render_command_list_v2_destroy);
  if(!commands||plainroot_ui_context_emit_v1(ui.context(),commands.get())!=PLAINROOT_UI_RESULT_OK)return false;
  std::vector<std::string> x,y;
  if(!G::axis_witness(graph,{bounds.x,bounds.y,bounds.width,bounds.height},font,x,y))return false;
  if(ordinary&&!expect(x.size()>=2&&y.size()>=2,"at least two actual distinct axis labels")) {
    std::fprintf(stderr,"labels x=%zu y=%zu chart=%.1fx%.1f font=%.1f\n",x.size(),y.size(),bounds.width,bounds.height,font);
    return false;
  }
  auto unique=[](const auto& labels){
    for(std::size_t i=0;i<labels.size();++i)
      for(std::size_t j=0;j<i;++j)if(labels[i]==labels[j])return false;
    return true;
  };
  if(!expect(unique(x)&&unique(y),"axis label uniqueness"))return false;
  std::vector<std::array<float,4>> ink;
  std::vector<std::string> emitted;
  for(std::size_t i=0;i<plainroot_render_command_list_v2_count(commands.get());++i){
    plainroot_render_command_v2 command{};command.struct_size=sizeof(command);
    if(!plainroot_render_command_list_v2_get(commands.get(),i,&command)||
       command.base.type!=PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT||!command.layout||
       command.base.x<bounds.x||command.base.x>=bounds.x+bounds.width||
       command.base.y<bounds.y||command.base.y>=bounds.y+bounds.height)continue;
    plainroot_render_text_metrics_v1 m{};m.struct_size=sizeof(m);
    if(!plainroot_render_text_layout_metrics_v1(command.layout,&m))return false;
    const float l=command.base.x+m.ink_x,t=command.base.y+m.ink_y,r=l+m.ink_width,b=t+m.ink_height;
    if(!expect(std::abs(m.font_size-font)<0.1F&&l>=bounds.x-0.1F&&r<=bounds.x+bounds.width+0.1F&&
        t>=bounds.y-0.1F&&b<=bounds.y+bounds.height+0.1F&&has_no_missing_glyphs(command.layout),
        "actual axis ink and configured font"))return false;
    for(const auto& prior:ink)if(!expect(r<=prior[0]||l>=prior[2]||b<=prior[1]||t>=prior[3],"nonoverlapping actual axis ink"))return false;
    ink.push_back({l,t,r,b});
    std::uint32_t n=0;const char* text=plainroot_render_text_layout_utf8(command.layout,&n);
    emitted.emplace_back(text,n);
  }
  auto intended=x;intended.insert(intended.end(),y.begin(),y.end());
  std::sort(emitted.begin(),emitted.end());std::sort(intended.begin(),intended.end());
  return expect(emitted==intended,"actual emitted labels match measured tick identities");
}

bool test_dc4_matrix(const char* language) {
  using A=CalculatorUiTestAccess;using G=CalculatorGraphViewTestAccess;
  CalculatorEngine engine;CalculatorUi ui;std::string error;
  if(!engine.initialize(&error)||!ui.initialize({},language,&engine,&error))return false;
  auto& graph=A::graph(ui);
  constexpr std::array<std::array<float,4>,4> viewports{{
      {0,0,360,520},{0,0,390,844},{0,0,768,1024},{0,0,1366,768}}};
  std::vector<AccessibleNode> nodes;
  if(!layout_at(ui.context(),viewports[0],&nodes)||!switch_to(ui,"Graph",viewports[0],&nodes))return false;
  auto* chart=G::chart(graph);auto* first_field=G::field(graph,0);
  if(plainroot_ui_widget_set_text_v1(first_field,"sin(x)",6)!=PLAINROOT_UI_RESULT_OK||!G::plot(graph))return false;
  for(int workload=0;workload<2;++workload) {
    if(workload==1){
      for(const char* input:{"cos(x)","x/100","-x/100","x^2/10000","-x^2/10000"})if(!G::add(graph,input))return false;
      if(!G::plot(graph))return false;
    }
    auto expected=G::fingerprint(graph);const auto revision=G::sample_revision(graph);
    for(auto color:{PLAINROOT_UI_THEME_LIGHT,PLAINROOT_UI_THEME_DARK})
      for(float font:{16.0F,24.0F,32.0F})
        for(const auto& viewport:viewports){
          plainroot_ui_theme_v5 theme{};theme.struct_size=sizeof(theme);
          if(plainroot_ui_theme_default_v5(color,&theme)!=PLAINROOT_UI_RESULT_OK)return false;
          theme.base.base.base.base.font_size=font;
          if(plainroot_ui_context_set_theme_v5(ui.context(),&theme)!=PLAINROOT_UI_RESULT_OK)return false;
          ui.on_window_resize(viewport[2]);
          if(G::chart_focus(graph)&&!action_widget(G::focus_button(graph)))return false;
          if(plainroot_ui_disclosure_set_expanded_v1(G::disclosure(graph),0)!=PLAINROOT_UI_RESULT_OK)return false;
          for(int mode=0;mode<3;++mode){
            if(mode==1&&!action_widget(G::disclosure(graph)))return false;
            if(mode==2&&!action_widget(G::focus_button(graph)))return false;
            if(!layout_at(ui.context(),viewport,&nodes))return false;
            if(plainroot_ui_widget_accessibility_perform_action_v1(chart,PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)!=PLAINROOT_UI_RESULT_OK||
               !layout_at(ui.context(),viewport,&nodes))return false;
            plainroot_ui_rect_v1 r{},editor{};r.struct_size=sizeof(r);editor.struct_size=sizeof(editor);
            if(plainroot_ui_widget_bounds_v1(chart,&r)!=PLAINROOT_UI_RESULT_OK||
               plainroot_ui_widget_bounds_v1(G::disclosure(graph),&editor)!=PLAINROOT_UI_RESULT_OK)return false;
            if(!expect(chart==G::chart(graph)&&first_field==G::field(graph,0)&&G::fingerprint(graph)==expected&&
                G::sample_revision(graph)==revision&&r.width>=240.0F&&r.height>=240.0F&&r.x>=-0.5F&&r.x+r.width<=viewport[2]+0.5F,
                "stable graph geometry, source data and presentation-only revision"))return false;
            if(mode==1&&std::abs(editor.y-r.y)<1.0F&&editor.width>0)
              if(!expect(viewport[2]>=960.0F&&r.width+0.5F>=editor.width,"two-pane chart half share"))return false;
            const ExpectedFace actions[]={{"Plot","Plot"},{"Reset","Reset graph view"},{"Pan","Pan"},
                {mode==2?"Exit chart focus":"Focus chart",mode==2?"Exit chart focus":"Focus chart"},
                {"Inspect","Inspect graph"}};
            for(const auto& action:actions) {
              const auto* n=find_named_role(nodes,translated(action.name),PLAINROOT_UI_WIDGET_BUTTON);
              if(!n||!dc3_face(ui,const_cast<plainroot_ui_widget*>(n->widget),action.face,font,viewport)){
                std::fprintf(stderr,"graph action fit %s %s %.0f %.0fx%.0f\n",language,action.face,font,viewport[2],viewport[3]);
                return false;
              }
            }
            if(mode!=2){
              const auto* n=find_named_role(nodes,translated("Add function"),PLAINROOT_UI_WIDGET_BUTTON);
              if(!n||!dc3_face(ui,const_cast<plainroot_ui_widget*>(n->widget),"Add",font,viewport))return false;
            }
            if(plainroot_ui_widget_accessibility_perform_action_v1(chart,PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)!=PLAINROOT_UI_RESULT_OK||
                !layout_at(ui.context(),viewport,&nodes))return false;
            if(!graph_axes(ui,graph,viewport,font)){
              std::fprintf(stderr,"DC4 matrix %s %u %.0f %.0fx%.0f mode %d workload %d\n",language,color,font,viewport[2],viewport[3],mode,workload);
              return false;
            }
            std::printf("DC4_MATRIX\t%s\t%u\t%.0f\t%.0fx%.0f\t%d\t%d\tPASS\n",
                language,color,font,viewport[2],viewport[3],mode,workload);
          }
        }
  }
  return true;
}

bool same_graph_samples(const std::vector<plainroot_graph_sample_v1>& a,
                        const std::vector<plainroot_graph_sample_v1>& b) {
  if(a.size()!=b.size())return false;
  for(std::size_t i=0;i<a.size();++i)
    if(std::bit_cast<std::uint64_t>(a[i].x)!=std::bit_cast<std::uint64_t>(b[i].x)||
       std::bit_cast<std::uint64_t>(a[i].y)!=std::bit_cast<std::uint64_t>(b[i].y)||
       a[i].datum_id!=b[i].datum_id||a[i].valid!=b[i].valid) return false;
  return true;
}

bool graph_marker_witness(CalculatorUi& ui,CalculatorGraphView& graph,const std::array<float,4>& viewport) {
  using G=CalculatorGraphViewTestAccess;
  std::vector<AccessibleNode> nodes;
  if(!layout_at(ui.context(),viewport,&nodes))return false;
  plainroot_ui_rect_v1 bounds{};bounds.struct_size=sizeof(bounds);
  if(plainroot_ui_widget_bounds_v1(G::chart(graph),&bounds)!=PLAINROOT_UI_RESULT_OK)return false;
  GraphSnapshot frame{};
  if(!G::capture(graph,{bounds.x,bounds.y,bounds.width,bounds.height},&frame))return false;
  struct Primitive {std::uint32_t type;double x,y,w,h;};
  std::vector<Primitive> expected;
  const auto line=[&](double x1,double y1,double x2,double y2,double width){
    expected.push_back({PLAINROOT_RENDER_COMMAND_PATH_STROKE,std::min(x1,x2)-width/2,
      std::min(y1,y2)-width/2,std::abs(x2-x1)+width,std::abs(y2-y1)+width});
  };
  for(std::size_t series=0;series<G::series_count(graph);++series) {
    const auto samples=G::samples(graph,series);
    std::vector<std::uint64_t> used;
    for(double fraction:{0.25,0.5,0.75}) {
      const double target=std::lerp(frame.x.domain_min,frame.x.domain_max,fraction);
      double distance=std::numeric_limits<double>::infinity(),x=0,y=0;std::uint64_t id=0;
      for(const auto& s:samples) {
        if(!s.valid||std::find(used.begin(),used.end(),s.datum_id)!=used.end())continue;
        double sx=0,sy=0;
        if(!map_world_point(frame,s.x,s.y,&sx,&sy)||
           sx<frame.plot.x+5||sx>frame.plot.x+frame.plot.width-5||
           sy<frame.plot.y+5||sy>frame.plot.y+frame.plot.height-5)continue;
        if(std::abs(s.x-target)<distance){distance=std::abs(s.x-target);x=sx;y=sy;id=s.datum_id;}
      }
      if(!id)continue;
      used.push_back(id);
      switch(series) {
        case 0:expected.push_back({PLAINROOT_RENDER_COMMAND_ELLIPSE,x-4,y-4,8,8});break;
        case 1:expected.push_back({PLAINROOT_RENDER_COMMAND_RECTANGLE,x-4,y-4,8,8});break;
        case 2:line(x,y-4,x-4,y+4,1.8);line(x-4,y+4,x+4,y+4,1.8);line(x+4,y+4,x,y-4,1.8);break;
        case 3:line(x,y-4,x+4,y,1.8);line(x+4,y,x,y+4,1.8);line(x,y+4,x-4,y,1.8);line(x-4,y,x,y-4,1.8);break;
        case 4:line(x-4,y,x+4,y,2);line(x,y-4,x,y+4,2);break;
        case 5:line(x-4,y-4,x+4,y+4,2);line(x+4,y-4,x-4,y+4,2);break;
      }
    }
  }
  auto commands=std::unique_ptr<plainroot_render_command_list_v2,decltype(&plainroot_render_command_list_v2_destroy)>(
      plainroot_render_command_list_v2_create(),plainroot_render_command_list_v2_destroy);
  if(!commands||plainroot_ui_context_emit_v1(ui.context(),commands.get())!=PLAINROOT_UI_RESULT_OK)return false;
  std::vector<Primitive> actual;
  for(std::size_t i=0;i<plainroot_render_command_list_v2_count(commands.get());++i){
    plainroot_render_command_v2 command{};command.struct_size=sizeof(command);
    if(!plainroot_render_command_list_v2_get(commands.get(),i,&command))return false;
    const auto& c=command.base;
    if(c.x<frame.plot.x||c.y<frame.plot.y||c.x+c.width>frame.plot.x+frame.plot.width||
       c.y+c.height>frame.plot.y+frame.plot.height)continue;
    if(((c.type==PLAINROOT_RENDER_COMMAND_RECTANGLE||c.type==PLAINROOT_RENDER_COMMAND_ELLIPSE)&&
        std::abs(c.width-8.0F)<0.01F&&std::abs(c.height-8.0F)<0.01F)||
       (c.type==PLAINROOT_RENDER_COMMAND_PATH_STROKE&&(std::abs(c.corner_radius-1.8F)<0.01F||
        std::abs(c.corner_radius-2.0F)<0.01F)&&c.width<=11.0F&&c.height<=11.0F))
      actual.push_back({c.type,c.x,c.y,c.width,c.height});
  }
  if(!expect(actual.size()==expected.size()&&actual.size()<=72&&!actual.empty(),"bounded actual marker primitives")) {
    std::fprintf(stderr,"markers: actual %zu independent %zu\n",actual.size(),expected.size());return false;
  }
  for(std::size_t i=0;i<actual.size();++i){
    const auto a=actual[i],e=expected[i];
    if(!expect(a.type==e.type&&std::abs(a.x-e.x)<0.15&&std::abs(a.y-e.y)<0.15&&
        std::abs(a.w-e.w)<0.15&&std::abs(a.h-e.h)<0.15,"marker shape at actual stored sample"))return false;
  }
  return true;
}

bool test_dc4_state(const char* language) {
  using A=CalculatorUiTestAccess;using G=CalculatorGraphViewTestAccess;
  using Angle=CalculatorEngine::AngleUnit;
  const std::array<float,4> v{0,0,390,844};
  std::printf("DC4_LAYOUT\t%s\tsample=%zu\tgeometry=%zu\n",language,sizeof(plainroot_graph_sample_v1),sizeof(plainroot_graph_geometry_v1));
  for(int group=1;group<=24;++group) {
    CalculatorEngine engine;CalculatorUi ui;std::string error;
    if(!engine.initialize(&error)||!ui.initialize({},language,&engine,&error))return false;
    auto& graph=A::graph(ui);std::vector<AccessibleNode> nodes;
    ui.on_window_resize(v[2]);
    if(!layout_at(ui.context(),v,&nodes)||!switch_to(ui,"Graph",v,&nodes))return false;
    const auto layout=[&]{return layout_at(ui.context(),v,&nodes);};
    const auto field=[&](std::size_t index,std::string_view input){
      return plainroot_ui_widget_set_text_v1(G::field(graph,index),input.data(),input.size())==PLAINROOT_UI_RESULT_OK;
    };
    const auto plot=[&](std::string_view input){return field(0,input)&&G::plot(graph)&&layout();};
    const auto snapshot=[&](GraphSnapshot& s){
      plainroot_ui_rect_v1 b{};b.struct_size=sizeof(b);
      return plainroot_ui_widget_bounds_v1(G::chart(graph),&b)==PLAINROOT_UI_RESULT_OK&&
          G::capture(graph,{b.x,b.y,b.width,b.height},&s);
    };
    const auto inspect=[&]{return G::show_inspector(graph)&&layout();};
    const auto close=[&]{return plainroot_ui_context_dismiss_modal_immediately_v1(ui.context())==PLAINROOT_UI_RESULT_OK&&!G::inspector_open(graph)&&layout();};
    const auto select_middle=[&]{
      auto values=G::samples(graph,0);G::select(graph,values[values.size()/2].datum_id);
    };
    bool ok=false;
    if(group==1){
      auto data=G::samples(graph,0);auto def=G::definition(graph,0);
      ok=def&&def->raw=="x^2"&&def->angle==Angle::degrees&&data.size()==257&&
          data.front().x==-100&&data.front().y==10000&&data[128].x==0&&data[128].y==0&&
          G::selected(graph)==0;
    }else if(group==2){
      ok=plot("sin(x)")&&G::add(graph,"cos(x)")&&G::plot(graph)&&layout();
      auto one=G::samples(graph,0),two=G::samples(graph,1);
      ok=ok&&one.size()==257&&two.size()==257&&std::abs(one[128].y)<1e-12&&two[128].y==1&&
         G::definition(graph,0)->raw=="sin(x)"&&G::definition(graph,1)->raw=="cos(x)";
    }else if(group==3){
      auto original=G::samples(graph,0);const auto rev=G::sample_revision(graph);
      ok=true;for(int i=0;i<5;++i)ok=ok&&G::add(graph,"");
      ok=ok&&!G::add(graph,"")&&G::series_count(graph)==6&&G::sample_revision(graph)==rev&&
          same_graph_samples(original,G::samples(graph,0));
      G::remove(graph,1);ok=ok&&G::add(graph,"")&&!G::definition(graph,5)&&G::series_count(graph)==6;
    }else if(group==4){
      ok=plot("sin(x)")&&G::add(graph,"")&&G::plot(graph);
      const auto original=G::samples(graph,0);const auto rev=G::sample_revision(graph);
      ok=ok&&G::samples(graph,1).empty()&&!G::definition(graph,1)&&field(0,"sin()")&&
          !G::plot(graph)&&same_graph_samples(original,G::samples(graph,0))&&
          G::sample_revision(graph)==rev&&G::definition(graph,0)->raw=="sin(x)";
      ok=ok&&field(0,"")&&!G::plot(graph)&&G::sample_revision(graph)==rev;
    }else if(group==5){
      ok=plot(" sin(x) ");select_middle();const auto rev=G::sample_revision(graph);const auto data=G::samples(graph,0);
      ok=ok&&field(0,"cos(x)")&&inspect()&&text_value(G::inspector_text(graph,0))==" sin(x) "&&
          text_value(G::inspector_text(graph,1))=="sin(x)"&&close()&&G::sample_revision(graph)==rev&&same_graph_samples(data,G::samples(graph,0));
      ok=ok&&G::refresh(graph,true)&&G::definition(graph,0)->raw=="cos(x)"&&G::sample_revision(graph)!=rev;
    }else if(group==6){
      ok=plot("sin(x)")&&field(0,"sin()");
      graph.set_angle_unit(Angle::radians);
      ok=ok&&G::definition(graph,0)->angle==Angle::degrees;
      ok=ok&&field(0,"sin(x)")&&G::plot(graph)&&G::definition(graph,0)->angle==Angle::radians;
    }else if(group==7){
      ok=plot("sin(x)");auto rev=G::sample_revision(graph);
      G::zoom(graph,1.05);ok=ok&&G::sample_revision(graph)==rev;
      G::zoom(graph,1.25,false,true);G::pan(graph,0.0,0.1);ok=ok&&G::sample_revision(graph)==rev;
      G::pan(graph,3.0,0.0);ok=ok&&G::sample_revision(graph)!=rev;
      rev=G::sample_revision(graph);ok=ok&&G::refresh(graph,true)&&G::sample_revision(graph)!=rev;
    }else if(group==8){
      ok=plot("sin(x)")&&G::disclose(graph);
      auto* field_widget=G::field(graph,0);auto* chart=G::chart(graph);auto baseline=G::fingerprint(graph);
      ok=ok&&layout()&&plainroot_ui_widget_accessibility_perform_action_v1(
          field_widget,PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)==PLAINROOT_UI_RESULT_OK&&
          plainroot_ui_widget_accessible_select_text_v1(field_widget,5,1)==PLAINROOT_UI_RESULT_OK;
      plainroot_ui_accessible_details_v1 original_selection{};original_selection.struct_size=sizeof(original_selection);
      ok=ok&&plainroot_ui_widget_accessible_details_v1(field_widget,&original_selection)==PLAINROOT_UI_RESULT_OK&&
          original_selection.anchor_byte==5&&original_selection.caret_byte==1;
      ok=ok&&action_widget(G::focus_button(graph))&&layout_at(ui.context(),{0,0,1366,768},&nodes)&&
         G::chart_focus(graph)&&action_widget(G::focus_button(graph))&&layout()&&
         G::chart(graph)==chart&&G::field(graph,0)==field_widget&&G::fingerprint(graph)==baseline;
      // Reopening the stable editor preserves the actual UTF-8 selection and caret.
      plainroot_ui_accessible_details_v1 restored{};restored.struct_size=sizeof(restored);
      ok=ok&&plainroot_ui_widget_accessible_details_v1(field_widget,&restored)==PLAINROOT_UI_RESULT_OK&&
          restored.anchor_byte==original_selection.anchor_byte&&restored.caret_byte==original_selection.caret_byte;
      // Record the previous reference profile under the admitted 240-unit floor.
      ok=ok&&action_widget(G::focus_button(graph))&&layout_at(ui.context(),{0,0,358,760},&nodes);
      plainroot_ui_rect_v1 focused_chart{};focused_chart.struct_size=sizeof(focused_chart);
      ok=ok&&plainroot_ui_widget_bounds_v1(chart,&focused_chart)==PLAINROOT_UI_RESULT_OK&&focused_chart.height>=240.0F;
      std::printf("DC4_FOCUS_GEOMETRY\t%s\t%.1fx%.1f\n",language,focused_chart.width,focused_chart.height);
    }else if(group==9){
      ok=plot("sin(x)");
      for(const char* expr:{"cos(x)","x/100","-x/100","x^2/10000","-x^2/10000"})ok=ok&&G::add(graph,expr);
      ok=ok&&G::plot(graph)&&layout()&&graph_marker_witness(ui,graph,v);
      plainroot_ui_theme_v5 same{};same.struct_size=sizeof(same);
      if(plainroot_ui_theme_default_v5(PLAINROOT_UI_THEME_DARK,&same)!=PLAINROOT_UI_RESULT_OK)return false;
      const auto* color=same.base.base.colors[PLAINROOT_UI_COLOR_PRIMARY_V3];
      for(unsigned role:{PLAINROOT_UI_COLOR_SECONDARY_V3,PLAINROOT_UI_COLOR_TERTIARY_V3})
        std::copy_n(color,4,same.base.base.colors[role]);
      for(unsigned role:{PLAINROOT_UI_COLOR_INFO_V5,PLAINROOT_UI_COLOR_SUCCESS_V5,PLAINROOT_UI_COLOR_WARNING_V5})
        std::copy_n(color,4,same.status_colors[role-PLAINROOT_UI_COLOR_ROLE_COUNT_V3]);
      ok=ok&&plainroot_ui_context_set_theme_v5(ui.context(),&same)==PLAINROOT_UI_RESULT_OK&&graph_marker_witness(ui,graph,v);
    }else if(group==10){
      ok=plot("sin(x)")&&G::add(graph,"cos(x)")&&G::plot(graph)&&layout();select_middle();
      const auto rev=G::sample_revision(graph);auto expected=G::samples(graph,1)[128].datum_id;
      ok=ok&&action_widget(G::legend(graph,1))&&G::selected(graph)==expected&&G::sample_revision(graph)==rev;
      ok=ok&&action_widget(G::legend(graph,1))&&G::selected(graph)==expected;
      // A selected x beyond the visible domain does not establish a
      // preferred point for another series. Choose the first eligible x.
      const auto outgoing=G::samples(graph,1).back();
      G::select(graph,outgoing.datum_id);
      G::set_domain(graph,-50,50,-2,2);
      const auto values=G::samples(graph,0);
      const auto first=std::find_if(values.begin(),values.end(),[](const auto& value){
        return value.valid&&value.x>=-50&&value.x<=50;
      });
      ok=ok&&first!=values.end()&&layout()&&action_widget(G::legend(graph,0))&&
          G::selected(graph)==first->datum_id&&G::sample_revision(graph)==rev;
    }else if(group==11){
      ok=plot("sin(x)");auto sample=G::samples(graph,0)[11];G::select(graph,sample.datum_id);
      ok=ok&&inspect();
      for(std::size_t i=0;i<2;++i){
        const auto text=text_value(G::inspector_text(graph,i+2));double decoded=0;
        const auto parsed=std::from_chars(text.data(),text.data()+text.size(),decoded);
        ok=ok&&parsed.ec==std::errc{}&&parsed.ptr==text.data()+text.size()&&
           std::bit_cast<std::uint64_t>(decoded)==std::bit_cast<std::uint64_t>(i?sample.y:sample.x);
      }ok=ok&&close();
      G::seed_negative_zero(graph);
      ok=ok&&inspect()&&text_value(G::inspector_text(graph,2))=="-0"&&
          text_value(G::inspector_text(graph,3))=="-0"&&close();
    }else if(group==12){
      ok=plot(" sin(x) ");select_middle();
      ok=ok&&field(0,"sin()");graph.set_angle_unit(Angle::radians);
      G::set_domain(graph,1,2,1,2);
      ok=ok&&inspect()&&text_value(G::inspector_text(graph,0))==" sin(x) "&&
          text_value(G::inspector_status(graph)).find(translated("The selected sample is outside the visible range."))!=std::string::npos&&close();
      G::remove(graph,0);ok=ok&&G::add(graph,"x")&&inspect()&&text_value(G::inspector_text(graph,2)).empty()&&close();
      G::seed_revision(graph,std::numeric_limits<std::uint64_t>::max());
      ok=ok&&G::plot(graph)&&G::sample_revision(graph)==1&&G::definition(graph,0)->revision==1;
    }else if(group==13){
      ok=plot(" sin(x) ");select_middle();const auto before=G::fingerprint(graph);
      ok=ok&&inspect()&&copy_value(ui,G::inspector_text(graph,0),G::inspector_block(graph,0)," sin(x) ",v)&&
          close()&&G::fingerprint(graph)==before;
    }else if(group==14){
      ok=plot("sin(x)")&&graph_axes(ui,graph,v,16);
      ok=ok&&layout_at(ui.context(),{0,0,768,1024},&nodes)&&graph_axes(ui,graph,{0,0,768,1024},16);
    }else if(group==15){
      ok=plot("sin(x)");
      for(const auto limits:{std::array<double,4>{0,1e-8,0,1e-8},{1e12,1e12+2,-1e-8,1e-8},{-1e100,1e100,-1e100,1e100}}){
        G::seed_axis_data(graph,limits[0],limits[1],limits[2],limits[3]);
        if(!graph_axes(ui,graph,v,16,false)) {
          std::fprintf(stderr,"extreme axis %.17g %.17g %.17g %.17g\n",limits[0],limits[1],limits[2],limits[3]);
          ok=false;
        }
      }
    }else if(group==16||group==17){
      ok=plot("sin(x)");
      if(group==16){
        plainroot_ui_theme_v5 enlarged{};enlarged.struct_size=sizeof(enlarged);
        ok=ok&&plainroot_ui_theme_default_v5(PLAINROOT_UI_THEME_DARK,&enlarged)==PLAINROOT_UI_RESULT_OK;
        enlarged.base.base.base.base.font_size=32;
        ok=ok&&plainroot_ui_context_set_theme_v5(ui.context(),&enlarged)==PLAINROOT_UI_RESULT_OK&&
            layout()&&graph_axes(ui,graph,v,32);
      }
      GraphSnapshot before{},after{};
      ok=ok&&snapshot(before);
      const double x=before.plot.x+before.plot.width*0.73,y=before.plot.y+before.plot.height*0.36;
      double wx=0,wy=0;ok=ok&&world_at_point(before,x,y,&wx,&wy);
      plainroot_ui_scroll_input_v1 input{};input.struct_size=sizeof(input);
      input.x=x;input.y=y;input.modifiers=PLAINROOT_UI_MODIFIER_CONTROL;
      input.delta_y=group==16?5:0;input.delta_x=group==17?5:0;
      ok=ok&&plainroot_ui_context_handle_scroll_v2(ui.context(),&input)==PLAINROOT_UI_RESULT_OK&&layout()&&snapshot(after);
      double ax=0,ay=0;ok=ok&&map_world_point(after,wx,wy,&ax,&ay);
      if(group==16)ok=ok&&std::abs(ax-x)<=0.5&&std::abs(ay-y)<=0.5&&
         std::abs((after.x.domain_max-after.x.domain_min)/(before.x.domain_max-before.x.domain_min)-1.0/1.05)<1e-8;
      else ok=ok&&after.x.domain_min==before.x.domain_min&&after.y.domain_min==before.y.domain_min;
    }else if(group==18||group==19){
      ok=plot("sin(x)");select_middle();GraphSnapshot before{},after{};ok=ok&&snapshot(before);
      float x=before.plot.x+before.plot.width/2,y=before.plot.y+before.plot.height/2;
      const auto selected=G::selected(graph);
      if(group==18){
        for(auto type:{PLAINROOT_UI_EVENT_POINTER_DOWN,PLAINROOT_UI_EVENT_POINTER_MOVE,PLAINROOT_UI_EVENT_POINTER_UP}){
          plainroot_ui_event_v1 event{};event.struct_size=sizeof(event);event.type=type;
          event.x=x+(type==PLAINROOT_UI_EVENT_POINTER_DOWN?0:8);event.y=y;
          std::uint8_t handled=0;
          ok=ok&&plainroot_ui_context_handle_event_v2(ui.context(),&event,&handled)==PLAINROOT_UI_RESULT_OK&&handled;
        }ok=ok&&layout()&&snapshot(after)&&before.x.domain_min!=after.x.domain_min;
      }else{
        std::uint8_t delivered=0;
        ok=ok&&plainroot_ui_context_handle_middle_v1(ui.context(),PLAINROOT_UI_MIDDLE_BEGIN,x,y,&delivered)==PLAINROOT_UI_RESULT_OK&&delivered&&
          plainroot_ui_context_handle_middle_v1(ui.context(),PLAINROOT_UI_MIDDLE_UPDATE,x+8,y+6,&delivered)==PLAINROOT_UI_RESULT_OK&&delivered&&
          plainroot_ui_context_handle_middle_v1(ui.context(),PLAINROOT_UI_MIDDLE_CANCEL,x+8,y+6,&delivered)==PLAINROOT_UI_RESULT_OK&&
          layout()&&snapshot(after)&&before.x.domain_min==after.x.domain_min&&G::selected(graph)==selected;
      }
    }else if(group==20){
      ok=plot("sin(x)")&&plainroot_ui_widget_accessibility_perform_action_v1(G::chart(graph),PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)==PLAINROOT_UI_RESULT_OK;
      send_key(ui,PLAINROOT_UI_KEY_HOME);auto first=G::selected(graph);send_key(ui,PLAINROOT_UI_KEY_END);ok=ok&&first!=G::selected(graph);
      GraphSnapshot before{},after{};ok=ok&&layout()&&snapshot(before)&&action_widget(G::focus_button(graph))&&layout();
      ok=ok&&expect(activate(find_named(nodes,translated("Pan"))),"open named Pan menu")&&layout();
      std::vector<AccessibleNode> options;
      collect_accessible_nodes(G::pan_menu(graph),&options);
      ok=ok&&expect(activate(find_named(options,translated("Pan up"))),"activate Pan up")&&layout()&&snapshot(after);
      ok=ok&&std::abs(after.y.domain_min-(before.y.domain_min-0.1*(before.y.domain_max-before.y.domain_min)))<1e-7;
    }else if(group==21){
      ok=plot("sin(x)")&&plainroot_ui_widget_accessibility_perform_action_v1(G::chart(graph),PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)==PLAINROOT_UI_RESULT_OK&&layout()&&focused(G::chart(graph));
      G::remove(graph,0);ok=ok&&layout()&&focused(G::chart(graph))&&G::series_count(graph)==0&&
         find_named(nodes,translated("Enter a function and choose Plot."))!=nullptr;
    }else if(group==22){
      ok=plot("sin(x)");select_middle();const auto graph_before=G::fingerprint(graph);const auto math=A::state(ui);
      ok=ok&&inspect()&&!G::show_inspector(graph)&&!A::show_sheet(ui)&&!A::show_memory(ui);
      send_shortcut(ui,"insert-57-0");send_shortcut(ui,"calculate-enter");
      ok=ok&&close()&&graph_before==G::fingerprint(graph)&&math==A::state(ui);
    }else if(group==23){
      ok=plot("sin(x)");select_middle();auto data=G::samples(graph,0);auto rev=G::sample_revision(graph);
      ok=ok&&field(0,"sin()")&&!G::plot(graph)&&!G::refresh(graph,true)&&
          same_graph_samples(data,G::samples(graph,0))&&G::definition(graph,0)->raw=="sin(x)"&&G::sample_revision(graph)==rev;
    }else{
      ok=plot("sin(x)")&&field(0,"sin()");select_middle();auto rev=G::sample_revision(graph);
      const auto before=G::fingerprint(graph);const auto math=A::state(ui);
      for(auto viewport : {v,std::array<float,4>{0,0,360,520},{0,0,768,1024},{0,0,1366,768}}){
        ui.on_window_resize(viewport[2]);ok=ok&&layout_at(ui.context(),viewport,&nodes)&&
            action_widget(G::focus_button(graph))&&layout_at(ui.context(),viewport,&nodes)&&
            action_widget(G::focus_button(graph))&&layout_at(ui.context(),viewport,&nodes);
      }ok=ok&&inspect()&&close()&&A::show_sheet(ui)&&
          plainroot_ui_context_dismiss_modal_immediately_v1(ui.context())==PLAINROOT_UI_RESULT_OK&&
          G::sample_revision(graph)==rev&&G::fingerprint(graph)==before&&A::state(ui)==math;
    }
    char id[8]{};std::snprintf(id,sizeof(id),"B%02d",group);
    if(!expect(ok,id))return false;
    std::printf("DC4_STATE\t%s\t%s\tPASS\n",language,id);
  }
  return true;
}

bool extension_state(CalculatorUi& ui, bool enabled, bool graph) {
  using A=CalculatorUiTestAccess;
  uint32_t selected=0,active=999,has=0;
  int32_t route=-1;
  uint8_t panel=0,chip=0,angle=0,memory=0;
  return expect(A::workspace(ui)==(graph?2:0) && A::scientific_enabled(ui)==enabled &&
      plainroot_ui_dropdown_get_value_v1(A::selector(ui),&route,&has)==PLAINROOT_UI_RESULT_OK && has && route==(graph?2:0) &&
      plainroot_ui_chip_get_selected_v1(A::scientific_toggle(ui),&selected)==PLAINROOT_UI_RESULT_OK && selected==enabled &&
      plainroot_ui_view_switcher_get_active_v1(A::switcher(ui),&active)==PLAINROOT_UI_RESULT_OK && active==(graph?1U:0U) &&
      plainroot_ui_widget_get_visible_v1(A::scientific(ui),&panel)==PLAINROOT_UI_RESULT_OK && panel==(!graph&&enabled) &&
      plainroot_ui_widget_get_visible_v1(A::scientific_toggle(ui),&chip)==PLAINROOT_UI_RESULT_OK && chip==!graph &&
      plainroot_ui_widget_get_visible_v1(A::angle(ui),&angle)==PLAINROOT_UI_RESULT_OK && angle==!graph &&
      plainroot_ui_widget_get_visible_v1(A::memory_button(ui),&memory)==PLAINROOT_UI_RESULT_OK && memory==!graph,
      "committed view, activation, selector, chip, child and toolbar visibility");
}

bool set_extension(CalculatorUi& ui,bool enabled,const std::array<float,4>& viewport,
                   std::vector<AccessibleNode>& nodes) {
  using A=CalculatorUiTestAccess;
  if(A::scientific_enabled(ui)!=enabled && !action_widget(A::scientific_toggle(ui))) return false;
  return layout_at(ui.context(),viewport,&nodes)&&extension_state(ui,enabled,false);
}

std::vector<std::uint64_t> accessible_ids(const std::vector<AccessibleNode>& nodes) {
  std::vector<std::uint64_t> ids;
  for(const auto& node:nodes) {
    std::uint64_t id=0;
    if(plainroot_ui_widget_get_accessibility_id_v1(node.widget,&id)==PLAINROOT_UI_RESULT_OK)ids.push_back(id);
  }
  return ids;
}

bool toolbar_fit(CalculatorUi& ui,const std::array<float,4>& viewport,float font,
                 std::vector<AccessibleNode>& nodes) {
  using A=CalculatorUiTestAccess;
  const std::array<std::pair<plainroot_ui_widget*,std::string>,4> faces{{
    {A::selector(ui),translated("Standard")},
    {A::scientific_toggle(ui),std::string(" ")+translated("Scientific")+" "},
    {A::angle(ui),"DEG"},{A::memory_button(ui),"M"}}};
  for(const auto& [widget,face]:faces) {
    if(!expect(plainroot_ui_widget_accessibility_perform_action_v1(widget,PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)==PLAINROOT_UI_RESULT_OK,"focus ordinary toolbar item") ||
       !layout_at(ui.context(),viewport,&nodes)||!text_ink_fits(ui.context(),widget,face,widget==A::scientific_toggle(ui)?font*14.0F/16.0F:font))return false;
  }
  return true;
}

bool test_dc4a_matrix(const char* language) {
  using A=CalculatorUiTestAccess;using G=CalculatorGraphViewTestAccess;
  constexpr std::array<std::array<float,4>,4> viewports{{{0,0,360,520},{0,0,390,844},{0,0,768,1024},{0,0,1366,768}}};
  for(auto color:{PLAINROOT_UI_THEME_LIGHT,PLAINROOT_UI_THEME_DARK})
    for(float font:{16.0F,24.0F,32.0F})
      for(const auto& viewport:viewports) {
        CalculatorEngine engine;CalculatorUi ui;std::string error;
        if(!engine.initialize(&error)||!ui.initialize({},language,&engine,&error))return false;
        plainroot_ui_theme_v5 theme{};theme.struct_size=sizeof(theme);
        if(plainroot_ui_theme_default_v5(color,&theme)!=PLAINROOT_UI_RESULT_OK)return false;
        theme.base.base.base.base.font_size=font;
        if(plainroot_ui_context_set_theme_v5(ui.context(),&theme)!=PLAINROOT_UI_RESULT_OK)return false;
        ui.on_window_resize(viewport[2]);std::vector<AccessibleNode> nodes;
        if(!layout_at(ui.context(),viewport,&nodes)||!extension_state(ui,false,false))return false;
        auto* key=find_named(nodes,"7");if(!key)return false;
        const auto* arithmetic=key->widget;
        const auto* chip=A::scientific_toggle(ui);
        auto& graph=A::graph(ui);const auto graph_before=G::composition_fingerprint(graph);
        A::text(ui,"128*4.5");A::action(ui,CalculatorUi::KeyAction::evaluate);
        const auto before=A::composition_state(ui);
        if(!expect(A::state(ui)[1]=="576"&&A::history_size(ui)==1,"matrix ordinary math oracle"))return false;
        const auto report=[&](int i){std::printf("CA_MATRIX\t%s\t%s\t%.0f\t%.0fx%.0f\tCA-M%02d\tPASS\n",language,color==PLAINROOT_UI_THEME_LIGHT?"light":"dark",font,viewport[2],viewport[3],i);};
        const auto ordinary=[&](bool enabled){
          const bool correct=extension_state(ui,enabled,false)&&toolbar_fit(ui,viewport,font,nodes)&&
             keypad_geometry(nodes,viewport[2],enabled,font)&&find_named(nodes,"7")&&find_named(nodes,"7")->widget==arithmetic&&
             A::scientific_toggle(ui)==chip&&A::composition_state(ui)==before&&G::composition_fingerprint(graph)==graph_before;
          return expect(correct,"ordinary geometry, stable controls and byte fingerprints");
        };
        if(!ordinary(false)||!verify_faces(ui,viewport,nodes,basic_faces,std::size(basic_faces),font))return false;
        if(!expect(find_named(nodes,translated("Sine"))==nullptr,"hidden bank omitted"))return false;
        report(1);
        if(!set_extension(ui,true,viewport,nodes)||!ordinary(true))return false;
        std::vector<AccessibleNode> science;collect_accessible_nodes(A::scientific(ui),&science);
        if(!verify_faces(ui,viewport,science,scientific_faces,std::size(scientific_faces),font)||
           !verify_faces(ui,viewport,nodes,basic_faces,std::size(basic_faces),font))return false;
        report(2);
        if(!switch_to(ui,"Graph",viewport,&nodes)||!extension_state(ui,true,true)||
           !expect(find_named(nodes,translated("Scientific controls"))==nullptr && find_named(nodes,translated("Function plot")),"specialized Graph controls"))return false;
        // Exercise a real changed layout and theme before restoring the ordinary view.
        plainroot_ui_theme_v5 alternate{};alternate.struct_size=sizeof(alternate);
        if(plainroot_ui_theme_default_v5(color==PLAINROOT_UI_THEME_LIGHT?PLAINROOT_UI_THEME_DARK:PLAINROOT_UI_THEME_LIGHT,&alternate)!=PLAINROOT_UI_RESULT_OK)return false;
        alternate.base.base.base.base.font_size=font;
        ui.on_window_resize(768);
        if(plainroot_ui_context_set_theme_v5(ui.context(),&alternate)!=PLAINROOT_UI_RESULT_OK||
           !layout_at(ui.context(),{0,0,768,1024},&nodes)||
           plainroot_ui_context_set_theme_v5(ui.context(),&theme)!=PLAINROOT_UI_RESULT_OK)return false;
        ui.on_window_resize(viewport[2]);
        // Select only the actual view; do not reconstruct E through the legacy helper.
        if(plainroot_ui_dropdown_set_value_v1(A::selector(ui),0)!=PLAINROOT_UI_RESULT_OK||!layout_at(ui.context(),viewport,&nodes)||!ordinary(true))return false;
        report(3);
        if(!set_extension(ui,false,viewport,nodes)||!switch_to(ui,"Graph",viewport,&nodes)||!extension_state(ui,false,true)||
           plainroot_ui_dropdown_set_value_v1(A::selector(ui),0)!=PLAINROOT_UI_RESULT_OK||!layout_at(ui.context(),viewport,&nodes)||!ordinary(false)||
           !expect(find_named(nodes,translated("Sine"))==nullptr,"collapsed bank excluded after return"))return false;
        report(4);
      }
  return true;
}

bool test_dc4a_state(const char* language) {
  using A=CalculatorUiTestAccess;using G=CalculatorGraphViewTestAccess;
  using Action=CalculatorUi::KeyAction;using Angle=CalculatorEngine::AngleUnit;
  const std::array<float,4> v{0,0,390,844};
  const std::string degree=std::string_view(language).starts_with("ru")?"интервал(0.70710678; 0.70710679)":"interval(0.70710678; 0.70710679)";
  const std::string rad=std::string_view(language).starts_with("ru")?"интервал(0.85090352; 0.85090353)":"interval(0.85090352; 0.85090353)";
  for(int group=1;group<=20;++group) {
    CalculatorEngine engine;CalculatorUi ui;std::string error;
    if(!engine.initialize(&error)||!ui.initialize({},language,&engine,&error))return false;
    ui.on_window_resize(v[2]);std::vector<AccessibleNode> nodes;
    auto& graph=A::graph(ui);
    const auto layout=[&]{return layout_at(ui.context(),v,&nodes);};
    const auto toggle=[&](bool enabled){return set_extension(ui,enabled,v,nodes);};
    const auto route=[&](int id){return plainroot_ui_dropdown_set_value_v1(A::selector(ui),id)==PLAINROOT_UI_RESULT_OK&&layout();};
    const auto act=[&](Action a){A::action(ui,a);};
    const auto calc=[&](std::string_view expr){act(Action::clear);A::text(ui,expr);act(Action::evaluate);};
    const auto state=[&]{return A::state(ui);};
    const auto full=[&]{return A::composition_state(ui);};
    const auto fingerprint=[&]{return G::composition_fingerprint(graph);};
    const auto close=[&]{return plainroot_ui_context_dismiss_modal_immediately_v1(ui.context())==PLAINROOT_UI_RESULT_OK&&layout();};
    const auto open_history=[&]{return A::show_sheet(ui)&&layout();};
    const auto history_detail=[&]{return action_widget(A::history_tile(ui,0))&&layout()&&action_widget(A::history_inspect(ui))&&layout();};
    const auto focus=[&](plainroot_ui_widget* w){return plainroot_ui_widget_accessibility_perform_action_v1(w,PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)==PLAINROOT_UI_RESULT_OK&&layout()&&focused(w);};
    const auto set_field=[&](std::string_view value){return plainroot_ui_widget_set_text_v1(G::field(graph,0),value.data(),value.size())==PLAINROOT_UI_RESULT_OK;};
    if(!layout()||!extension_state(ui,false,false))return false;
    bool ok=false;
    if(group==1) {
      const auto def=G::definition(graph,0);const auto samples=G::samples(graph,0);
      ok=def&&def->raw=="x^2"&&def->angle==Angle::degrees&&G::sample_revision(graph)==1&&samples.size()==257&&samples.front().y==10000&&samples[128].y==0&&
          plainroot_ui_dropdown_set_value_v1(A::selector(ui),1)!=PLAINROOT_UI_RESULT_OK&&extension_state(ui,false,false)&&
          action_widget(A::selector(ui))&&layout()&&find_named_role(nodes,translated("Standard"),PLAINROOT_UI_WIDGET_LIST_BOX_OPTION)&&find_named_role(nodes,translated("Graph"),PLAINROOT_UI_WIDGET_LIST_BOX_OPTION)&&!find_named_role(nodes,translated("Scientific"),PLAINROOT_UI_WIDGET_LIST_BOX_OPTION);
    } else if(group==2) {
      const auto collapsed=accessible_ids(nodes); const auto before=full();const auto g=fingerprint();
      ok=toggle(true);const auto expanded=accessible_ids(nodes);
      for(int i=0;i<20&&ok;++i)ok=toggle(false)&&accessible_ids(nodes)==collapsed&&toggle(true)&&accessible_ids(nodes)==expanded;
      ok=ok&&A::binding_count(ui)==46&&full()==before&&fingerprint()==g;
    } else if(group==3) {
      const auto before=full();const auto g=fingerprint();ok=true;
      for(bool e:{false,true})ok=ok&&toggle(e)&&route(2)&&extension_state(ui,e,true)&&route(2)&&route(0)&&extension_state(ui,e,false);
      ok=ok&&full()==before&&fingerprint()==g;
    } else if(group==4) {
      calc("128*4.5");const auto before=full();ok=state()[1]=="576"&&toggle(true)&&toggle(false)&&full()==before;
      A::text(ui,"+");A::text(ui,"4");act(Action::evaluate);ok=ok&&state()[0]=="576+4"&&state()[1]=="580"&&A::history_size(ui)==2;
    } else if(group==5) {
      calc("sin(45)");const auto before=full();ok=state()[1]==degree&&toggle(true)&&toggle(false)&&full()==before;
      act(Action::toggle_angle_unit);ok=ok&&state()[1]==degree&&A::context_text(ui)==translated("Result evaluated with degrees. Current mode: radians.")&&toggle(true);
      act(Action::evaluate);ok=ok&&state()[1]==rad&&A::history_angle(ui,0)==Angle::radians;
    } else if(group==6) {
      calc("sin()");const auto invalid=full();ok=state()[4]=="0"&&toggle(true)&&toggle(false)&&full()==invalid;
      send_shortcut(ui,"clear-escape");send_shortcut(ui,"insert-1633-0");send_shortcut(ui,"insert-1778-0");send_shortcut(ui,"insert-43-0");
      ok=ok&&state()[0]=="١۲+";send_shortcut(ui,"erase-backspace");ok=ok&&state()[0]=="١۲";
      send_shortcut(ui,"clear-escape");ok=ok&&state()[0].empty()&&state()[4]=="0";
    } else if(group==7) {
      ok=toggle(true);
      constexpr std::array<const char*,20> tokens{"(",")","sin(","cos(","tan(","asin(","acos(","atan(","ln(","log(","sqrt(","^2","^(","1/(","pi","e","!","%","abs(","exp("};
      std::vector<AccessibleNode> science;collect_accessible_nodes(A::scientific(ui),&science);
      std::vector<plainroot_ui_widget*> keys;
      for(std::size_t i=0;i<tokens.size()&&ok;++i) {
        const auto* n=find_named_role(science,translated(scientific_faces[i].name),PLAINROOT_UI_WIDGET_BUTTON);
        if(!n){ok=false;break;}auto* key=const_cast<plainroot_ui_widget*>(n->widget);keys.push_back(key);
        act(Action::clear);ok=focus(key)&&action_widget(key)&&state()[0]==tokens[i];
      }
      act(Action::clear);
      if(ok&&!keys.empty()) {
        ok=focus(keys[2]);plainroot_ui_rect_v1 r{};r.struct_size=sizeof(r);
        ok=ok&&plainroot_ui_widget_visual_bounds_v1(keys[2],&r)==PLAINROOT_UI_RESULT_OK;
        plainroot_ui_event_v1 event{};event.struct_size=sizeof(event);event.type=PLAINROOT_UI_EVENT_POINTER_DOWN;event.x=r.x+r.width/2;event.y=r.y+r.height/2;
        uint8_t handled=0;const auto pressed=full();
        const auto down=plainroot_ui_context_handle_event_v2(ui.context(),&event,&handled);
        plainroot_ui_accessibility_info_v1 pressed_info{};pressed_info.struct_size=sizeof(pressed_info);
        ok=ok&&expect(down==PLAINROOT_UI_RESULT_OK&&plainroot_ui_widget_accessibility_v1(keys[2],&pressed_info)==PLAINROOT_UI_RESULT_OK&&(pressed_info.state&PLAINROOT_UI_WIDGET_STATE_PRESSED),"actual visible Scientific pointer owner");
        A::request_extension(ui,false);ok=ok&&layout();event.type=PLAINROOT_UI_EVENT_POINTER_UP;
        const auto up=plainroot_ui_context_handle_event_v2(ui.context(),&event,&handled);
        ok=ok&&expect(up==PLAINROOT_UI_RESULT_OK&&full()==pressed,"released hidden owner cannot activate");
        if(!ok)std::fprintf(stderr,"CA07 pointer %.1f %.1f down %d up %d handled %u old %s actual %s\n",event.x,event.y,down,up,handled,pressed[0].c_str(),full()[0].c_str());
      }
      ok=ok&&toggle(false);const auto before=full();
      for(std::size_t i=0;i<keys.size();++i){(void)action_widget(keys[i]);A::stale_key(ui,i);}
      ok=ok&&full()==before&&find_named(nodes,translated("Sine"))==nullptr;
      send_shortcut(ui,"insert-40-0");send_shortcut(ui,"insert-94-0");ok=ok&&state()[0]=="(^";
    } else if(group==8) {
      ok=toggle(true);bool below=false,above=false;
      for(float width:{711.0F,712.0F,713.0F,714.0F,716.0F,720.0F,768.0F,1366.0F}) {
        ui.on_window_resize(width);ok=ok&&layout_at(ui.context(),{0,0,width,1024},&nodes)&&keypad_geometry(nodes,width,true,16);
        plainroot_ui_rect_v1 padding{};padding.struct_size=sizeof(padding);
        const auto* sine=find_named(nodes,translated("Sine"));const auto* seven=find_named(nodes,"7");
        ok=ok&&plainroot_ui_widget_bounds_v1(A::page_padding(ui),&padding)==PLAINROOT_UI_RESULT_OK&&sine&&seven;
        if(!ok)break;
        const float inner=padding.width-2.0F*std::max(16.0F,(width-976.0F)/2.0F);
        const bool stacked=sine->bounds.y<seven->bounds.y-180.0F;
        if(inner<680.0F){below=true;ok=ok&&stacked;}else{above=true;ok=ok&&!stacked;}
        std::printf("CA_FIT\t%s\t%.0f\t%.2f\t%s\n",language,width,inner,stacked?"stack":"side-by-side");
      }
      ok=ok&&below&&above;
      plainroot_ui_theme_v5 theme{};theme.struct_size=sizeof(theme);ok=ok&&plainroot_ui_theme_default_v5(PLAINROOT_UI_THEME_DARK,&theme)==PLAINROOT_UI_RESULT_OK;
      theme.base.base.base.base.font_size=32;ui.on_window_resize(768);ok=ok&&plainroot_ui_context_set_theme_v5(ui.context(),&theme)==PLAINROOT_UI_RESULT_OK&&layout_at(ui.context(),{0,0,768,1024},&nodes)&&keypad_geometry(nodes,768,true,32);
    } else if(group==9) {
      ok=toggle(true);auto* sine=const_cast<plainroot_ui_widget*>(find_named(nodes,translated("Sine"))->widget);
      ok=ok&&focus(sine);A::request_extension(ui,false);ok=ok&&layout()&&focused(A::scientific_toggle(ui))&&!focused(sine);
      auto* key=const_cast<plainroot_ui_widget*>(find_named(nodes,"7")->widget);ok=ok&&focus(key);A::request_extension(ui,true);
      ok=ok&&layout()&&focused(key);ui.on_window_resize(768);ok=ok&&layout_at(ui.context(),{0,0,768,1024},&nodes)&&focused(key);
    } else if(group==10) {
      ok=route(2)&&G::disclose(graph)&&layout()&&set_field("sin(x)")&&focus(G::field(graph,0))&&
        plainroot_ui_widget_accessible_select_text_v1(G::field(graph,0),5,1)==PLAINROOT_UI_RESULT_OK;
      const auto before=fingerprint();ok=ok&&route(0)&&toggle(true)&&route(2)&&fingerprint()==before;
      plainroot_ui_accessible_details_v1 detail{};detail.struct_size=sizeof(detail);
      ok=ok&&plainroot_ui_widget_accessible_details_v1(G::field(graph,0),&detail)==PLAINROOT_UI_RESULT_OK&&detail.anchor_byte==5&&detail.caret_byte==1;
    } else if(group==11) {
      calc("1-1");act(Action::memory_store);ok=state()[2]=="0"&&state()[3]=="1"&&toggle(true)&&action_widget(A::memory_button(ui))&&layout();
      uint32_t open=0;ok=ok&&plainroot_ui_menu_get_open_v1(A::menu(ui),&open)==PLAINROOT_UI_RESULT_OK&&open&&route(2)&&plainroot_ui_menu_get_open_v1(A::menu(ui),&open)==PLAINROOT_UI_RESULT_OK&&!open;
      const auto before=full();A::stale_key(ui,41);ok=ok&&full()==before&&route(0)&&toggle(false)&&A::show_memory(ui)&&layout()&&copy_value(ui,A::memory_text(ui),A::memory_block(ui),"0",v)&&close();
      act(Action::clear);A::text(ui,"7+");act(Action::memory_recall);ok=ok&&state()[0]=="7+0";act(Action::memory_clear);ok=ok&&state()[3]=="0";
    } else if(group==12) {
      calc("128*4.5");calc("7+8");ok=toggle(true)&&open_history()&&history_detail()&&A::transfer_fixture(ui,0)&&close()&&state()[0]=="7+8"&&state()[4]=="0"&&A::history_size(ui)==2;
      ok=ok&&open_history()&&history_detail()&&A::transfer_fixture(ui,1)&&close()&&state()[0]=="15"&&A::history_size(ui)==2;
      ok=ok&&open_history()&&history_detail()&&A::transfer_fixture(ui,2)&&close()&&state()[1]=="15"&&A::history_size(ui)==3&&extension_state(ui,true,false);
    } else if(group==13) {
      calc("128*4.5");const auto g=fingerprint();ok=true;
      for(bool e:{false,true}) {
        ok=ok&&toggle(e)&&route(2)&&open_history()&&history_detail()&&!ui_enabled(A::history_button(ui,0))&&!ui_enabled(A::history_button(ui,1))&&!ui_enabled(A::history_button(ui,2))&&
           copy_value(ui,A::history_value(ui,true),A::history_block(ui,true),"576",v)&&close()&&route(0);
      }
      ok=ok&&route(2)&&open_history()&&action_widget(A::history_clear(ui))&&layout()&&action_widget(A::history_cancel(ui))&&layout()&&action_widget(A::history_clear(ui))&&layout()&&action_widget(A::history_confirm(ui))&&close()&&A::history_size(ui)==0&&fingerprint()==g;
    } else if(group==14) {
      calc("7+8");ok=toggle(true);
      auto blocked=[&](bool is_graph){const auto before=full();const auto g=fingerprint();A::request_extension(ui,false);const auto status=plainroot_ui_dropdown_set_value_v1(A::selector(ui),is_graph?0:2);send_shortcut(ui,"clear-escape");return status==PLAINROOT_UI_RESULT_OK&&extension_state(ui,true,is_graph)&&full()==before&&fingerprint()==g;};
      const auto request_dismiss=[&]{
        // Finish the entrance animation so an exit has a nonzero duration.
        for(int frame=0;frame<120;++frame) {
          uint32_t redraw=0,active=0;
          if(plainroot_ui_context_advance_animations_v1(ui.context(),.016F,&redraw,&active)!=PLAINROOT_UI_RESULT_OK)return false;
          if(!active)break;
        }
        return plainroot_ui_context_dismiss_modal_v1(ui.context())==PLAINROOT_UI_RESULT_OK;
      };
      ok=ok&&expect(open_history()&&blocked(false)&&request_dismiss()&&A::history_open(ui)&&blocked(false)&&finish_sheet(ui)&&layout(),"History active and dismissing route/extension guard");
      ok=ok&&expect(A::show_memory(ui)&&layout()&&blocked(false)&&request_dismiss()&&A::memory_open(ui)&&blocked(false)&&close(),"Memory active and dismissing route/extension guard");
      ok=ok&&expect(A::show_inspector(ui)&&layout()&&blocked(false)&&request_dismiss()&&A::inspector_open(ui)&&blocked(false)&&close(),"Calculation inspector active and dismissing guard");
      ok=ok&&expect(route(2)&&G::show_inspector(graph)&&layout()&&blocked(true)&&request_dismiss()&&G::inspector_open(graph)&&blocked(true)&&close(),"Graph inspector active and dismissing guard");
    } else if(group==15) {
      calc("7+8");ok=toggle(true)&&open_history()&&history_detail();const auto before=state();
      ok=ok&&A::wrong_activation_completion(ui)&&close()&&state()==before;
      for(auto reason:{PLAINROOT_TOOLKIT_SHEET_DISMISS_ESCAPE,PLAINROOT_TOOLKIT_SHEET_DISMISS_PROGRAMMATIC}) {
        ok=ok&&open_history()&&history_detail()&&A::transfer_fixture(ui,0,PLAINROOT_TOOLKIT_WINDOW_CLOSE_REQUESTED,18,reason)&&close()&&state()==before;
      }
    } else if(group==16) {
      ok=toggle(true)&&focus(A::scientific_toggle(ui));const auto before=full();
      ok=ok&&open_history()&&!A::show_memory(ui)&&!A::show_inspector(ui);A::request_extension(ui,false);ok=ok&&extension_state(ui,true,false)&&close()&&focused(A::scientific_toggle(ui))&&full()==before;
    } else if(group==17) {
      ok=route(2)&&set_field("sin(x)")&&G::plot(graph)&&G::disclose(graph)&&layout();const auto samples=G::samples(graph,0);G::select(graph,samples[20].datum_id);
      ok=ok&&set_field("sin()")&&!G::plot(graph);const auto g=fingerprint();ok=ok&&route(0)&&toggle(true)&&route(2)&&fingerprint()==g&&route(0)&&toggle(false)&&route(2)&&fingerprint()==g;
    } else if(group==18) {
      ok=route(2)&&set_field("sin(x)")&&G::plot(graph)&&route(0);auto rev=G::sample_revision(graph);ok=ok&&toggle(true)&&toggle(false)&&G::sample_revision(graph)==rev;
      act(Action::toggle_angle_unit);ok=ok&&G::sample_revision(graph)!=rev&&G::definition(graph,0)->angle==Angle::radians;
      rev=G::sample_revision(graph);ok=ok&&set_field("sin()");act(Action::toggle_angle_unit);ok=ok&&G::sample_revision(graph)==rev&&G::definition(graph,0)->angle==Angle::radians;
    } else if(group==19) {
      ok=toggle(true)&&route(2)&&set_field("sin(x)")&&G::plot(graph)&&layout();
      plainroot_ui_rect_v1 b{};b.struct_size=sizeof(b);GraphSnapshot before{},after{};
      auto snap=[&](GraphSnapshot& s){return plainroot_ui_widget_bounds_v1(G::chart(graph),&b)==PLAINROOT_UI_RESULT_OK&&G::capture(graph,{b.x,b.y,b.width,b.height},&s);};
      ok=ok&&snap(before);const double x=before.plot.x+before.plot.width*.73,y=before.plot.y+before.plot.height*.36;double wx=0,wy=0,ax=0,ay=0;
      ok=ok&&world_at_point(before,x,y,&wx,&wy);plainroot_ui_scroll_input_v1 input{};input.struct_size=sizeof(input);input.x=x;input.y=y;input.modifiers=PLAINROOT_UI_MODIFIER_CONTROL;input.delta_y=5;
      ok=ok&&plainroot_ui_context_handle_scroll_v2(ui.context(),&input)==PLAINROOT_UI_RESULT_OK&&layout()&&snap(after)&&map_world_point(after,wx,wy,&ax,&ay)&&std::abs(ax-x)<=.5&&std::abs(ay-y)<=.5;
      const auto g=fingerprint();std::uint8_t delivered=0;ok=ok&&plainroot_ui_context_handle_middle_v1(ui.context(),PLAINROOT_UI_MIDDLE_BEGIN,x,y,&delivered)==PLAINROOT_UI_RESULT_OK&&delivered&&plainroot_ui_context_handle_middle_v1(ui.context(),PLAINROOT_UI_MIDDLE_UPDATE,x+8,y+6,&delivered)==PLAINROOT_UI_RESULT_OK&&delivered&&plainroot_ui_context_handle_middle_v1(ui.context(),PLAINROOT_UI_MIDDLE_CANCEL,x+8,y+6,&delivered)==PLAINROOT_UI_RESULT_OK&&layout()&&fingerprint()==g;
    } else if(group==20) {
      auto* chip=A::scientific_toggle(ui);plainroot_ui_accessible_details_v1 details{};details.struct_size=sizeof(details);
      ok=focus(chip)&&plainroot_ui_widget_accessible_details_v1(chip,&details)==PLAINROOT_UI_RESULT_OK&&details.checkable&&details.focusable;
      for(auto type:{PLAINROOT_UI_EVENT_KEY_DOWN,PLAINROOT_UI_EVENT_KEY_UP}){plainroot_ui_event_v1 event{};event.struct_size=sizeof(event);event.type=type;event.key=PLAINROOT_UI_KEY_SPACE;(void)plainroot_ui_context_handle_event_v1(ui.context(),&event);}
      ok=ok&&layout()&&extension_state(ui,true,false)&&focused(chip);plainroot_ui_accessibility_info_v1 info{};info.struct_size=sizeof(info);
      ok=ok&&plainroot_ui_widget_accessibility_v1(chip,&info)==PLAINROOT_UI_RESULT_OK&&(info.state&PLAINROOT_UI_WIDGET_STATE_CHECKED)&&std::string_view(info.name_utf8,info.name_length)==translated("Scientific controls");
      const auto before=full();const auto g=fingerprint();plainroot_ui_theme_v5 enlarged{};enlarged.struct_size=sizeof(enlarged);
      ok=ok&&plainroot_ui_theme_default_v5(PLAINROOT_UI_THEME_LIGHT,&enlarged)==PLAINROOT_UI_RESULT_OK;
      enlarged.base.base.base.base.font_size=32;
      ok=ok&&plainroot_ui_context_set_theme_v5(ui.context(),&enlarged)==PLAINROOT_UI_RESULT_OK&&layout()&&extension_state(ui,true,false)&&focused(chip)&&A::scientific_toggle(ui)==chip&&text_ink_fits(ui.context(),chip,std::string(" ")+translated("Scientific")+" ",28)&&full()==before&&fingerprint()==g;
      for(auto type:{PLAINROOT_UI_EVENT_KEY_DOWN,PLAINROOT_UI_EVENT_KEY_UP}){plainroot_ui_event_v1 event{};event.struct_size=sizeof(event);event.type=type;event.key=PLAINROOT_UI_KEY_SPACE;(void)plainroot_ui_context_handle_event_v1(ui.context(),&event);}
      ok=ok&&layout()&&extension_state(ui,false,false)&&focused(chip)&&full()==before&&fingerprint()==g;
    }
    char id[8]{};std::snprintf(id,sizeof(id),"CA%02d",group);
    if(!expect(ok,id))return false;
    std::printf("CA_STATE\t%s\t%s\tPASS\n",language,id);
  }
  return true;
}

// Record rendered ink and the bundled CHECK glyph, without changing layout.
bool trace_dc4b_ink(plainroot_ui_context* context, plainroot_ui_widget* widget,
                    const char* language, bool selected, const char* phase) {
  plainroot_ui_rect_v1 bounds{}; bounds.struct_size=sizeof(bounds);
  if(plainroot_ui_widget_visual_bounds_v1(widget,&bounds)!=PLAINROOT_UI_RESULT_OK)return false;
  auto cmds=std::unique_ptr<plainroot_render_command_list_v2,
      decltype(&plainroot_render_command_list_v2_destroy)>(
      plainroot_render_command_list_v2_create(),plainroot_render_command_list_v2_destroy);
  if(!cmds || plainroot_ui_context_emit_v1(context,cmds.get())!=PLAINROOT_UI_RESULT_OK)return false;
  bool label=false,indicator=false;
  for(std::size_t i=0;i<plainroot_render_command_list_v2_count(cmds.get());++i) {
    plainroot_render_command_v2 c{}; c.struct_size=sizeof(c);
    if(!plainroot_render_command_list_v2_get(cmds.get(),i,&c) ||
       c.base.type!=PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT || !c.layout ||
       c.base.x<bounds.x-0.1F || c.base.x>=bounds.x+bounds.width ||
       c.base.y<bounds.y-0.1F || c.base.y>=bounds.y+bounds.height) continue;
    std::uint32_t n=0; const char* value=plainroot_render_text_layout_utf8(c.layout,&n);
    if(!value)continue;
    const std::string_view text(value,n);
    const bool is_label=text==std::string(" ")+translated("Scientific")+" ";
    const bool is_indicator=text=="\xee\x99\xa8"; // Bundled U+E668 CHECK.
    if(!is_label && !is_indicator)continue;
    plainroot_render_text_metrics_v1 m{}; m.struct_size=sizeof(m);
    if(!plainroot_render_text_layout_metrics_v1(c.layout,&m))return false;
    const float l=c.base.x+m.ink_x,t=c.base.y+m.ink_y,r=l+m.ink_width,b=t+m.ink_height;
    const bool within=l>=bounds.x-0.1F && r<=bounds.x+bounds.width+0.1F &&
        t>=bounds.y-0.1F && b<=bounds.y+bounds.height+0.1F &&
        (!c.base.has_clip || (l>=c.base.clip_x-0.1F && t>=c.base.clip_y-0.1F &&
         r<=c.base.clip_x+c.base.clip_width+0.1F && b<=c.base.clip_y+c.base.clip_height+0.1F));
    std::printf("CB_INK\t%s\t%s\t%d\t%s\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%d\n",
      language,phase,selected?1:0,is_label?"label":"indicator",m.font_size,l,t,r,b,
      c.base.clip_x,c.base.clip_y,c.base.clip_width,c.base.clip_height,c.base.has_clip);
    if(!within)return false;
    if(is_label)label=true; else indicator=true;
  }
  // This toolbar uses the selected chip background instead of a check glyph.
  return label && !indicator;
}

// CAL-DC4.B: independent visual bounds and state witness; native hit testing,
// real clipboard, GPU identity and image comparisons remain separate checks.
bool test_dc4b_layout(const char* language) {
  using A=CalculatorUiTestAccess;
  using G=CalculatorGraphViewTestAccess;
  constexpr std::array<std::array<float,4>,4> viewports{{{0,0,360,520},{0,0,390,844},{0,0,768,1024},{0,0,1366,768}}};
  for(auto color:{PLAINROOT_UI_THEME_LIGHT,PLAINROOT_UI_THEME_DARK})
    for(float font:{16.0F,24.0F,32.0F})
      for(const auto& viewport:viewports) {
        CalculatorEngine engine; CalculatorUi ui; std::string error;
        if(!engine.initialize(&error)||!ui.initialize({},language,&engine,&error))return false;
        plainroot_ui_theme_v5 theme{}; theme.struct_size=sizeof(theme);
        if(plainroot_ui_theme_default_v5(color,&theme)!=PLAINROOT_UI_RESULT_OK)return false;
        theme.base.base.base.base.font_size=font;
        if(plainroot_ui_context_set_theme_v5(ui.context(),&theme)!=PLAINROOT_UI_RESULT_OK)return false;
        ui.on_window_resize(viewport[2]); std::vector<AccessibleNode> nodes;
        if(!layout_at(ui.context(),viewport,&nodes))return false;
        A::text(ui,"128*4.5"); A::action(ui,CalculatorUi::KeyAction::evaluate);
        const auto state=A::composition_state(ui);
        auto& graph=A::graph(ui); const auto fingerprint=G::composition_fingerprint(graph);
        const auto* original=A::scientific_toggle(ui);
        for(bool selected:{false,true}) {
          if(!set_extension(ui,selected,viewport,nodes)||!toolbar_fit(ui,viewport,font,nodes))return false;
          auto* chip=A::scientific_toggle(ui);
          if(!trace_dc4b_ink(ui.context(),chip,language,selected,"unfocused"))return false;
          if(plainroot_ui_widget_accessibility_perform_action_v1(chip,PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS)!=PLAINROOT_UI_RESULT_OK ||
             !layout_at(ui.context(),viewport,&nodes) ||
             !trace_dc4b_ink(ui.context(),chip,language,selected,"focused"))return false;
          plainroot_ui_rect_v1 bounds{}; bounds.struct_size=sizeof(bounds);
          plainroot_ui_accessibility_info_v1 info{}; info.struct_size=sizeof(info);
          if(!expect(chip==original && plainroot_ui_widget_visual_bounds_v1(chip,&bounds)==PLAINROOT_UI_RESULT_OK &&
              bounds.width>0 && bounds.height>0 &&
              plainroot_ui_widget_accessibility_v1(chip,&info)==PLAINROOT_UI_RESULT_OK &&
              ((info.state&PLAINROOT_UI_WIDGET_STATE_CHECKED)!=0)==selected &&
              std::string_view(info.name_utf8,info.name_length)==translated("Scientific controls") &&
              A::composition_state(ui)==state && G::composition_fingerprint(graph)==fingerprint,
              "DC4.B checked state, exact names and mathematical continuity"))return false;
          for(auto* other:{A::selector(ui),A::angle(ui),A::memory_button(ui)}) {
            plainroot_ui_rect_v1 r{}; r.struct_size=sizeof(r);
            if(plainroot_ui_widget_visual_bounds_v1(other,&r)!=PLAINROOT_UI_RESULT_OK)return false;
            const bool overlap=bounds.x<r.x+r.width-0.1F && r.x<bounds.x+bounds.width-0.1F &&
                               bounds.y<r.y+r.height-0.1F && r.y<bounds.y+bounds.height-0.1F;
            if(!expect(!overlap,"DC4.B toolbar rectangles must not overlap"))return false;
          }
          std::printf("CB_LAYOUT\t%s\t%s\t%.0f\t%.0fx%.0f\t%d\t%.2f\t%.2f\t%.2f\t%.2f\tPASS\n",
              language,color==PLAINROOT_UI_THEME_LIGHT?"light":"dark",font,viewport[2],viewport[3],
              selected?1:0,bounds.x,bounds.y,bounds.width,bounds.height);
        }
      }
  return true;
}

bool test_dc4b_inspect_fit(const char* language) {
  using A=CalculatorUiTestAccess;
  CalculatorEngine engine; CalculatorUi ui; std::string error;
  if(!engine.initialize(&error)||!ui.initialize({},language,&engine,&error))return false;
  plainroot_ui_theme_v5 theme{}; theme.struct_size=sizeof(theme);
  if(plainroot_ui_theme_default_v5(PLAINROOT_UI_THEME_LIGHT,&theme)!=PLAINROOT_UI_RESULT_OK)return false;
  theme.base.base.base.base.font_size=32;
  if(plainroot_ui_context_set_theme_v5(ui.context(),&theme)!=PLAINROOT_UI_RESULT_OK)return false;
  constexpr std::array<float,4> viewport{0,0,390,844};
  ui.on_window_resize(viewport[2]); std::vector<AccessibleNode> nodes;
  if(!layout_at(ui.context(),viewport,&nodes)||!set_extension(ui,true,viewport,nodes))return false;
  const auto* node=find_named(nodes,translated("Inspect calculation"));
  if(!node)return false;
  return text_ink_fits(ui.context(),node->widget,translated("Inspect calculation"),32);
}

// Pre-implementation controls of the unchanged engine, Memory and Graph.
bool capture_dc34_baseline(const char* language) {
  using Angle = CalculatorEngine::AngleUnit;
  using Access = CalculatorUiTestAccess;
  using Graph = CalculatorGraphViewTestAccess;
  const auto hex = [](std::string_view value) {
    for (unsigned char byte : value) std::printf("%02x", byte);
  };
  CalculatorEngine engine;
  std::string error;
  if (!engine.initialize(&error)) return false;
  for (const char* input : {"1-1", "0-(15)", "576+(15)", "591-(15)", "0-(sin())", "15+(sin())", "15-(sin())"}) {
    std::string result;
    error.clear();
    const bool ok = engine.evaluate(input, &result, &error, Angle::degrees);
    std::printf("memory\t%s\t%d\t", input, ok);
    hex(result); std::printf("\t"); hex(error); std::printf("\n");
  }
  CalculatorUi ui;
  if (!ui.initialize("", language, &engine, &error)) return false;
  Access::seed_invalid_result(ui);
  Access::action(ui, CalculatorUi::KeyAction::memory_subtract);
  const auto values = Access::state(ui);
  std::printf("negative-memory\t%s\t", values[3].c_str());
  hex(values[2]); std::printf("\n");
  auto& graph = Access::graph(ui);
  const auto dump = [&](const char* name) {
    std::printf("graph\t%s\t", name);
    hex(Graph::fingerprint(graph)); std::printf("\n");
  };
  dump("default");
  const char* sin = "sin(x)";
  if (plainroot_ui_widget_set_text_v1(Graph::field(graph, 0), sin, 6) != PLAINROOT_UI_RESULT_OK ||
      !Graph::plot(graph)) return false;
  dump("sin");
  for (const char* input : {"cos(x)", "x/100", "-x/100", "x^2/10000", "-x^2/10000"})
    if (!Graph::add(graph, input)) return false;
  if (!Graph::plot(graph)) return false;
  dump("six");
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if(argc==5 && std::string_view(argv[1])=="--dc4b-inspect-fit") {
    const plainroot_i18n_options_v1 options{sizeof(options),argv[2],argv[3]};
    if(plainroot_i18n_initialize_v1(&options,nullptr,0)!=PLAINROOT_I18N_RESULT_OK ||
       plainroot_i18n_bind_domain_v1("plainroot-calculator",argv[4],nullptr,0)!=PLAINROOT_I18N_RESULT_OK)return 1;
    return test_dc4b_inspect_fit(argv[3])?0:1;
  }
  if(argc==5 && std::string_view(argv[1])=="--dc4b-layout") {
    const plainroot_i18n_options_v1 options{sizeof(options),argv[2],argv[3]};
    if(plainroot_i18n_initialize_v1(&options,nullptr,0)!=PLAINROOT_I18N_RESULT_OK ||
       plainroot_i18n_bind_domain_v1("plainroot-calculator",argv[4],nullptr,0)!=PLAINROOT_I18N_RESULT_OK)return 1;
    return test_dc4b_layout(argv[3])?0:1;
  }
  if(argc==5&&(std::string_view(argv[1])=="--dc4a-matrix"||std::string_view(argv[1])=="--dc4a-state")) {
    const plainroot_i18n_options_v1 options{sizeof(options),argv[2],argv[3]};
    if(plainroot_i18n_initialize_v1(&options,nullptr,0)!=PLAINROOT_I18N_RESULT_OK||plainroot_i18n_bind_domain_v1("plainroot-calculator",argv[4],nullptr,0)!=PLAINROOT_I18N_RESULT_OK)return 1;
    return (std::string_view(argv[1])=="--dc4a-matrix"?test_dc4a_matrix(argv[3]):test_dc4a_state(argv[3]))?0:1;
  }
  if (argc == 5 && (std::string_view(argv[1]) == "--dc4-matrix" || std::string_view(argv[1]) == "--dc4-state")) {
    const plainroot_i18n_options_v1 options{sizeof(options), argv[2], argv[3]};
    if (plainroot_i18n_initialize_v1(&options, nullptr, 0) != PLAINROOT_I18N_RESULT_OK ||
        plainroot_i18n_bind_domain_v1("plainroot-calculator", argv[4], nullptr, 0) != PLAINROOT_I18N_RESULT_OK) return 1;
    return (std::string_view(argv[1])=="--dc4-matrix"?test_dc4_matrix(argv[3]):test_dc4_state(argv[3]))?0:1;
  }
  if (argc == 5 && (std::string_view(argv[1]) == "--dc3-matrix" || std::string_view(argv[1]) == "--dc3-state")) {
    const plainroot_i18n_options_v1 options{sizeof(options), argv[2], argv[3]};
    if (plainroot_i18n_initialize_v1(&options, nullptr, 0) != PLAINROOT_I18N_RESULT_OK ||
        plainroot_i18n_bind_domain_v1("plainroot-calculator", argv[4], nullptr, 0) != PLAINROOT_I18N_RESULT_OK) return 1;
    return (std::string_view(argv[1]) == "--dc3-matrix" ? test_dc3_matrix(argv[3]) : test_dc3_state(argv[3])) ? 0 : 1;
  }
  if (argc == 5 && std::string_view(argv[1]) == "--dc34-baseline") {
    const plainroot_i18n_options_v1 options{sizeof(options), argv[2], argv[3]};
    if (plainroot_i18n_initialize_v1(&options, nullptr, 0) != PLAINROOT_I18N_RESULT_OK ||
        plainroot_i18n_bind_domain_v1("plainroot-calculator", argv[4], nullptr, 0) != PLAINROOT_I18N_RESULT_OK) return 1;
    return capture_dc34_baseline(argv[3]) ? 0 : 1;
  }
  if (argc == 5 && (std::string_view(argv[1]) == "--dc2-matrix" ||
                    std::string_view(argv[1]) == "--dc2-state")) {
    const plainroot_i18n_options_v1 options{sizeof(options), argv[2], argv[3]};
    if (plainroot_i18n_initialize_v1(&options, nullptr, 0)!=PLAINROOT_I18N_RESULT_OK ||
        plainroot_i18n_bind_domain_v1("plainroot-calculator", argv[4], nullptr, 0)!=PLAINROOT_I18N_RESULT_OK) return 1;
    return (std::string_view(argv[1])=="--dc2-state" ? test_dc2_state(argv[3]) : test_dc2(argv[3])) ? 0 : 1;
  }
  if (argc == 5 && std::string_view(argv[1]) == "--dc2-baseline") {
    const plainroot_i18n_options_v1 options{sizeof(options), argv[2], argv[3]};
    if (plainroot_i18n_initialize_v1(&options, nullptr, 0) != PLAINROOT_I18N_RESULT_OK ||
        plainroot_i18n_bind_domain_v1("plainroot-calculator", argv[4], nullptr, 0)
            != PLAINROOT_I18N_RESULT_OK) return 1;
    return capture_dc2_baseline(argv[3]) ? 0 : 1;
  }
  if (argc == 5 && std::string_view(argv[1]) == "--composition") {
    const plainroot_i18n_options_v1 options{sizeof(options), argv[2], argv[3]};
    if (!expect(plainroot_i18n_initialize_v1(&options, nullptr, 0) ==
                    PLAINROOT_I18N_RESULT_OK &&
                plainroot_i18n_bind_domain_v1("plainroot-calculator", argv[4],
                                             nullptr, 0)==PLAINROOT_I18N_RESULT_OK,
                "loads composition locale catalog")) return 1;
    return test_composition(argv[3]) ? 0 : 1;
  }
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
