// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// WordCompletion, and its provider and proposals for GtkSourceView's list.

#include "ui/word_completion.h"

#include <algorithm>
#include <utility>

#include "ui/gtkx/string.h"

// One word in the list.
G_DECLARE_FINAL_TYPE(VermilionWord, vermilion_word, VERMILION, WORD, GObject)
struct _VermilionWord {
    GObject parent_instance;
    char* text;
};

static void vermilion_word_proposal_init(GtkSourceCompletionProposalInterface* iface) {
    iface->get_typed_text = [](GtkSourceCompletionProposal* proposal) {
        return g_strdup(VERMILION_WORD(proposal)->text);
    };
}

G_DEFINE_FINAL_TYPE_WITH_CODE(VermilionWord, vermilion_word, G_TYPE_OBJECT,
                              G_IMPLEMENT_INTERFACE(GTK_SOURCE_TYPE_COMPLETION_PROPOSAL,
                                                    vermilion_word_proposal_init))

static void vermilion_word_finalize(GObject* object) {
    g_free(VERMILION_WORD(object)->text);
    G_OBJECT_CLASS(vermilion_word_parent_class)->finalize(object);
}
static void vermilion_word_class_init(VermilionWordClass* klass) {
    G_OBJECT_CLASS(klass)->finalize = vermilion_word_finalize;
}
static void vermilion_word_init(VermilionWord* self) {
    self->text = nullptr;
}

// The provider: every view's list asks it.
G_DECLARE_FINAL_TYPE(VermilionWords, vermilion_words, VERMILION, WORDS, GObject)
struct _VermilionWords {
    GObject parent_instance;
    vermilion::ui::WordCompletion* owner; // null once it has gone
};

namespace {

using vermilion::gtkx::ObjectPtr;
using vermilion::ui::WordCompletion;

ObjectPtr<GListModel> list_of(const std::vector<std::string>& words) {
    GListStore* store = g_list_store_new(vermilion_word_get_type());
    for (const std::string& word : words) {
        auto* one = VERMILION_WORD(g_object_new(vermilion_word_get_type(), nullptr));
        one->text = g_strdup(word.c_str());
        g_list_store_append(store, one);
        g_object_unref(one);
    }
    return ObjectPtr<GListModel>::adopt(G_LIST_MODEL(store));
}

bool opens_by_itself(GtkSourceCompletionContext* context) {
    return gtk_source_completion_context_get_activation(context) ==
           GTK_SOURCE_COMPLETION_ACTIVATION_INTERACTIVE;
}

// What of a word stands before the cursor of the context's text, when it is to be finished there.
std::string wanted(const WordCompletion& owner, GtkSourceCompletionContext* context) {
    GtkSourceView* view = gtk_source_completion_context_get_view(context); // borrowed
    if (view == nullptr || !gtk_text_view_get_editable(GTK_TEXT_VIEW(view))) {
        return {};
    }
    GtkTextIter start;
    GtkTextIter cursor;
    std::string begun =
        WordCompletion::begun_word(gtk_text_view_get_buffer(GTK_TEXT_VIEW(view)), &start, &cursor);
    return opens_by_itself(context) && !owner.while_typing() ? std::string() : begun;
}

// The words are looked up from the first letter on, and shown from the second: GtkSourceView asks
// once for a word, and has the answer narrowed down after each letter.
bool too_short(const std::string& begun, GtkSourceCompletionContext* context) {
    return opens_by_itself(context) &&
           g_utf8_strlen(begun.c_str(), -1) < WordCompletion::kLettersTyped;
}

void populate_async(GtkSourceCompletionProvider* self, GtkSourceCompletionContext* context,
                    GCancellable* cancellable, GAsyncReadyCallback callback, gpointer data) {
    GTask* task = g_task_new(self, cancellable, callback, data);
    WordCompletion* owner = VERMILION_WORDS(self)->owner;
    const std::string begun = owner != nullptr ? wanted(*owner, context) : std::string();
    const bool none = too_short(begun, context);
    const auto done = [task, none](const std::vector<std::string>& words) {
        g_task_return_pointer(task, list_of(none ? std::vector<std::string>() : words).release(),
                              g_object_unref);
        g_object_unref(task);
    };
    if (begun.empty()) {
        done({});
        return;
    }
    owner->find(begun, done);
}

GListModel* populate_finish(GtkSourceCompletionProvider*, GAsyncResult* result, GError** error) {
    return G_LIST_MODEL(g_task_propagate_pointer(G_TASK(result), error));
}

// One more letter, or one less, in the same word.
void refilter(GtkSourceCompletionProvider* self, GtkSourceCompletionContext* context, GListModel*) {
    WordCompletion* owner = VERMILION_WORDS(self)->owner;
    const std::string begun = owner != nullptr ? wanted(*owner, context) : std::string();
    const ObjectPtr<GListModel> list =
        list_of(begun.empty() || too_short(begun, context) ? std::vector<std::string>()
                                                           : owner->narrowed(begun));
    gtk_source_completion_context_set_proposals_for_provider(context, self, list.get());
}

void display(GtkSourceCompletionProvider* self, GtkSourceCompletionContext* context,
             GtkSourceCompletionProposal* proposal, GtkSourceCompletionCell* cell) {
    if (gtk_source_completion_cell_get_column(cell) == GTK_SOURCE_COMPLETION_COLUMN_TYPED_TEXT) {
        const WordCompletion* owner = VERMILION_WORDS(self)->owner;
        const std::string begun = owner != nullptr ? wanted(*owner, context) : std::string();
        PangoAttrList* bold =
            gtk_source_completion_fuzzy_highlight(VERMILION_WORD(proposal)->text, begun.c_str());
        gtk_source_completion_cell_set_text_with_attributes(cell, VERMILION_WORD(proposal)->text,
                                                            bold);
        if (bold != nullptr) {
            pango_attr_list_unref(bold);
        }
    } else {
        gtk_source_completion_cell_set_text(cell, nullptr);
    }
}

// The word takes the place of what was typed of it: one Undo brings that back.
void activate(GtkSourceCompletionProvider*, GtkSourceCompletionContext* context,
              GtkSourceCompletionProposal* proposal) {
    GtkTextBuffer* buffer =
        GTK_TEXT_BUFFER(gtk_source_completion_context_get_buffer(context)); // borrowed
    GtkTextIter start;
    GtkTextIter cursor;
    WordCompletion::begun_word(buffer, &start, &cursor);
    gtk_text_buffer_begin_user_action(buffer);
    gtk_text_buffer_delete(buffer, &start, &cursor);
    gtk_text_buffer_insert(buffer, &start, VERMILION_WORD(proposal)->text, -1);
    gtk_text_buffer_end_user_action(buffer);
}

} // namespace

static void vermilion_words_provider_init(GtkSourceCompletionProviderInterface* iface) {
    iface->get_priority = [](GtkSourceCompletionProvider*, GtkSourceCompletionContext*) {
        return 0;
    };
    iface->populate_async = populate_async;
    iface->populate_finish = populate_finish;
    iface->refilter = refilter;
    iface->display = display;
    iface->activate = activate;
}

G_DEFINE_FINAL_TYPE_WITH_CODE(VermilionWords, vermilion_words, G_TYPE_OBJECT,
                              G_IMPLEMENT_INTERFACE(GTK_SOURCE_TYPE_COMPLETION_PROVIDER,
                                                    vermilion_words_provider_init))

static void vermilion_words_class_init(VermilionWordsClass*) {}
static void vermilion_words_init(VermilionWords* self) {
    self->owner = nullptr;
}

namespace vermilion::ui {

WordCompletion::WordCompletion(std::function<std::vector<Source>()> sources)
    : sources_(std::move(sources)),
      provider_(gtkx::ObjectPtr<GtkSourceCompletionProvider>::adopt(
          GTK_SOURCE_COMPLETION_PROVIDER(g_object_new(vermilion_words_get_type(), nullptr)))) {
    VERMILION_WORDS(provider_.get())->owner = this;
}

WordCompletion::~WordCompletion() {
    scope_.reset();
    answer({});
    VERMILION_WORDS(provider_.get())->owner = nullptr; // a view may outlive this object
}

void WordCompletion::answer(std::vector<std::string> words) {
    const auto done = std::exchange(waiting_, nullptr);
    if (done) {
        done(std::move(words));
    }
}

void WordCompletion::add_to(GtkSourceView* view) {
    constexpr const char* kHasIt = "vermilion-word-completion";
    if (g_object_get_data(G_OBJECT(view), kHasIt) != nullptr) {
        return;
    }
    g_object_set_data(G_OBJECT(view), kHasIt, this);
    GtkSourceCompletion* list = gtk_source_view_get_completion(view); // borrowed
    gtk_source_completion_add_provider(list, provider_.get());
}

std::string WordCompletion::begun_word(GtkTextBuffer* buffer, GtkTextIter* start,
                                       GtkTextIter* cursor) {
    gtk_text_buffer_get_iter_at_mark(buffer, cursor, gtk_text_buffer_get_insert(buffer));
    *start = *cursor;
    GtkTextIter before = *cursor;
    for (int length = 0; length < kLongestWordOffered && gtk_text_iter_backward_char(&before) &&
                         is_word_part(gtk_text_iter_get_char(&before));
         ++length) {
        *start = before;
    }
    return gtkx::take_string(gtk_text_buffer_get_text(buffer, start, cursor, TRUE));
}

std::vector<std::string> WordCompletion::narrowed(const std::string& begun) const {
    std::vector<const WordsOfText*> lists;
    for (const auto& [id, known] : known_) {
        lists.push_back(known.words.get());
    }
    return words_beginning(lists, begun, kMostOffered);
}

// Only the documents that have changed since are looked through again.
void WordCompletion::find(const std::string& begun,
                          std::function<void(std::vector<std::string>)> done) {
    struct Work {
        std::vector<std::pair<Source, std::string>> texts;
        std::vector<std::shared_ptr<const WordsOfText>> lists;
    };
    auto work = std::make_shared<Work>();
    std::map<std::uint64_t, Known> still;
    for (const Source& source : sources_()) {
        if (gtk_text_buffer_get_char_count(source.buffer) > kLargest) {
            continue;
        }
        const auto known = known_.find(source.id);
        if (known != known_.end() && known->second.edits == source.edits) {
            still.insert(*known);
            continue;
        }
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_bounds(source.buffer, &start, &end);
        work->texts.emplace_back(
            source, gtkx::take_string(gtk_text_buffer_get_text(source.buffer, &start, &end, TRUE)));
    }
    known_ = std::move(still);
    scope_.reset();
    answer({}); // an earlier call that waits: its word has changed since
    waiting_ = std::move(done);
    scope_ = std::make_unique<BackgroundScope>();
    scope_->run<bool>(
        [work](const CancelCheck& cancelled) {
            for (const auto& [source, text] : work->texts) {
                work->lists.push_back(
                    std::make_shared<const WordsOfText>(words_of(text, cancelled)));
            }
            return true;
        },
        [this, work, begun](bool) {
            for (std::size_t i = 0; i < work->lists.size(); ++i) {
                const Source& source = work->texts[i].first;
                known_[source.id] = Known{source.edits, work->lists[i]};
            }
            answer(narrowed(begun));
        },
        BackgroundPriority::Normal);
}

} // namespace vermilion::ui
