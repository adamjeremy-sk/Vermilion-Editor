// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// RecoveryRun: the mark in the folder of the copies, and the copies renamed to their new program.

#include "core/recovery_run.h"

#include <glib.h>
#include <unistd.h>

#include <algorithm>
#include <optional>
#include <utility>

#include "core/recovery_folder.h"

namespace vermilion {

namespace {

constexpr std::size_t kOwnerDigits = 12;

std::string new_owner() {
    std::string owner = "r";
    while (owner.size() < 1 + kOwnerDigits) {
        owner += "0123456789abcdef"[g_random_int_range(0, 16)];
    }
    return owner;
}

} // namespace

std::string_view recovery_owner(std::string_view id) {
    constexpr std::size_t size = 1 + kOwnerDigits;
    if (id.size() <= size || id[0] != 'r' || id[size] != '-') {
        return {};
    }
    const std::string_view owner = id.substr(0, size);
    const bool digits = std::all_of(owner.begin() + 1, owner.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
    return digits ? owner : std::string_view{};
}

RecoveryRun::RecoveryRun(const RecoveryStore& store) : store_(store), owner_(new_owner()) {}

RecoveryRun::~RecoveryRun() {
    if (fd_ < 0) {
        return;
    }
    if (const auto folder = RecoveryFolder::open(store_.folder());
        folder.is_ok() && folder.value()) {
        folder.value()->remove(std::string(kRecoveryRunPrefix) + owner_);
    }
    ::close(fd_);
}

std::string RecoveryRun::new_id() const {
    return owner_ + "-" + new_recovery_id();
}

void RecoveryRun::hold() {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (store_.folder().empty()) {
        return;
    }
    const auto folder = RecoveryFolder::make(store_.folder());
    const std::string mark = std::string(kRecoveryRunPrefix) + owner_;
    if (!folder.is_ok() || (fd_ >= 0 && folder.value().leads_to(mark, fd_))) {
        return;
    }
    if (fd_ >= 0) {
        ::close(fd_); // the folder was deleted while the program ran, and the mark with it
    }
    fd_ = folder.value().make_locked(mark);
}

std::string RecoveryRun::claim(const std::string& id) {
    hold();
    const std::string own = new_id();
    switch (store_.rename(id, own)) {
    case RecoveryStore::Renamed::Yes:
        return own;
    case RecoveryStore::Renamed::Gone:
        return {};
    case RecoveryStore::Renamed::Failed:
        break;
    }
    return id;
}

} // namespace vermilion
