// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Runs GApplication as the one that is not the first, and reads what it says when that fails.

#include "ui/launch_elsewhere.h"

namespace vermilion::ui {

namespace {

constexpr int kTries = 50;
constexpr gulong kPauseUs = 100000;

std::string ended; // what was said while hand_over() ran, when the other program has ended

void on_printerr(const char* text) {
    if (says_it_ended(text)) {
        ended = text;
    } else {
        g_set_printerr_handler(nullptr); // which knows how the terminal writes its letters
        g_printerr("%s", text);
        g_set_printerr_handler(&on_printerr);
    }
}

// GApplication leaves the object with which it hands a command line over on the bus, and stops the
// program when it finds it there the next time. What is put there gets numbers that go up, so all
// from a number on is what came since.
guint next_object(GDBusConnection* bus) {
    static char name[] = "io.github.adamjeremy_sk.Nothing";
    static const GDBusInterfaceInfo nothing = {-1, name, nullptr, nullptr, nullptr, nullptr};
    const guint number = g_dbus_connection_register_object(
        bus, "/io/github/adamjeremy_sk/Nothing", const_cast<GDBusInterfaceInfo*>(&nothing), nullptr,
        nullptr, nullptr, nullptr);
    g_dbus_connection_unregister_object(bus, number);
    return number + 1;
}

// The exit status, or nothing when the other program has ended.
std::optional<int> hand_over(GtkApplication* app, std::vector<std::string> arguments) {
    std::vector<char*> argv;
    for (std::string& argument : arguments) {
        argv.push_back(argument.data());
    }
    argv.push_back(nullptr);
    ended.clear();
    GDBusConnection* bus = g_application_get_dbus_connection(G_APPLICATION(app)); // borrowed
    const guint first = next_object(bus);
    const GPrintFunc before = g_set_printerr_handler(&on_printerr);
    const int status =
        g_application_run(G_APPLICATION(app), static_cast<int>(argv.size()) - 1, argv.data());
    g_set_printerr_handler(before);
    if (status == 0 || ended.empty()) {
        return status;
    }
    const guint behind = next_object(bus);
    for (guint object = first; object < behind; ++object) {
        g_dbus_connection_unregister_object(bus, object);
    }
    return std::nullopt;
}

} // namespace

// GLib gives a launch that failed no other sign than this line.
bool says_it_ended(const std::string& line) {
    if (line.rfind("GDBus.Error:org.freedesktop.DBus.Error.", 0) != 0) {
        return false;
    }
    for (const char* error : {"UnknownMethod:", "UnknownObject:", "UnknownInterface:",
                              "ServiceUnknown:", "NameHasNoOwner:", "NoReply:"}) {
        if (line.find(error) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// Any failure to register but an ending program is told at once: g_application_run() would only try
// the same once more, which took 50 seconds beside a program that does not answer.
std::optional<int> launch_elsewhere(GtkApplication*& app,
                                    const std::function<GtkApplication*()>& make,
                                    const std::vector<std::string>& arguments) {
    std::string last;
    for (int i = 0; i < kTries; ++i) {
        if (i > 0) {
            g_object_unref(app);
            g_usleep(kPauseUs);
            app = make();
        }
        g_autoptr(GError) error = nullptr;
        if (g_application_register(G_APPLICATION(app), nullptr, &error) != FALSE) {
            if (g_application_get_is_remote(G_APPLICATION(app)) == FALSE) {
                return std::nullopt;
            }
            if (const std::optional<int> status = hand_over(app, arguments)) {
                return status;
            }
            last = g_strchomp(ended.data());
            continue;
        }
        last = error->message;
        if (g_dbus_error_is_remote_error(error) == FALSE) {
            break;
        }
    }
    g_printerr("Failed to register: %s\n", last.c_str());
    return 1;
}

} // namespace vermilion::ui
