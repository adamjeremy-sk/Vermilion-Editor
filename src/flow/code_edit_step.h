// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// One step of Undo made of several edits.

#pragma once

#include <memory>

#include "text/edited_text.h"

namespace vermilion {

// Everything until its end is one step of Undo, and what is selected is told once, after it.
class OneStep {
public:
    explicit OneStep(EditedText& text) : text_(text), hush_(text.hush()) { text_.begin_step(); }
    ~OneStep() { text_.end_step(); }
    OneStep(const OneStep&) = delete;
    OneStep& operator=(const OneStep&) = delete;

private:
    EditedText& text_;
    std::unique_ptr<EditedText::Hush> hush_; // its end comes after the step's
};

} // namespace vermilion
