// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Builds the main window, wires its parts together and keeps the actions' enabled state current;
// the commands of its menus and keys are in main_window_commands.cpp.

#include "ui/main_window.h"
#include "ui/clipboard_reader.h"
#include "ui/close_dialog.h"
#include "ui/early_keys.h"
#include "ui/languages.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "core/diff_disk.h"
#include "core/editor_program.h"
#include "core/editor_settings.h"
#include "core/encrypted_messages.h"
#include "core/last_tabs.h"
#include "core/recovery_store.h"
#include "core/shown_name.h"
#include "flow/glib_timer.h"
#include "gtkx/object_ptr.h"
#include "ui/editor_page.h"
#include "ui/menus.h"
#include "ui/own_view.h"
#include "ui/recent_forget.h"
#include "ui/start_size.h"
#include "ui/window_actions.h"
#include "ui/window_shortcuts.h"
#include "ui/window_title.h"

namespace vermilion::ui {

namespace {

// Commands that need an open document; greyed out in the blank window.
constexpr const char* kDocumentActions[] = {"close-tab",  "copy",     "select-all",
                                            "replace",    "next-tab", "previous-tab",
                                            "go-to-line", "print",    "print-preview"};

// Commands that change the text, the view or the search: also greyed out while a Replace All job
// runs, which has locked the text and is using the search. Replace stays on, because it only
// brings the Replace window, where Cancel is, forward.
constexpr const char* kEditingActions[] = {"undo", "redo",      "cut",           "paste",
                                           "find", "find-next", "find-previous", "word-wrap"};

// Commands that write the document or change its format: also greyed out while it loads or
// saves, and for a read-only document. Reopen as and Reload from Disk are set in update_state():
// they need a file and an idle document.
constexpr const char* kWriteActions[] = {
    "save",         "save-as",        "save-encoding",    "line-ending",
    "move-line-up", "move-line-down", "insert-page-break"};

} // namespace

gtkx::ObjectPtr<GMenu> MainWindow::install_menus_and_shortcuts(GtkApplication* app) {
    // The builder owns the menu model; the application takes its own reference.
    auto builder = build_menus();
    GObject* menubar = gtk_builder_get_object(builder.get(), "menubar"); // borrowed
    if (menubar != nullptr) {
        gtk_application_set_menubar(app, G_MENU_MODEL(menubar));
    }
    set_shortcuts(app);
    // The section lives in the menu bar; the caller gets a reference of its own.
    GObject* recent = gtk_builder_get_object(builder.get(), kRecentSectionId); // borrowed
    if (recent == nullptr || !G_IS_MENU(recent)) {
        return {};
    }
    return gtkx::ObjectPtr<GMenu>::ref(G_MENU(recent));
}

// The window from _new is owned by GTK (its toplevel list and the application), so it is
// borrowed here, not adopted.
MainWindow::MainWindow(GtkApplication* app, Style* style, FontStyle* font_style,
                       ManualLibrary& manual, DiffLauncher& diff, GMenu* recent_section)
    : window_(GTK_WINDOW(gtk_application_window_new(app))), manual_(manual), diff_(diff),
      search_(std::make_unique<GlibTimer>()), replace_(search_, std::make_unique<GlibTimer>()),
      tabs_(list_,
            DocumentTabs::Callbacks{
                [this] { refresh(); }, [this](DocumentId id) { close_document(id); },
                [this](const std::string& message) { status_.show_message(message); },
                [this](const std::string& message, const std::string& detail) {
                    show_error(message, detail);
                },
                [this](DocumentId id, DocumentSaver::Outcome outcome, const std::string& error) {
                    saves_.on_saved(id, outcome, error);
                },
                [this](DocumentId id) {
                    if (external_) {
                        external_->settled(id);
                    }
                },
                [this](DocumentId id) { file_opened(id); },
                [this](DocumentId id) { saves_.on_read_back_late(id); },
                [this](DocumentId id) { external_->check(id); },
                [this](DocumentId id, const ScanResult& scan, std::function<void(bool)> go_on) {
                    formats_.may_reopen(id, scan, std::move(go_on));
                },
                [this] { // a change by the Replace or Compare window is nobody's typing
                    GtkWidget* focus = gtk_window_get_focus(window_); // borrowed
                    if (gtk_window_is_active(window_) != FALSE && focus != nullptr &&
                        is_own_view(focus)) {
                        session_.typed();
                    }
                }}),
      opener_(FileOpener::Callbacks{
                  [this](const std::string& message) { status_.show_message(message); },
                  [this](const std::string& message, const std::string& detail) {
                      show_error(message, detail);
                  },
                  [this](const std::string& path) {
                      const DocumentRecord* open = list_.find_by_path(path);
                      if (open == nullptr) {
                          return false;
                      }
                      tabs_.select(open->id);
                      return true;
                  },
                  [this](const std::string& path, const std::string& title, const ScanResult& scan,
                         bool remember) { open_checked_file(path, title, scan, remember); },
                  [this] { session_.on_opener_idle(); },
                  [this](const std::string& path, const std::string& title,
                         const EncryptedPlace& place) {
                      // Nothing about it may stay outside its project, so a file dialog's entry in
                      // GTK's list of recent files goes too.
                      forget_recent_file(path);
                      const OpenQuestion problem = encrypted_open_refusal(title, place);
                      status_.show_message(problem.message + ".");
                      show_error(problem.message, problem.detail);
                  },
                  [this](const std::string& path) { return list_.find_by_path(path) != nullptr; },
                  [this] { session_.before_next_file(); },
                  [this](const PathLook& look) {
                      return list_.may_be_same(look.target, look.several_names);
                  }},
              [this](const std::string& message, const std::string& detail,
                     const std::vector<std::string>& buttons, std::function<void(int)> on_answer) {
                  ask(window_, message, detail, buttons, std::move(on_answer));
              }),
      session_(list_, opener_, default_state_path(),
               WindowSession::Callbacks{
                   [this] { offer_recovery(); },
                   [this](const std::string& message) { status_.show_message(message); },
                   [this](DocumentId id) -> std::optional<WindowSession::Page> {
                       const EditorPage* page = tabs_.editor(id); // borrowed
                       if (page == nullptr) {
                           return std::nullopt;
                       }
                       return WindowSession::Page{page->loading(), page->char_count()};
                   },
                   [this](DocumentId id) { tabs_.close(id); },
                   [this](DocumentId id) {
                       tabs_.select(id);
                       tab_history_.forget_others(); // Rearview Diff has no last tab yet
                       update_quick_compare();
                   },
                   [this](DocumentId id) { tabs_.select(id); }}),
      open_dialog_(window_, OpenDialog::Callbacks{
                                [this](const std::string& path) {
                                    session_.chosen();
                                    opener_.open_chosen({path});
                                },
                                [this](const std::string& message, const std::string& detail) {
                                    show_error(message, detail);
                                }}),
      save_host_(window_, tabs_),
      saves_(save_host_, list_,
             SaveController::Callbacks{
                 [this] { refresh(); },
                 [this](const std::string& message) { status_.show_message(message); },
                 [this](const std::string& message, const std::string& detail) {
                     show_error(message, detail);
                 },
                 [this](DocumentId id, std::function<void(FileLook)> done) {
                     if (external_) {
                         external_->look(id, std::move(done));
                     } else {
                         done(FileLook::Unknown);
                     }
                 },
                 [this](const std::string& path) { add_recent(path); },
                 [this](DocumentId id) {
                     if (external_) {
                         external_->check(id);
                     }
                 },
                 [this](DocumentId id) { compare_document(id); }}),
      formats_(window_, list_, tabs_,
               FormatCommands::Callbacks{
                   [this] { refresh(); },
                   [this](const std::string& message) { status_.show_message(message); },
                   [this](DocumentId id, std::function<void(bool)> done) {
                       saves_.save(id, std::move(done));
                   }}),
      recovery_(list_, default_recovery_root(), program().group,
                RecoveryController::Callbacks{
                    [this](DocumentId id) -> std::optional<TextState> {
                        EditorPage* page = tabs_.editor(id); // borrowed
                        if (page == nullptr) {
                            return std::nullopt;
                        }
                        return page->document()->state();
                    },
                    [this](const std::string& message) { status_.show_message(message, true); },
                    [this](const std::string& message) { status_.end_message(message); }}),
      recent_menu_(recent_section) {
    gtk_widget_add_css_class(GTK_WIDGET(window_), "vm-main");
    gtk_window_set_title(window_, shown_name());
    add_window_actions(G_ACTION_MAP(window_), this);
    set_enabled("no-recent-files", false);
    gtk_application_window_set_show_menubar(GTK_APPLICATION_WINDOW(window_), TRUE);
    // Floating box from _new; the window sinks it. The window box adds its own reference to
    // the notebook and the status bar, which tabs_ and status_ also keep.
    GtkWidget* root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(root), tabs_.widget());
    gtk_box_append(GTK_BOX(root), status_.widget());
    gtk_window_set_child(window_, root);
    close_request_ = gtkx::connect<gboolean(GtkWindow*)>(
        window_, "close-request",
        [this](GtkWindow*) -> gboolean { return on_close_request() ? TRUE : FALSE; });
    tabs_.set_observer(&recovery_);
    list_.set_released([this](DocumentId id) {
        released_.insert(id);
        after_release_.start([this] { go_on_after_release(); });
    });
    const SettingsLoad settings_state = settings_.load();
    // The size of Settings, made to fit the screens, or maximized; set before the window is shown.
    apply_start_size(window_, load_settings(settings_),
                     screen_sizes(gtk_widget_get_display(GTK_WIDGET(window_))));
    external_host_ = std::make_unique<TabsExternalHost>(
        window_, tabs_, settings_,
        [this](const std::string& message) { status_.show_message(message); },
        [this](DocumentId id) { compare_document(id); }, [this](DocumentId id) { saves_.save(id); },
        [this](DocumentId id) { saves_.save_as(id); });
    external_ = std::make_unique<ExternalChangeController>(list_, *external_host_,
                                                           std::make_unique<GlibTimer>());
    start_appearance(style, font_style);
    start_languages();
    start_spelling();
    start_words();
    search_.set_on_found_later([this](const FindResult& result) { show_found(result); });
    if (program().starts_with_blank_page) {
        tabs_.add_untitled();
        session_.set_blank(*list_.active());
    }
    menu_focus_ = std::make_unique<MenuFocus>(window_, [this]() -> GtkWidget* {
        EditorPage* page = tabs_.active_editor(); // borrowed
        return page != nullptr ? page->view() : nullptr;
    });
    file_drop_ = std::make_unique<FileDrop>(
        GTK_WIDGET(window_),
        FileDrop::Callbacks{[this](const std::vector<std::string>& paths) {
                                session_.chosen();
                                opener_.open_chosen(paths);
                            },
                            [this](const std::string& message, const std::string& detail) {
                                show_error(message, detail);
                            }});
    start_quick_compare();
    start_printing();
    start_zoom();
    start_recent();
    refresh();
    // A settings file that cannot be used: the defaults apply, and the status line says so.
    if (settings_state == SettingsLoad::Damaged || settings_state == SettingsLoad::Unreadable) {
        status_.show_message(settings_unusable_message(SettingsFile::default_path()), true);
    }
}

// The tabs hold a pointer to recovery_, which is destroyed before them: they stop calling it
// first. Then recovery_ waits for its worker and deletes the copies of the open documents (a
// clean end: every unsaved document was saved or given up).
MainWindow::~MainWindow() {
    if (recent_later_.pending()) {
        recent_later_.stop();
        write_recent();
    }
    completion_.reset();
    counts_.reset();
    printing_.reset();
    menu_focus_.reset();
    file_drop_.reset();
    clipboard_changed_.disconnect();
    tabs_.set_observer(nullptr);
    list_.set_released({});
    after_release_.stop();
    listen_for_stopped_language({});
    listen_for_missed_pastes({});
    // The Settings window first: its functions reach the look and the file.
    settings_window_.reset();
    // The look next: its controller waits for a timer and its host reaches the parts below.
    system_theme_.reset();
    appearance_.reset();
    appearance_host_.reset();
    // The controller first (it cancels its looks and drops its answers), then its host.
    external_.reset();
    external_host_.reset();
}

// The answers about these documents have done their work: what waited to replace a text looks
// again.
void MainWindow::go_on_after_release() {
    for (const DocumentId id : std::exchange(released_, {})) {
        tabs_.released(id);
        if (external_) {
            external_->settled(id);
        }
    }
}

void MainWindow::present() {
    gtk_window_present(window_);
}

void MainWindow::start(bool plain) {
    session_.start(plain, load_settings(settings_).start_choice);
}

void MainWindow::open_command_line(const std::vector<std::string>& paths,
                                   const std::vector<std::string>& messages, bool remember) {
    session_.open_command_line(paths, messages, remember);
}

// The file of every document is looked at first; then the documents that need a save (unsaved
// changes, or a file gone from disk) are asked about one by one (SaveController); when all are
// answered, the window closes for real. A window with no document closes at once. The tabs are
// kept in state.ini (remember_tabs, the light editor alone) when the quit is confirmed, in their
// order and with the active tab of the moment the quit started (each question selects its
// document); a cancelled quit keeps nothing.
bool MainWindow::on_close_request() {
    end_replace_job();
    if (wait_for_print()) {
        return true;
    }
    if (quit_confirmed_) {
        return false;
    }
    if (list_.empty()) {
        session_.remember_tabs(session_.tabs_at_quit());
        return false;
    }
    saves_.ask_before_quit([this, quit = session_.tabs_at_quit()] {
        session_.remember_tabs(quit);
        quit_confirmed_ = true;
        gtk_window_close(window_);
    });
    return true;
}

// While the window is destroyed (external_ is gone first) only the search and the state follow.
void MainWindow::refresh() {
    sync_search_buffer();
    update_state();
    if (external_) {
        external_->follow_active();
        session_.show_pending_messages();
    }
}

void MainWindow::update_state() {
    bool has_document = !list_.empty();
    for (const char* action : kDocumentActions) {
        set_enabled(action, has_document);
    }
    const bool editing = has_document && !replacing();
    for (const char* action : kEditingActions) {
        set_enabled(action, editing);
    }
    EditorPage* editor = tabs_.active_editor(); // borrowed
    std::optional<DocumentId> active = list_.active();
    const DocumentRecord* record = active ? list_.find(*active) : nullptr;
    bool idle = editor != nullptr && record != nullptr && !editor->busy();
    for (const char* action : kWriteActions) {
        set_enabled(action, idle && !record->read_only);
    }
    if (editor != nullptr && record != nullptr && editor->saving() && !record->read_only) {
        set_enabled("save", true); // it is done once more when this one ends
    }
    set_enabled("reopen-encoding", idle && !record->path.empty());
    set_enabled("reload-from-disk", idle && !record->path.empty());
    set_enabled("compare-with-disk", idle && can_compare_with_disk(*record));
    // Word wrap belongs to each document, so the menu's check mark follows the active one.
    GAction* wrap = g_action_map_lookup_action(G_ACTION_MAP(window_), "word-wrap"); // borrowed
    if (wrap != nullptr) {
        g_simple_action_set_state(G_SIMPLE_ACTION(wrap),
                                  g_variant_new_boolean(editor != nullptr && editor->wraps()));
    }
    update_quick_compare();
    update_spelling_state();
    follow_words();
    std::optional<CursorStatus> status = tabs_.active_status();
    if (status) {
        status_.show_document(*status);
    } else {
        status_.show_no_document();
    }
    show_counts();
}

void MainWindow::set_enabled(const char* name, bool enabled) {
    GAction* action = g_action_map_lookup_action(G_ACTION_MAP(window_), name); // borrowed
    if (action != nullptr) {
        g_simple_action_set_enabled(G_SIMPLE_ACTION(action), enabled ? TRUE : FALSE);
    }
}

// Full reference from _new (not floating); show() keeps its own while the dialog is open.
void MainWindow::show_error(const std::string& message, const std::string& detail) {
    auto dialog = gtkx::ObjectPtr<GtkAlertDialog>::adopt(
        gtk_alert_dialog_new("%s", breakable_text(message).c_str()));
    gtk_alert_dialog_set_detail(dialog.get(), breakable_text(detail).c_str());
    gtk_alert_dialog_set_modal(dialog.get(), TRUE);
    const NewWindows windows;
    gtk_alert_dialog_show(dialog.get(), window_);
    if (GtkWindow* shown = windows.over(window_)) {
        ignore_early_keys(shown);
    }
}

} // namespace vermilion::ui
