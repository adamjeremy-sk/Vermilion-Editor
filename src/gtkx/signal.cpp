// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// SignalConnection implementation: a dead instance is safe, and so is a dying one.

#include "gtkx/signal.h"

namespace vermilion::gtkx {

SignalConnection::Link::Link(GObject* of) : instance(of) {
    g_object_weak_ref(instance, &Link::on_gone, this);
}

SignalConnection::Link::~Link() {
    if (instance != nullptr) {
        g_object_weak_unref(instance, &Link::on_gone, this);
    }
}

void SignalConnection::Link::on_gone(gpointer link, GObject* /*instance*/) {
    static_cast<Link*>(link)->instance = nullptr;
}

SignalConnection::SignalConnection(gpointer instance, gulong handler_id)
    : link_(std::make_unique<Link>(G_OBJECT(instance))), handler_id_(handler_id), active_(true) {}

SignalConnection::SignalConnection(SignalConnection&& other) noexcept
    : link_(std::move(other.link_)), handler_id_(other.handler_id_), active_(other.active_) {
    other.handler_id_ = 0;
    other.active_ = false;
}

SignalConnection& SignalConnection::operator=(SignalConnection&& other) noexcept {
    if (this != &other) {
        disconnect();
        link_ = std::move(other.link_);
        handler_id_ = other.handler_id_;
        active_ = other.active_;
        other.handler_id_ = 0;
        other.active_ = false;
    }
    return *this;
}

SignalConnection::~SignalConnection() {
    disconnect();
}

SignalConnection::operator bool() const {
    return active_;
}

// The handler may own what this connection belongs to, or hold the last reference to the instance,
// so everything is taken out before it goes.
void SignalConnection::disconnect() {
    const std::unique_ptr<Link> link = std::move(link_);
    const bool active = std::exchange(active_, false);
    if (!active || link == nullptr || link->instance == nullptr) {
        return;
    }
    GObject* instance = G_OBJECT(g_object_ref(link->instance));
    if (g_signal_handler_is_connected(instance, handler_id_) != FALSE) {
        g_signal_handler_disconnect(instance, handler_id_);
    }
    g_object_unref(instance);
}

void SignalConnection::detach() {
    active_ = false;
    link_.reset();
}

} // namespace vermilion::gtkx
