// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Plays random orders of what a person, another program and slow disks do to one document, with the
// real controllers of saves, reloads and Reopen as, against one rule: a person's text is never gone
// without a question that said so. The page and the questions are played.

#include <glib.h>
#include <gtest/gtest.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "core/baseline.h"
#include "core/document_list.h"
#include "core/file_stamp.h"
#include "core/open_arguments.h"
#include "core/text_merge.h"
#include "core/text_scan.h"
#include "flow/document_events.h"
#include "flow/external_change_controller.h"
#include "flow/glib_timer.h"
#include "flow/save_controller.h"

namespace {

std::atomic<unsigned> slow_us{0}; // how long the disk takes for each read of a worker thread

} // namespace

extern "C" ssize_t read(int fd, void* bytes, size_t size) {
    if (const unsigned wait = slow_us; wait != 0 && ::syscall(SYS_gettid) != ::getpid()) {
        g_usleep(wait);
    }
    return ::syscall(SYS_read, fd, bytes, size);
}

namespace {

namespace fs = std::filesystem;
using vermilion::Baseline;
using vermilion::DocumentEvents;
using vermilion::DocumentId;
using vermilion::DocumentList;
using vermilion::DocumentPages;
using vermilion::DocumentRecord;
using vermilion::ExternalChangeController;
using vermilion::ExternalChangeHost;
using vermilion::FileLook;
using vermilion::FileStamp;
using vermilion::FileText;
using vermilion::GlibTimer;
using vermilion::ReadBack;
using vermilion::SaveController;
using vermilion::SaveHost;
using vermilion::ScanResult;
using vermilion::TextEncoding;
using vermilion::TextFormat;
using Outcome = vermilion::DocumentSaver::Outcome;
using Text = std::shared_ptr<const std::string>;

// One document, its page and its file.
class World {
public:
    World(const std::string& folder, unsigned seed);
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    // Plays one order of things. Empty when all is well, or the fault and what led to it.
    std::string play();

private:
    struct Question {
        std::string text;
        int buttons = 2;
        std::uint64_t edits = 0; // of the text that it came for
        std::function<void(int)> answer;
    };
    struct Pages : DocumentPages {
        explicit Pages(World& world) : of(world) {}
        std::optional<Page> page(DocumentId id) const override;
        std::optional<Baseline> baseline(DocumentId) const override { return of.baseline_; }
        vermilion::FilePlace place(DocumentId) const override { return {}; }
        Loaded loaded(DocumentId) const override { return {}; }
        void load(DocumentId id, const std::string& path, TextEncoding encoding,
                  const ScanResult& scan, bool at_once) override;
        void finish_load(DocumentId, const std::string&, bool) override {}
        void set_locked(DocumentId, bool locked) override { of.locked_ = locked; }
        void mark_modified(DocumentId id) override { of.set_modified(id); }
        void note_file_mode(DocumentId, unsigned) override {}
        void keep_view(DocumentId) override {}
        void keep_format(DocumentId) override {}
        void restore_view(DocumentId) override {}
        void refresh_tab(DocumentId) override {}
        World& of;
    };
    struct Outside : ExternalChangeHost {
        explicit Outside(World& world) : of(world) {}
        std::optional<PageState> page_state(DocumentId id) const override;
        void set_baseline(DocumentId, const FileStamp& stamp) override {
            if (of.baseline_) { // as DocumentFile: a page whose file is being read has none yet
                of.baseline_->stamp = stamp;
            }
        }
        void show_banner(DocumentId, vermilion::BannerOffer offer) override {
            of.banner_ = std::move(offer);
        }
        void hide_banner(DocumentId) override { of.banner_.reset(); }
        Text merge_base(DocumentId) const override { return of.escapes_ ? nullptr : of.base_; }
        std::optional<vermilion::MergeTexts> begin_merge(DocumentId) override;
        void give_up_merge(DocumentId) override { of.locked_ = of.merging_ = false; }
        bool end_merge(DocumentId, const vermilion::GatheredEdits& edits, const FileStamp& stamp,
                       FileText theirs, const std::vector<vermilion::DiffPlace>&) override;
        bool reload(DocumentId id, const ScanResult& scan, const std::string& line) override {
            of.only_here_ = of.list_.find(id)->needs_save();
            return of.events_->reload(id, scan, line);
        }
        void mark_modified(DocumentId id) override { of.events_->mark_modified(id); }
        void deleted_on_disk(DocumentId id) override { of.events_->note_deleted_on_disk(id); }
        void ask_reload_anyway(const std::string& text, const std::string& detail,
                               std::function<void()> go) override {
            of.ask_outside(text + " " + detail, std::move(go));
        }
        void ask_reload(const std::string& text, const std::string& detail, const std::string&,
                        bool, std::function<void(bool)> go) override {
            of.ask_outside(text + " " + detail, [go = std::move(go)] { go(false); });
        }
        void save_again(DocumentId id) override { of.saves_->save(id); }
        void message(const std::string&) override {}
        World& of;
    };
    struct Window : SaveHost {
        explicit Window(World& world) : of(world) {}
        std::optional<Page> page(DocumentId id) const override;
        std::size_t undecided(DocumentId) const override { return 0; }
        void save(DocumentId id, const std::string& path, const TextFormat&, bool over,
                  bool) override {
            of.save(id, path, over);
        }
        void give_up_reopen(DocumentId id) override { of.events_->give_up_reopen(id); }
        void guess_language(DocumentId, const std::string&) override {}
        void hide_banner(DocumentId) override { of.banner_.reset(); }
        void refresh_tab(DocumentId) override {}
        void select(DocumentId) override {}
        void close(DocumentId) override { of.close(); }
        void ask(const std::string& message, const std::string&,
                 const std::vector<std::string>& buttons,
                 std::function<void(int)> on_answer) override;
        void choose_name(const DocumentRecord&,
                         std::function<void(const std::string&)> chosen) override;
        void forget_recent(const std::string&) override {}
        World& of;
    };

    int pick(int below) { return static_cast<int>(random_() % static_cast<unsigned>(below)); }
    void turn() {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(static_cast<gulong>(pick(3)) * 100);
    }
    bool busy() const { return locked_ || loading_ || saving_; }
    bool at_rest() const {
        return questions_.empty() && !list_.held(id_) && !external_->busy() && !busy();
    }
    void did(const std::string& what) { done_ += what + "; "; }
    void fault(const std::string& what) { wrong_ = wrong_.empty() ? what : wrong_; }
    const std::string& path() const { return list_.find(id_)->path; }
    void later(std::function<void()> work);

    void step();
    void foreign();
    void person(int which);
    void reopen();
    void set_modified(DocumentId id);
    void wants_to_save();
    void ask_outside(const std::string& text, std::function<void()> go);
    void put(Question question);
    void answer();
    void replace(const std::string& text, bool only_here, bool back);
    void take_load(const ScanResult& scan, bool at_once);
    void save(DocumentId id, const std::string& path, bool over);
    void close();

    std::string folder_;
    std::mt19937 random_;
    DocumentList list_;
    Pages pages_{*this};
    Outside outside_{*this};
    Window window_{*this};
    std::unique_ptr<DocumentEvents> events_;
    std::unique_ptr<ExternalChangeController> external_;
    std::unique_ptr<SaveController> saves_;
    std::vector<guint> sources_; // later()
    DocumentId id_ = 0;

    // The page.
    bool open_ = true;
    std::string text_;
    bool escapes_ = false; // the text stands for bytes that are none
    bool modified_ = false;
    bool locked_ = false;
    bool merging_ = false;
    bool loading_ = false;
    bool saving_ = false;
    std::uint64_t edits_ = 1;
    ReadBack read_back_ = ReadBack::None;
    std::optional<Baseline> baseline_;
    Text base_;
    std::optional<vermilion::BannerOffer> banner_;

    std::vector<Question> questions_;
    std::uint64_t lost_told_ = 0; // the text that a question has said will be lost, by its edits
    std::uint64_t given_up_ = 0;  // and the one of Close Without Saving
    std::optional<std::uint64_t> answered_; // while an answer is carried out
    bool only_here_ = false; // the text that a reload is about to replace is nowhere else
    bool leaving_ = false;   // a close or a quit is asked for, and nobody has heard of it since
    int writes_ = 0;
    std::string wrong_;
    std::string done_;
};

std::optional<std::string> read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream all;
    all << in.rdbuf();
    return in.is_open() ? std::optional<std::string>(all.str()) : std::nullopt;
}

void write_file(const std::string& path, const std::string& bytes) {
    std::ofstream(path, std::ios::binary | std::ios::trunc) << bytes;
}

FileStamp stamp_of_file(const std::string& path) {
    vermilion::TextScanner scanner;
    const std::string bytes = read_file(path).value_or("");
    scanner.feed(bytes.data(), bytes.size());
    struct stat st {};
    ::stat(path.c_str(), &st);
    ScanResult scan = scanner.finish();
    scan.mtime_us = vermilion::file_time_us(st.st_mtim.tv_sec, st.st_mtim.tv_nsec / 1000);
    scan.changed_us = vermilion::file_time_us(st.st_ctim.tv_sec, st.st_ctim.tv_nsec / 1000);
    scan.read_us = g_get_real_time();
    return vermilion::file_stamp(scan);
}

World::World(const std::string& folder, unsigned seed) : folder_(folder), random_(seed) {
    const std::string path = folder + "/" + std::to_string(seed) + ".txt";
    write_file(path, "one\ntwo\nthree\n");
    list_.set_released([this](DocumentId id) {
        later([this, id] {
            events_->released(id);
            external_->settled(id);
        });
    });
    DocumentEvents::Callbacks events;
    events.changed = [] {};
    events.message = [](const std::string&) {};
    events.load_failed = [](const std::string&, const std::string&) {};
    events.saved = [this](DocumentId id, Outcome outcome, const std::string& error) {
        saves_->on_saved(id, outcome, error);
    };
    events.settled = [this](DocumentId id) { external_->settled(id); };
    events_ = std::make_unique<DocumentEvents>(list_, pages_, std::move(events));
    external_ =
        std::make_unique<ExternalChangeController>(list_, outside_, std::make_unique<GlibTimer>());
    SaveController::Callbacks saves;
    saves.changed = [] {};
    saves.message = [](const std::string&) {};
    saves.error = [](const std::string&, const std::string&) {};
    saves.look = [this](DocumentId id, std::function<void(FileLook)> done) {
        external_->look(id, std::move(done));
    };
    saves.not_as_saved = [this](DocumentId id) { external_->check(id); };
    saves_ = std::make_unique<SaveController>(window_, list_, std::move(saves), 300);
    // The share of a new name takes its time too, now and then longer than anybody waits.
    saves_->set_looker([](const std::string& name) {
        if (const unsigned wait = slow_us; wait != 0) {
            g_usleep(wait > 10000 ? 350 * 1000 : 10 * wait);
        }
        return vermilion::look_at_path(name);
    });
    id_ = list_.add_file(path, "a.txt", TextFormat{}, false);
    text_ = *read_file(path);
    base_ = std::make_shared<const std::string>(text_);
    baseline_ = Baseline{path, stamp_of_file(path)};
}

World::~World() {
    list_.set_released({});
    external_.reset();
    saves_.reset();
    events_.reset();
    for (const guint source : std::exchange(sources_, {})) {
        g_source_remove(source);
    }
}

// From the main loop, in a moment.
void World::later(std::function<void()> work) {
    struct Call {
        World* world;
        std::function<void()> work;
        guint source;
    };
    auto* call = new Call{this, std::move(work), 0};
    call->source = g_timeout_add_full(
        G_PRIORITY_DEFAULT, static_cast<guint>(pick(4)),
        [](gpointer data) -> gboolean {
            auto* one = static_cast<Call*>(data);
            std::vector<guint>& sources = one->world->sources_;
            sources.erase(std::find(sources.begin(), sources.end(), one->source));
            one->work();
            return G_SOURCE_REMOVE;
        },
        call, [](gpointer data) { delete static_cast<Call*>(data); });
    sources_.push_back(call->source);
}

std::string World::play() {
    for (int steps = 6 + pick(14); steps > 0 && open_ && wrong_.empty(); --steps) {
        step();
        for (int turns = pick(3) == 0 ? 0 : pick(12); turns > 0; --turns) {
            turn();
        }
    }
    // Every question gets its answer, and everything comes to its end.
    slow_us = 0;
    const gint64 end = g_get_monotonic_time() + 10 * G_USEC_PER_SEC;
    const gint64 heard = g_get_monotonic_time() + 1500 * 1000;
    for (int still = 0; open_ && wrong_.empty() && still < 15; still = at_rest() ? still + 1 : 0) {
        if (still == 14 && leaving_ && g_get_monotonic_time() < heard) {
            still = 0; // the file is being looked at for it
        }
        if (!questions_.empty()) {
            answer();
        }
        turn();
        if (g_get_monotonic_time() > end) {
            fault(std::string("it never comes to rest: held ") + (list_.held(id_) ? "1" : "0") +
                  ", looks " + (external_->busy() ? "1" : "0") + ", page " + (busy() ? "1" : "0"));
        }
    }
    if (open_ && leaving_) {
        fault("a close or a quit was forgotten without a word");
    }
    return wrong_.empty() ? std::string() : wrong_ + "\nafter: " + done_;
}

void World::step() {
    const int disk = pick(20);
    slow_us = disk == 0 ? 15000 : disk < 7 ? 3000 : 0;
    const int which = pick(18);
    if (which < 5) {
        foreign();
    } else if (!questions_.empty()) {
        answer(); // nothing else can be done while one is open
    } else {
        person(which);
    }
}

void World::foreign() {
    const int kind = pick(8);
    const std::string number = std::to_string(++writes_);
    did("other program " + std::to_string(kind));
    if (kind == 0) {
        fs::remove(path());
    } else {
        write_file(path(), kind < 5    ? "one\ntheirs " + number + "\nthree\n"
                           : kind == 5 ? "nul " + number + std::string("\0\n", 2)
                           : kind == 6 ? "bad \xE9 " + number + "\n"
                                       : "all new " + number + "\n");
    }
    external_->check(id_);
}

void World::person(int which) {
    switch (which) {
    case 5:
    case 6:
    case 7:
        if (!busy() && !list_.find(id_)->read_only) {
            did("types");
            text_ += "mine " + std::to_string(edits_) + "\n";
            ++edits_;
            set_modified(id_);
        }
        break;
    case 8:
    case 9:
    case 10:
    case 11:
        if (banner_) {
            const vermilion::BannerOffer offer = *banner_;
            const int button = pick(4);
            did("bar " + std::to_string(button));
            if (button == 0 && offer.on_secondary) {
                offer.on_secondary();
            } else if (button == 1 && offer.on_merge) {
                offer.on_merge();
            } else {
                offer.on_primary();
            }
        }
        break;
    case 12:
        did("Ctrl+R");
        external_->reload_from_disk(id_);
        break;
    case 13:
        if (!busy()) {
            reopen();
        }
        break;
    case 14:
        did("Ctrl+S");
        wants_to_save();
        saves_->save(id_);
        break;
    case 15:
        did("Save As");
        saves_->save_as(id_);
        break;
    case 16:
        did("Ctrl+W");
        leaving_ = true;
        saves_->request_close(id_);
        break;
    default:
        did("quit");
        leaving_ = true;
        saves_->ask_before_quit([this] { close(); });
    }
}

// As FormatCommands does it.
void World::reopen() {
    const TextEncoding encoding = pick(2) == 0 ? TextEncoding::Utf8 : TextEncoding::Latin1;
    did("reopen");
    if (!list_.find(id_)->needs_save()) {
        events_->reopen(id_, encoding);
        return;
    }
    const auto hold =
        std::make_shared<DocumentList::Hold>(list_.hold(id_, DocumentList::HoldFor::Question));
    put(Question{"Discard Changes and Reopen?", 2, edits_, [this, hold, encoding](int button) {
                     hold->reset();
                     if (button == 0) {
                         lost_told_ = edits_;
                         events_->reopen(id_, encoding);
                     }
                 }});
}

void World::set_modified(DocumentId id) {
    modified_ = true;
    events_->on_modified(id, true);
}

// The last word counts: whoever saves a text does not want to lose it any longer. Once the bytes of
// another one are being loaded it is too late, which the status line says.
void World::wants_to_save() {
    lost_told_ = loading_ ? lost_told_ : 0;
}

void World::ask_outside(const std::string& text, std::function<void()> go) {
    const bool told = text.find("will be lost") != std::string::npos;
    put(Question{text, 2, edits_, [this, told, go = std::move(go)](int button) {
                     if (button == 0) {
                         lost_told_ = told ? edits_ : lost_told_;
                         go();
                     }
                 }});
}

void World::put(Question question) {
    did("[" + question.text + "]");
    leaving_ = false;
    questions_.push_back(std::move(question));
}

void World::answer() {
    const Question question = questions_.back(); // the one in front
    questions_.pop_back();
    const int button = pick(question.buttons);
    did("answer " + std::to_string(button));
    if (question.edits != edits_) {
        fault("the text changed under " + question.text);
    }
    answered_ = question.edits;
    question.answer(button);
    answered_.reset();
}

// Another text comes. `back`: an Undo leads to the one that goes. What stands for bytes that are no
// text is nobody's work and cannot be saved.
void World::replace(const std::string& text, bool only_here, bool back) {
    if (!questions_.empty()) {
        fault("the text goes under " + questions_.front().text);
    }
    if (only_here && !back && !escapes_ && lost_told_ != edits_) {
        fault("a text that is nowhere else is gone, and nobody was told");
    }
    text_ = text;
    ++edits_;
    did("(another text)");
}

void World::close() {
    if (open_ && list_.find(id_)->needs_save() && given_up_ != edits_) {
        fault("closed with a text that is nowhere else");
    }
    did("closed");
    open_ = false;
}

std::optional<DocumentPages::Page> World::Pages::page(DocumentId) const {
    if (!of.open_) {
        return std::nullopt;
    }
    return Page{of.busy(), of.text_.size(), of.read_back_, of.edits_};
}

// A large file takes its time, and the old text stays until it is there.
void World::Pages::load(DocumentId /*id*/, const std::string& /*path*/, TextEncoding /*encoding*/,
                        const ScanResult& scan, bool at_once) {
    if (!at_once) {
        of.replace("", of.list_.find(of.id_)->needs_save(), false); // it is emptied at once
        of.only_here_ = false;
    }
    of.baseline_.reset();
    if (at_once && of.pick(2) == 0) {
        of.take_load(scan, at_once);
        return;
    }
    of.loading_ = true;
    of.later([this, scan, at_once] { of.take_load(scan, at_once); });
}

void World::take_load(const ScanResult& scan, bool at_once) {
    replace(*scan.bytes, only_here_, at_once && !scan.not_all_text && !escapes_);
    escapes_ = scan.not_all_text;
    base_ = std::make_shared<const std::string>(text_);
    baseline_ = Baseline{path(), vermilion::file_stamp(scan)};
    loading_ = false;
    modified_ = false;
    banner_.reset();
    events_->on_loaded(id_, !scan.not_all_text);
}

std::optional<ExternalChangeHost::PageState> World::Outside::page_state(DocumentId) const {
    if (!of.open_) {
        return std::nullopt;
    }
    PageState state;
    state.quiet = !of.busy();
    state.edits = of.edits_;
    state.baseline = of.baseline_;
    return state;
}

std::optional<vermilion::MergeTexts> World::Outside::begin_merge(DocumentId) {
    if (of.busy()) {
        return std::nullopt;
    }
    of.locked_ = of.merging_ = true;
    return vermilion::MergeTexts{FileText{of.base_, of.list_.find(of.id_)->format},
                                 std::make_shared<const std::string>(of.text_)};
}

bool World::Outside::end_merge(DocumentId, const vermilion::GatheredEdits& edits,
                               const FileStamp& stamp, FileText theirs,
                               const std::vector<vermilion::DiffPlace>&) {
    std::string text = of.text_; // every character is one byte here
    for (auto edit = edits.edits.rbegin(); edit != edits.edits.rend(); ++edit) {
        text.replace(edit->begin, edit->end - edit->begin, edit->text);
    }
    of.replace(text, true, true);
    of.locked_ = of.merging_ = false;
    of.base_ = theirs.text;
    of.baseline_->stamp = stamp;
    return true;
}

std::optional<SaveHost::Page> World::Window::page(DocumentId) const {
    if (!of.open_) {
        return std::nullopt;
    }
    Page page;
    page.saving = of.saving_;
    page.busy = of.busy();
    page.loading = of.loading_ || of.merging_;
    page.modified = of.modified_;
    page.read_back = of.read_back_;
    page.edits = of.edits_;
    return page;
}

void World::Window::ask(const std::string& message, const std::string&,
                        const std::vector<std::string>& buttons,
                        std::function<void(int)> on_answer) {
    const bool closing = buttons.size() == 3 && buttons[1] == "Close Without Saving";
    of.put(Question{message, static_cast<int>(buttons.size()), of.edits_,
                    [this, closing, on_answer = std::move(on_answer)](int button) {
                        of.given_up_ = closing && button == 1 ? of.edits_ : of.given_up_;
                        if (button == 0) { // Save, or Save Anyway
                            of.wants_to_save();
                        }
                        on_answer(button);
                    }});
}

void World::Window::choose_name(const DocumentRecord&,
                                std::function<void(const std::string&)> chosen) {
    const std::string name = of.path() + "+";
    of.put(Question{"Save As", 2, of.edits_, [this, chosen = std::move(chosen), name](int button) {
                        if (button == 0) {
                            of.wants_to_save();
                        }
                        chosen(button == 0 ? name : std::string());
                    }});
}

void World::save(DocumentId id, const std::string& path, bool over) {
    if (answered_ && *answered_ != edits_) {
        fault("the answer saves another text");
    }
    saving_ = true;
    later([this, id, path, over, text = text_, edits = edits_] {
        const bool own = baseline_ && baseline_->path == path;
        const bool there = fs::exists(path);
        const FileStamp now = stamp_of_file(path);
        Outcome outcome = Outcome::Saved;
        if (own && there && !over && now.hash != baseline_->stamp.hash) {
            outcome = Outcome::ChangedOnDisk;
        } else {
            write_file(path, text);
            baseline_ = Baseline{path, stamp_of_file(path)};
            base_ = std::make_shared<const std::string>(text);
            read_back_ = ReadBack::Same;
            if (edits == edits_) {
                modified_ = false;
                events_->on_modified(id, false);
            }
        }
        saving_ = false;
        events_->on_saved(id, outcome, std::string());
    });
}

// VERMILION_ORDERS="FIRST COUNT" plays others, and more of them.
TEST(KeptText, NoOrderOfThingsTakesATextUnasked) {
    g_autofree char* folder = g_dir_make_tmp("vermilion-kept-XXXXXX", nullptr);
    ASSERT_NE(folder, nullptr);
    unsigned first = 1;
    unsigned count = 300;
    if (const char* wish = std::getenv("VERMILION_ORDERS")) {
        std::istringstream(wish) >> first >> count;
    }
    int faults = 0;
    for (unsigned seed = first; seed < first + count && faults < 3; ++seed) {
        const std::string wrong = World(folder, seed).play();
        EXPECT_EQ(wrong, "") << "order " << seed;
        faults += wrong.empty() ? 0 : 1;
    }
    std::error_code ec;
    fs::remove_all(folder, ec);
}

} // namespace
