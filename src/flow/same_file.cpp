// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Compares a file with the candidates on a worker thread, for a limited time.

#include "flow/same_file.h"

#include <memory>
#include <utility>

namespace vermilion {

bool SameFile::ask(const std::string& path, const PathLook& look, const Candidates& candidates,
                   unsigned limit_ms, Done done) {
    if (look.place || look.kind != PathKind::File || !candidates) {
        return false;
    }
    std::vector<std::string> others = candidates(look);
    if (others.empty()) {
        return false;
    }
    const auto waiting = std::make_shared<Done>(std::move(done));
    const auto end = [this, waiting](const std::optional<std::string>& same) {
        const Done answer = std::exchange(*waiting, nullptr);
        if (answer) {
            limit_.stop();
            answer(same); // may be the end of this object
        }
    };
    limit_.start(limit_ms, [end] { end(std::nullopt); });
    work_.run<std::optional<std::string>>(
        [path, others = std::move(others)](const CancelCheck& /*cancelled*/) {
            return same_file_among(path, others);
        },
        end, BackgroundPriority::Own);
    return true;
}

} // namespace vermilion
