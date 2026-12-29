// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for a launch that meets an editor just ending, on a session bus of its own.

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <atomic>
#include <future>
#include <optional>
#include <string>
#include <thread>

#include "ui/launch_elsewhere.h"

namespace {

using vermilion::ui::launch_elsewhere;
using vermilion::ui::says_it_ended;

constexpr const char* kId = "io.github.adamjeremy_sk.LaunchTest";
constexpr const char* kPath = "/io/github/adamjeremy_sk/LaunchTest";

// An editor in its last moment: known by its name, it tells of its actions, which is what a launch
// asks first, and has no command line any more. Its name goes `after` so many launches.
class Ending {
public:
    Ending(const char* address, int after) : after_(after) {
        std::promise<void> ready;
        thread_ =
            std::thread([this, address = std::string(address), &ready] { run(address, ready); });
        ready.get_future().wait();
    }
    ~Ending() {
        g_main_context_invoke(
            context_,
            [](gpointer loop) { return g_main_loop_quit(static_cast<GMainLoop*>(loop)), FALSE; },
            loop_);
        thread_.join();
    }
    int launches() const { return launches_; }

private:
    void run(const std::string& address, std::promise<void>& ready) {
        context_ = g_main_context_new();
        g_main_context_push_thread_default(context_);
        loop_ = g_main_loop_new(context_, FALSE);
        connection_ = g_dbus_connection_new_for_address_sync(
            address.c_str(),
            static_cast<GDBusConnectionFlags>(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
                                              G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
            nullptr, nullptr, nullptr);
        GSimpleActionGroup* actions = g_simple_action_group_new();
        g_dbus_connection_export_action_group(connection_, kPath, G_ACTION_GROUP(actions), nullptr);
        g_dbus_connection_add_filter(connection_, &Ending::on_message, this, nullptr);
        call("RequestName", g_variant_new("(su)", kId, 0U));
        ready.set_value();
        g_main_loop_run(loop_);
        g_dbus_connection_close_sync(connection_, nullptr, nullptr);
        g_object_unref(actions);
        g_object_unref(connection_);
        g_main_loop_unref(loop_);
        g_main_context_pop_thread_default(context_);
        g_main_context_unref(context_);
    }

    void call(const char* method, GVariant* with) {
        GVariant* answer = g_dbus_connection_call_sync(
            connection_, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
            method, with, nullptr, G_DBUS_CALL_FLAGS_NONE, -1, nullptr, nullptr);
        ASSERT_NE(answer, nullptr);
        g_variant_unref(answer);
    }

    static GDBusMessage* on_message(GDBusConnection*, GDBusMessage* message, gboolean incoming,
                                    gpointer data) {
        auto* self = static_cast<Ending*>(data);
        const char* member = g_dbus_message_get_member(message);
        if (incoming != FALSE && g_strcmp0(member, "CommandLine") == 0 &&
            ++self->launches_ == self->after_) {
            g_main_context_invoke(
                self->context_,
                [](gpointer ending) {
                    static_cast<Ending*>(ending)->call("ReleaseName", g_variant_new("(s)", kId));
                    return FALSE;
                },
                self);
        }
        return message;
    }

    const int after_;
    std::atomic<int> launches_{0};
    GMainContext* context_ = nullptr;
    GMainLoop* loop_ = nullptr;
    GDBusConnection* connection_ = nullptr;
    std::thread thread_;
};

TEST(LaunchElsewhere, WhatGLibSaysOfAnEditorThatEnded) {
    const std::string error = "GDBus.Error:org.freedesktop.DBus.Error.";
    EXPECT_TRUE(says_it_ended(error + "NoReply: Message recipient disconnected from message bus"));
    EXPECT_TRUE(says_it_ended(error + "UnknownMethod: No such interface"));
    EXPECT_TRUE(says_it_ended(error + "ServiceUnknown: The name is not activatable"));
    EXPECT_FALSE(says_it_ended(error + "AccessDenied: no"));
    EXPECT_FALSE(says_it_ended("NoReply: does not exist\n"));
    EXPECT_FALSE(says_it_ended(""));
}

TEST(LaunchElsewhere, ALaunchThatNobodyTakesBeginsAnew) {
    g_autofree char* daemon = g_find_program_in_path("dbus-daemon");
    if (daemon == nullptr) { // a package is built without one, and GTestDBus would end the program
        GTEST_SKIP() << "no dbus-daemon";
    }
    static GTestDBus* bus = g_test_dbus_new(G_TEST_DBUS_NONE);
    const std::string display = g_getenv("DISPLAY") != nullptr ? g_getenv("DISPLAY") : "";
    g_test_dbus_up(bus); // takes the display away
    g_setenv("DISPLAY", display.c_str(), TRUE);
    GDBusConnection* shared = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
    ASSERT_NE(shared, nullptr);
    g_dbus_connection_set_exit_on_close(shared, FALSE); // it outlives the bus
    // The launch becomes the editor in the end. Not asked before: GTK would take the other bus.
    if (gtk_init_check() == FALSE) {
        g_test_dbus_stop(bus);
        GTEST_SKIP() << "no display";
    }
    { // one that never goes: the launch gives up and says why
        const Ending ending(g_test_dbus_get_bus_address(bus), 1000);
        const auto make = [] {
            return gtk_application_new(kId, G_APPLICATION_HANDLES_COMMAND_LINE);
        };
        GtkApplication* app = make();
        testing::internal::CaptureStderr();
        EXPECT_EQ(launch_elsewhere(app, make, {"vermilion", "a.txt"}), 1);
        const std::string said = testing::internal::GetCapturedStderr();
        EXPECT_NE(said.find("Failed to register: GDBus.Error"), std::string::npos) << said;
        g_object_unref(app);
    }
    {
        const auto make = [] {
            return gtk_application_new(kId, G_APPLICATION_HANDLES_COMMAND_LINE);
        };
        const Ending ending(g_test_dbus_get_bus_address(bus), 3);
        GtkApplication* app = make();
        testing::internal::CaptureStderr();
        const std::optional<int> status = launch_elsewhere(app, make, {"vermilion", "a.txt"});
        EXPECT_EQ(testing::internal::GetCapturedStderr().find("GDBus.Error"), std::string::npos);
        EXPECT_FALSE(status.has_value()); // this one runs now
        EXPECT_FALSE(g_application_get_is_remote(G_APPLICATION(app)));
        EXPECT_EQ(ending.launches(), 3);
        g_object_unref(app);
    }
    g_test_dbus_stop(bus); // the last unref would wait for GTK to let its connection go
}

} // namespace
