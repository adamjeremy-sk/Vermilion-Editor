// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of an Undo behind a reload in the real tabs, with real files: whatever led there, a save
// never writes over what another program wrote without a question. Found by a review of 28 December
// 2026. They skip without a display.

#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <string>

#include "flow/document_observer.h"
#include "own_text_util.h"
#include "read_back_test_util.h"
#include "ui/editor_page.h"

using namespace read_back_test; // NOLINT: the names of the fixture

namespace {

// What the recovery copies are told of the file.
struct Watch : vermilion::DocumentObserver {
    std::optional<vermilion::FileVersion> last;
    void document_edited(DocumentId, std::uint64_t) override {}
    void document_modified(DocumentId, bool) override {}
    void document_saved(DocumentId) override {}
    void document_reloading(DocumentId) override {}
    void document_synced(DocumentId, std::optional<vermilion::FileVersion> v) override { last = v; }
    void document_deleted_on_disk(DocumentId, std::uint64_t) override {}
    void document_closing(DocumentId) override {}
};
class ReloadUndoTest : public ReadBackTest {
protected:
    ScanResult scan() {
        std::optional<ScanResult> found;
        vermilion::FileProbe reading(
            path_,
            vermilion::FileProbe::Callbacks{
                [](int) {},
                [&found](const vermilion::FileProbe::Result& result) { found = result.scan; }});
        EXPECT_TRUE(pump_until([&found] { return found.has_value(); }));
        return *found;
    }
    void reload(const std::string& bytes) {
        write_file(path_, bytes);
        ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
        ASSERT_TRUE(pump_until([this] { return tabs_->editor(id_)->quiet(); }));
        ASSERT_EQ(tabs_->editor(id_)->text(), bytes);
    }
    // The save must not write over what the other program wrote.
    void expect_asks(const std::string& theirs) {
        const std::size_t before = outcomes_.size();
        saves_->save(id_);
        ASSERT_TRUE(pump_until([&] { return outcomes_.size() > before; }));
        EXPECT_EQ(outcomes_.back(), DocumentSaver::Outcome::ChangedOnDisk);
        EXPECT_EQ(read_file(path_), theirs);
        spin(50);
    }
};
// Opened, reloaded, saved without an edit, reloaded, undone.
TEST_F(ReloadUndoTest, SaveBetweenTwoReloads) {
    document().undo();
    reload("A\n");
    ASSERT_TRUE(save_and_wait());
    reload("B of another program\n");
    document().undo();
    EXPECT_EQ(tabs_->editor(id_)->text(), "one\n");
    expect_asks("B of another program\n");
}
// The same without the save.
TEST_F(ReloadUndoTest, TwoReloadsWithNoSaveBetween) {
    document().undo();
    reload("A\n");
    reload("B of another program\n");
    document().undo();
    expect_asks("B of another program\n");
}
// A new document, saved, changed by another program, reloaded, undone.
TEST_F(ReloadUndoTest, UntitledSavedThenReloaded) {
    tabs_->close(id_);
    path_ = folder_ + "/new.txt";
    tabs_->add_untitled();
    id_ = *list_.active();
    vermilion::test::type_in(document(), "mine\n");
    std::optional<bool> saved;
    saves_->save_to(id_, path_, [&saved](bool ok) { saved = ok; });
    ASSERT_TRUE(pump_until([&saved] { return saved.has_value(); }));
    ASSERT_EQ(read_file(path_), "mine\n");
    reload("B of another program\n");
    document().undo();
    EXPECT_EQ(tabs_->editor(id_)->text(), "mine\n");
    expect_asks("B of another program\n");
}
// A recovered document whose file has changed: Reload, then Undo to have the recovered text back.
TEST_F(ReloadUndoTest, RecoveredThenReloaded) {
    tabs_->close(id_);
    DocumentTabs::Recovered r;
    r.text = "recovered\n";
    r.path = path_;
    r.file_version = vermilion::FileVersion(1);
    id_ = tabs_->add_recovered(r);
    reload("B of another program\n");
    document().undo();
    EXPECT_EQ(tabs_->editor(id_)->text(), "recovered\n");
    expect_asks("B of another program\n");
}
// A save that could not be read back leaves no baseline; then a reload and an Undo.
TEST_F(ReloadUndoTest, NotReadBackThenReloaded) {
    tabs_->editor(id_)->set_saved_checker(
        [](const std::string&, const std::string&, const vermilion::TextFormat&) {
            return vermilion::SavedCheck{};
        });
    save_and_wait();
    keep_right();
    reload("B of another program\n");
    document().undo();
    expect_asks("B of another program\n");
}
TEST_F(ReloadUndoTest, TheCopyIsOfTheFileAsItWas) {
    watch(); // the window's own controller for changes on disk
    Watch seen;
    tabs_->set_observer(&seen);
    ASSERT_TRUE(save_and_wait());
    spin(20);
    write_file(path_, "B of another program\n");
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    spin(200);
    ASSERT_TRUE(seen.last.has_value());
    const auto of_b = *seen.last;
    document().undo();
    spin(500); // the look at the file, and its bar
    EXPECT_TRUE(tabs_->editor(id_)->banner_visible());
    const auto known = vermilion::version_of(tabs_->editor(id_)->baseline()->stamp);
    EXPECT_NE(known.mtime_us, of_b.mtime_us); // the page knows that its text is of the old file
    EXPECT_EQ(seen.last->mtime_us, known.mtime_us) << "the recovery copy is told the new one";
    // After a crash: the copy with that header is opened and saved.
    DocumentTabs::Recovered r;
    r.text = tabs_->editor(id_)->text();
    r.path = path_;
    r.file_version = seen.last;
    tabs_->set_observer(nullptr);
    external_.reset();
    tabs_->close(id_);
    id_ = tabs_->add_recovered(r);
    const std::size_t before = outcomes_.size();
    saves_->save(id_);
    ASSERT_TRUE(pump_until([&] { return outcomes_.size() > before; }));
    EXPECT_EQ(outcomes_.back(), DocumentSaver::Outcome::ChangedOnDisk);
    EXPECT_EQ(read_file(path_), "B of another program\n");
    spin(50);
}
} // namespace
