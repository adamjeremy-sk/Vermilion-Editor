// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Implementation of the lines --make-default and --revert-default print.

#include "core/default_messages.h"

namespace vermilion {
namespace {

// The last line of a report whose run changed the user's defaults: a running file manager may still
// hold the defaults it read when it started.
constexpr char kRestartLine[] =
    "A file manager that is already open may need a restart to see the change.\n";

} // namespace

std::string make_default_report(int before, int defaults, int total) {
    std::string text = "Vermilion is the default for " + std::to_string(defaults) + " of " +
                       std::to_string(total) + " types.\n";
    const int left = total - defaults;
    if (left > 0) {
        if (left == 1) {
            text += "1 stays with another program (a desktop-specific setting wins).\n";
        } else {
            text += std::to_string(left) + " stay with other programs (a desktop-specific setting "
                                           "wins).\n";
        }
    }
    if (defaults > before) {
        text += kRestartLine;
    }
    return text;
}

std::string revert_default_report(int put_back, int removed) {
    std::string text;
    if (put_back > 0) {
        if (put_back == 1) {
            text += "Your earlier program is back for 1 type.\n";
        } else {
            text += "Your earlier programs are back for " + std::to_string(put_back) + " types.\n";
        }
    }
    if (removed > 0) {
        if (removed == 1) {
            text += "1 type uses the system's default again.\n";
        } else {
            text += std::to_string(removed) + " types use the system's default again.\n";
        }
    }
    if (text.empty()) {
        return "Vermilion was not your default for any of its types: nothing changed.\n";
    }
    return text + kRestartLine;
}

std::string not_installed_message(const std::string& desktop_id) {
    return "Vermilion is not installed: there is no " + desktop_id +
           " in the applications folders.\n";
}

} // namespace vermilion
