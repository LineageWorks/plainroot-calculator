#include "calculator_engine.hpp"
#include "calculator_ui.hpp"

#include <plainroot/core/log.hpp>
#include <plainroot/i18n/i18n.h>
#include <plainroot/toolkit/toolkit.h>
#include <plainroot/ui/theme.h>

#include <array>
#include <cstdio>
#include <string>
#include <string_view>

namespace {

#define _(message) plainroot_i18n_gettext_v1("plainroot-calculator", message)

class LoggingLifetime final {
 public:
  ~LoggingLifetime() { plainroot::core::logging::shutdown(); }
};

void usage() { std::puts(_("Usage: plainroot-calculator [--font FONT_PATH]")); }

bool register_calculator_shortcuts(
    plainroot_toolkit_window* window,
    plainroot::calculator::CalculatorUi* ui) {
  std::array<plainroot_toolkit_shortcut_v1, 5> shortcuts{};
  constexpr const char* action_ids[] = {
      "calculate-equals", "calculate-enter", "calculate-ctrl-enter",
      "clear-escape", "clear-ctrl-l"};
  constexpr uint32_t keys[] = {
      '=', PLAINROOT_TOOLKIT_KEY_ENTER, PLAINROOT_TOOLKIT_KEY_ENTER,
      PLAINROOT_TOOLKIT_KEY_ESCAPE, 'l'};
  constexpr uint32_t modifiers[] = {
      0, 0, PLAINROOT_TOOLKIT_SHORTCUT_CONTROL, 0,
      PLAINROOT_TOOLKIT_SHORTCUT_CONTROL};
  for (std::size_t index = 0; index < shortcuts.size(); ++index) {
    auto& shortcut = shortcuts[index];
    shortcut.struct_size = sizeof(shortcut);
    shortcut.action_id = action_ids[index];
    shortcut.key = keys[index];
    shortcut.modifiers = modifiers[index];
    shortcut.flags = index == 0 ? PLAINROOT_TOOLKIT_SHORTCUT_CAPTURE_PRINTABLE : 0;
    shortcut.callback = plainroot::calculator::CalculatorUi::keyboard_shortcut;
    shortcut.user_data = ui;
  }
  return plainroot_toolkit_window_set_shortcuts_v1(
             window, shortcuts.data(), shortcuts.size()) ==
         PLAINROOT_TOOLKIT_RESULT_OK;
}

}  // namespace

int main(int argc, char** argv) {
  std::string logging_error;
  if (plainroot::core::logging::configure(
          {"plainroot-calculator", PLAINROOT_LOG_LEVEL_INFO},
          &logging_error) != PLAINROOT_LOG_RESULT_OK) {
    std::fprintf(stderr, "plainroot-calculator: %s\n", logging_error.c_str());
    return 1;
  }
  LoggingLifetime logging_lifetime;

  plainroot_i18n_options_v1 i18n_options{};
  i18n_options.struct_size = sizeof(i18n_options);
  i18n_options.fallback_language_tag = "en-US";
  std::array<char, 512> error_buffer{};
  if (plainroot_i18n_initialize_v1(&i18n_options, error_buffer.data(),
                                   error_buffer.size()) !=
          PLAINROOT_I18N_RESULT_OK ||
      plainroot_i18n_bind_domain_v1("plainroot-calculator", nullptr,
                                    error_buffer.data(), error_buffer.size()) !=
          PLAINROOT_I18N_RESULT_OK) {
    std::fprintf(stderr, "plainroot-calculator: %s\n", error_buffer.data());
    return 1;
  }

  std::string font_path;
  for (int index = 1; index < argc; ++index) {
    const std::string_view argument(argv[index]);
    if (argument == "--help" || argument == "-h") {
      usage();
      return 0;
    }
    if (argument == "--font" && index + 1 < argc) {
      font_path = argv[++index];
      continue;
    }
    usage();
    return 2;
  }

  plainroot::calculator::CalculatorEngine engine;
  std::string error;
  if (!engine.initialize(&error)) {
    (void)plainroot::core::logging::write(
        PLAINROOT_LOG_LEVEL_ERROR, "calculator", error);
    std::fprintf(stderr, "plainroot-calculator: %s\n", error.c_str());
    return 1;
  }
  plainroot::calculator::CalculatorUi ui;
  if (!ui.initialize(font_path, plainroot_i18n_language_tag_v1(), &engine,
                    &error)) {
    std::fprintf(stderr, "plainroot-calculator: %s\n", error.c_str());
    return 1;
  }

  plainroot_toolkit_application_options_v1 app_options{};
  app_options.struct_size = sizeof(app_options);
  auto* application = plainroot_toolkit_application_create_v1(
      &app_options, error_buffer.data(), error_buffer.size());
  if (application == nullptr) {
    std::fprintf(stderr, "plainroot-calculator: %s\n", error_buffer.data());
    return 1;
  }

  plainroot_toolkit_window_options_v1 window_options{};
  window_options.struct_size = sizeof(window_options);
  window_options.title = _("Calculator");
  window_options.app_id = "org.plainroot.Calculator";
  window_options.initial_width = 980;
  window_options.initial_height = 820;
  window_options.minimum_width = 780;
  window_options.minimum_height = 680;
  window_options.ui_context = ui.context();
  if (plainroot_ui_context_theme_color_v3(
          ui.context(), PLAINROOT_UI_COLOR_SURFACE_V3,
          window_options.clear_color) != PLAINROOT_UI_RESULT_OK) {
    std::fprintf(stderr, "plainroot-calculator: %s\n",
                 _("Unable to read the calculator theme."));
    plainroot_toolkit_application_destroy(application);
    return 1;
  }
  window_options.clear_color[3] = 1.0F;

  plainroot_toolkit_window* window = nullptr;
  if (plainroot_toolkit_window_create_v1(
          application, &window_options, nullptr, nullptr, &window,
          error_buffer.data(), error_buffer.size()) !=
      PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "plainroot-calculator: %s\n", error_buffer.data());
    plainroot_toolkit_application_destroy(application);
    return 1;
  }
  (void)ui.focus_expression();
  if (!register_calculator_shortcuts(window, &ui)) {
    std::fprintf(stderr, "plainroot-calculator: %s\n",
                 _("Unable to register calculator keyboard shortcuts."));
    (void)plainroot_toolkit_window_destroy(window);
    plainroot_toolkit_application_destroy(application);
    return 1;
  }

  const auto result = plainroot_toolkit_application_run_v1(
      application, error_buffer.data(), error_buffer.size());
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    (void)plainroot::core::logging::write(
        PLAINROOT_LOG_LEVEL_ERROR, "application", error_buffer.data());
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "plainroot-calculator: %s\n", error_buffer.data());
  (void)plainroot_toolkit_window_destroy(window);
  plainroot_toolkit_application_destroy(application);
  return result == PLAINROOT_TOOLKIT_RESULT_OK ? 0 : 1;
}
