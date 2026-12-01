// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Program entry point: registers the resources, creates the GtkApplication, and answers the
// activation and the command line of each launch.

#include <gtk/gtk.h>

#include <cstring>
#include <memory>

#include "core/colour_mode.h"
#include "core/editor_settings.h"
#include "core/settings_file.h"
#include "ui/command_line.h"
#include "ui/diff_launcher.h"
#include "ui/font_style.h"
#include "ui/gtkx/object_ptr.h"
#include "ui/gtkx/signal.h"
#include "ui/main_window.h"
#include "ui/manual_library.h"
#include "ui/style.h"
#include "vermilion_manual.h"
#include "vermilion_resources.h"

namespace {

struct AppState {
    // Declared first, so it is destroyed last, after the window.
    std::unique_ptr<vermilion::ui::Style> style;
    // After the style (its rule wins a tie), so it is destroyed before it.
    std::unique_ptr<vermilion::ui::FontStyle> font_style;
    // The manual, read in the background once the first window is shown; before the window, so it
    // is destroyed after it (the help window reads its pages).
    vermilion::ui::ManualLibrary manual;
    // The one diff window of the program and its comparisons (M2.6), made with the application;
    // before the window, which borrows it, so it is destroyed after it.
    std::unique_ptr<vermilion::ui::DiffLauncher> diff;
    std::unique_ptr<vermilion::ui::MainWindow> window;
    vermilion::gtkx::SignalConnection window_destroy;
    std::unique_ptr<vermilion::ui::CommandLineHandler> command_line;
};

// Whether the program starts dark: the colour mode of settings.ini. Follow system counts as light
// here; MainWindow gives the desktop's answer (SystemTheme) before the first window is shown. A
// missing or damaged file gives the defaults; the window reports a damaged file.
bool start_dark() {
    vermilion::SettingsFile file(vermilion::SettingsFile::default_path());
    file.load();
    const vermilion::EditorSettings settings = vermilion::load_settings(file);
    return vermilion::resolve_dark(settings.colour_mode, vermilion::SystemHints{});
}

// Brings the window forward; the first call creates it.
vermilion::ui::MainWindow& show_window(GtkApplication* app, AppState& state) {
    if (state.window) {
        state.window->present();
        return *state.window;
    }
    // Null when a stylesheet is missing (logged): the program then runs with the desktop's look.
    state.style = vermilion::ui::Style::install(start_dark());
    // Null without a display (logged): the text then keeps the system monospace font.
    state.font_style = vermilion::ui::FontStyle::install();
    // The icon is named after the application ID; GTK picks the size (badge in the title bar).
    gtk_window_set_default_icon_name(g_application_get_application_id(G_APPLICATION(app)));
    vermilion::ui::MainWindow::install_menus_and_shortcuts(app);
    state.window = std::make_unique<vermilion::ui::MainWindow>(
        app, state.style.get(), state.font_style.get(), state.manual, *state.diff);
    // The C++ side of the window goes when GTK destroys the window.
    state.window_destroy = vermilion::gtkx::connect<void(GtkWidget*)>(
        state.window->window(), "destroy", [&state](GtkWidget*) { state.window.reset(); });
    state.window->present();
    // The question about the recovery copies of an earlier run comes once the window is shown.
    state.window->offer_recovery();
    // Everything the window does not need to draw is prepared when the main loop is idle.
    state.manual.prepare_when_idle();
    return *state.window;
}

void on_activate(GtkApplication* app, AppState& state) {
    show_window(app, state);
}

// A launch without files is an activation; a launch with files goes to the command-line handler,
// which calls show_window() when its questions are answered. The program takes no options of its
// own, so GApplication does not parse them: --help and -h are answered here (a file of that name is
// written ./--help).
int on_command_line(GApplication* app, GApplicationCommandLine* cmdline, AppState& state) {
    int argc = 0;
    gchar** argv = g_application_command_line_get_arguments(cmdline, &argc);
    bool help = false;
    for (int i = 1; i < argc; i++) {
        help = help || std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0;
    }
    g_strfreev(argv);
    if (help) {
        g_application_command_line_print(
            cmdline, "Usage:\n  vermilion [FILE...]\n\nOpens the files in tabs. A name that does "
                     "not exist is created after a question.\n");
        return 0;
    }
    if (argc <= 1) {
        g_application_activate(app);
        return 0;
    }
    state.command_line->handle(cmdline);
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    vermilion_register_resource();
    vermilion_manual_register_resource();
    AppState state;
    vermilion::gtkx::ObjectPtr<GtkApplication> app =
        vermilion::gtkx::ObjectPtr<GtkApplication>::adopt(gtk_application_new(
            "io.github.adamjeremy_sk.Vermilion", G_APPLICATION_HANDLES_COMMAND_LINE));
    g_application_set_option_context_parameter_string(G_APPLICATION(app.get()), "[FILE...]");
    GtkApplication* application = app.get();
    state.diff = std::make_unique<vermilion::ui::DiffLauncher>(application);
    state.command_line = std::make_unique<vermilion::ui::CommandLineHandler>(
        G_APPLICATION(application),
        [application, &state](const vermilion::ui::CommandLineHandler::Result& result) {
            show_window(application, state).open_command_line(result.paths, result.messages);
        });
    vermilion::gtkx::SignalConnection activate = vermilion::gtkx::connect<void(GtkApplication*)>(
        application, "activate", [&state](GtkApplication* active) { on_activate(active, state); });
    vermilion::gtkx::SignalConnection command_line =
        vermilion::gtkx::connect<int(GApplication*, GApplicationCommandLine*)>(
            application, "command-line",
            [&state](GApplication* launched, GApplicationCommandLine* cmdline) {
                return on_command_line(launched, cmdline, state);
            });
    int status = g_application_run(G_APPLICATION(application), argc, argv);
    // Its launches hold the application; they let go while the application still exists.
    state.command_line.reset();
    // A diff window that is still open goes while the application still exists.
    state.diff.reset();
    return status;
}
