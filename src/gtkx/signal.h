// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// RAII signal connections: a lambda connected to a GObject signal, disconnected on destruction.

#pragma once

#include <glib-object.h>

#include <functional>
#include <memory>
#include <utility>

namespace vermilion::gtkx {

// The instance may go before the connection: then there is nothing left to disconnect. It can also
// be disconnected while the instance is being taken down, so an owner that goes when a widget says
// "destroy" is not called any more by handlers that come later. (GLib's own weak pointer says
// "gone" from the beginning of that.) Main loop only.
class SignalConnection {
public:
    SignalConnection() = default;
    ~SignalConnection();

    SignalConnection(const SignalConnection&) = delete;
    SignalConnection& operator=(const SignalConnection&) = delete;

    SignalConnection(SignalConnection&& other) noexcept;
    SignalConnection& operator=(SignalConnection&& other) noexcept;

    // True until disconnect() or detach(); it does not say whether the instance is still alive.
    explicit operator bool() const;

    void disconnect();
    void detach();

private:
    // Hears of the end of the instance, which comes after its handlers are gone.
    struct Link {
        explicit Link(GObject* of);
        ~Link();
        Link(const Link&) = delete;
        Link& operator=(const Link&) = delete;
        static void on_gone(gpointer link, GObject* instance);

        GObject* instance; // borrowed; null once it is gone
    };

    explicit SignalConnection(gpointer instance, gulong handler_id);

    template <typename Sig, typename F>
    friend SignalConnection connect(gpointer instance, const char* signal_name, F&& callback);
    template <typename Sig, typename F>
    friend SignalConnection connect_after(gpointer instance, const char* signal_name, F&& callback);

    std::unique_ptr<Link> link_;
    gulong handler_id_ = 0;
    bool active_ = false;
};

namespace detail {

template <typename Sig>
struct Holder;

template <typename R, typename... Args>
struct Holder<R(Args...)> {
    std::function<R(Args...)> fn;
};

template <typename Sig>
struct Trampoline;

template <typename R, typename... Args>
struct Trampoline<R(Args...)> {
    static R call(Args... args, gpointer user_data) {
        auto* holder = static_cast<Holder<R(Args...)>*>(user_data);
        return holder->fn(args...);
    }
};

template <typename Sig>
void holder_destroy_notify(gpointer data, GClosure* closure) {
    (void)closure;
    delete static_cast<Holder<Sig>*>(data);
}

} // namespace detail

namespace detail {

// Connects `callback` with `flags`; the handler's id, or 0 when nothing was connected.
template <typename Sig, typename F>
gulong connect_with(gpointer instance, const char* signal_name, F&& callback, GConnectFlags flags) {
    if (instance == nullptr) {
        return 0;
    }
    std::unique_ptr<Holder<Sig>> holder(new Holder<Sig>());
    holder->fn = std::forward<F>(callback);
    const gulong id =
        g_signal_connect_data(instance, signal_name, G_CALLBACK(&Trampoline<Sig>::call),
                              holder.get(), &holder_destroy_notify<Sig>, flags);
    if (id != 0) {
        holder.release();
    }
    return id;
}

} // namespace detail

template <typename Sig, typename F>
SignalConnection connect(gpointer instance, const char* signal_name, F&& callback) {
    const gulong id = detail::connect_with<Sig>(instance, signal_name, std::forward<F>(callback),
                                                G_CONNECT_DEFAULT);
    return id == 0 ? SignalConnection() : SignalConnection(instance, id);
}

// As connect(), but the callback runs after the signal's default handler (G_CONNECT_AFTER): after
// a text buffer's "insert-text" the location points past the inserted text.
template <typename Sig, typename F>
SignalConnection connect_after(gpointer instance, const char* signal_name, F&& callback) {
    const gulong id = detail::connect_with<Sig>(instance, signal_name, std::forward<F>(callback),
                                                G_CONNECT_AFTER);
    return id == 0 ? SignalConnection() : SignalConnection(instance, id);
}

} // namespace vermilion::gtkx
