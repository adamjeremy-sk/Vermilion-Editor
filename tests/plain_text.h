// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The simplest EditedText there is: a string of characters, for tests that need no toolkit.

#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "text/edited_text.h"

// ASCII only, so that a character is a byte. It counts its steps of Undo and says when a step or a
// hush is still open.
class PlainText : public vermilion::EditedText {
public:
    explicit PlainText(std::string text) : text_(std::move(text)) {}

    std::uint64_t exchanged() const override { return 0; }
    int characters() const override { return static_cast<int>(text_.size()); }
    std::string all() const override { return text_; }
    std::string piece(int from, int to) const override {
        return text_.substr(static_cast<std::size_t>(from), static_cast<std::size_t>(to - from));
    }
    bool starts_line(int at) const override {
        return at == 0 || text_[static_cast<std::size_t>(at) - 1] == '\n';
    }
    int line_of(int at) const override {
        return static_cast<int>(std::count(text_.begin(), text_.begin() + at, '\n'));
    }
    int line_start(int line) const override {
        std::size_t at = 0;
        for (; line > 0 && at < text_.size(); ++at) {
            line -= text_[at] == '\n' ? 1 : 0;
        }
        return static_cast<int>(at);
    }
    vermilion::TextSelection selection() const override { return selection_; }
    void select(vermilion::TextSelection selection) override { selection_ = selection; }

    void replace(int from, int to, std::string_view with) override {
        const int added = static_cast<int>(with.size());
        for (const auto& [id, changing] : std::map<int, Changing>(listeners_)) {
            changing(from, to - from, added);
        }
        text_.replace(static_cast<std::size_t>(from), static_cast<std::size_t>(to - from), with);
        const auto moved = [&](int at) {
            return at < from ? at : added + (at <= to ? from : at - (to - from));
        };
        selection_ = {moved(selection_.anchor), moved(selection_.cursor)};
    }

    void replace_parts(int from, int to, std::string_view with,
                       const std::vector<vermilion::TextChange>& /*parts*/) override {
        replace(from, to, with);
    }

    void begin_step() override {
        if (depth_++ == 0) {
            ++steps;
        }
    }
    void end_step() override { --depth_; }
    bool step_open() const { return depth_ != 0; }

    std::unique_ptr<Hush> hush() override { return std::make_unique<Counted>(hushes); }
    std::unique_ptr<Listener> listen(Changing changing) override {
        listeners_[next_] = std::move(changing);
        return std::make_unique<Ear>(listeners_, next_++);
    }

    int steps = 0;
    int hushes = 0; // that are kept now

private:
    struct Counted : Hush {
        explicit Counted(int& count) : count_(count) { ++count_; }
        ~Counted() override { --count_; }
        int& count_;
    };
    struct Ear : Listener {
        Ear(std::map<int, Changing>& all, int id) : all_(all), id_(id) {}
        ~Ear() override { all_.erase(id_); }
        std::map<int, Changing>& all_;
        int id_;
    };

    std::string text_;
    vermilion::TextSelection selection_;
    int depth_ = 0;
    int next_ = 0;
    std::map<int, Changing> listeners_;
};
