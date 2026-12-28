// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A balanced tree (AVL) of pieces of text; an edit makes the nodes from its place to the root anew.

#include "text/text_state.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace vermilion {

namespace {

// The most bytes of a piece. Larger ones make each step of Undo hold more, smaller ones the tree.
constexpr std::size_t kMost = 1024;
// A piece with fewer is put to its neighbour where that is easy.
constexpr std::size_t kFew = kMost / 4;
// What a text that comes whole is cut into: there is room to type in each.
constexpr std::size_t kCut = kMost * 3 / 4;

bool begins_character(char c) {
    return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
}

int characters_in(std::string_view text) {
    return static_cast<int>(std::count_if(text.begin(), text.end(), begins_character));
}

int breaks_in(std::string_view text) {
    return static_cast<int>(std::count(text.begin(), text.end(), '\n'));
}

// The byte where the character `at` begins; the end for the number of them all.
std::size_t byte_of(std::string_view text, int at) {
    std::size_t byte = 0;
    for (; at > 0; --at) {
        do {
            ++byte;
        } while (byte < text.size() && !begins_character(text[byte]));
    }
    return byte;
}

} // namespace

// A leaf has text and no children; any other node has both children and no text.
struct TextState::Node {
    Link left;
    Link right;
    std::string text;
    std::size_t bytes = 0;
    int characters = 0;
    int breaks = 0;
    int height = 0; // of a leaf: 0

    std::size_t byte(int at) const {
        return bytes == static_cast<std::size_t>(characters) ? static_cast<std::size_t>(at)
                                                             : byte_of(text, at);
    }
};

struct TextState::Tree {
    static int height(const Link& node) { return node != nullptr ? node->height : -1; }

    static Link leaf(std::string text) {
        if (text.empty()) {
            return nullptr;
        }
        auto node = std::make_shared<Node>();
        node->bytes = text.size();
        node->characters = characters_in(text);
        node->breaks = breaks_in(text);
        node->text = std::move(text);
        return node;
    }

    static Link over(Link left, Link right) {
        auto node = std::make_shared<Node>();
        node->bytes = left->bytes + right->bytes;
        node->characters = left->characters + right->characters;
        node->breaks = left->breaks + right->breaks;
        node->height = std::max(left->height, right->height) + 1;
        node->left = std::move(left);
        node->right = std::move(right);
        return node;
    }

    // One of them may be higher by two.
    static Link balanced(const Link& left, const Link& right) {
        if (height(left) > height(right) + 1) {
            if (height(left->left) >= height(left->right)) {
                return over(left->left, over(left->right, right));
            }
            return over(over(left->left, left->right->left), over(left->right->right, right));
        }
        if (height(right) > height(left) + 1) {
            if (height(right->right) >= height(right->left)) {
                return over(over(left, right->left), right->right);
            }
            return over(over(left, right->left->left), over(right->left->right, right->right));
        }
        return over(left, right);
    }

    // Two trees of any height, one behind the other.
    static Link joined(const Link& left, const Link& right) {
        if (left == nullptr || right == nullptr) {
            return left == nullptr ? right : left;
        }
        if (left->height == 0 && right->height == 0 && left->bytes + right->bytes <= kMost) {
            return leaf(left->text + right->text);
        }
        const bool into_left = height(left) > height(right) + 1 ||
                               (left->height > 0 && right->height == 0 && right->bytes < kFew);
        if (into_left) {
            return balanced(left->left, joined(left->right, right));
        }
        const bool into_right = height(right) > height(left) + 1 ||
                                (right->height > 0 && left->height == 0 && left->bytes < kFew);
        if (into_right) {
            return balanced(joined(left, right->left), right->right);
        }
        return over(left, right);
    }

    static std::pair<Link, Link> parted(const Link& node, int at) {
        if (node == nullptr || at <= 0) {
            return {nullptr, node};
        }
        if (at >= node->characters) {
            return {node, nullptr};
        }
        if (node->height == 0) {
            const std::size_t byte = node->byte(at);
            return {leaf(node->text.substr(0, byte)), leaf(node->text.substr(byte))};
        }
        const int left = node->left->characters;
        if (at < left) {
            auto [before, behind] = parted(node->left, at);
            return {std::move(before), joined(behind, node->right)};
        }
        if (at > left) {
            auto [before, behind] = parted(node->right, at - left);
            return {joined(node->left, before), std::move(behind)};
        }
        return {node->left, node->right};
    }

    // Any text, however long, cut between characters into pieces of about the same length.
    static Link built(std::string_view text) {
        if (text.size() <= kMost) {
            return leaf(std::string(text));
        }
        // Whole pieces go to the left, so that all but few are as long as they are meant to be.
        std::size_t left = kCut;
        while (left * 2 < text.size()) {
            left *= 2;
        }
        if (text.size() - left < left / 2) {
            left /= 2;
        }
        while (!begins_character(text[left])) {
            --left;
        }
        return joined(built(text.substr(0, left)), built(text.substr(left)));
    }

    // An edit inside one piece, which most are: null when it is not, or leaves a piece that is too
    // long or too short.
    static Link edited(const Link& node, int from, int to, std::string_view with) {
        if (node->height > 0) {
            const int left = node->left->characters;
            if (to <= left) {
                Link part = edited(node->left, from, to, with);
                return part != nullptr ? over(std::move(part), node->right) : nullptr;
            }
            if (from < left) {
                return nullptr;
            }
            Link part = edited(node->right, from - left, to - left, with);
            return part != nullptr ? over(node->left, std::move(part)) : nullptr;
        }
        const std::size_t begin = node->byte(from);
        const std::size_t end = node->byte(to);
        const std::size_t size = node->bytes - (end - begin) + with.size();
        if (size > kMost || size < kFew) {
            return nullptr;
        }
        std::string text;
        text.reserve(size);
        text.append(node->text, 0, begin).append(with).append(node->text, end);
        return leaf(std::move(text));
    }

    static bool read(const Node& node, int from, int to,
                     const std::function<bool(std::string_view)>& take) {
        if (node.height == 0) {
            const std::size_t begin = from <= 0 ? 0 : node.byte(from);
            const std::size_t end = to >= node.characters ? node.bytes : node.byte(to);
            return take(std::string_view(node.text).substr(begin, end - begin));
        }
        const int left = node.left->characters;
        return (from >= left || read(*node.left, from, to, take)) &&
               (to <= left || read(*node.right, from - left, to - left, take));
    }

    static bool sound(const Node& node) {
        if (node.height == 0) {
            return !node.text.empty() && node.bytes <= kMost && node.bytes == node.text.size() &&
                   begins_character(node.text[0]) && node.characters == characters_in(node.text) &&
                   node.breaks == breaks_in(node.text) && !node.left && !node.right;
        }
        const Node& left = *node.left;
        const Node& right = *node.right;
        return std::abs(left.height - right.height) <= 1 &&
               node.height == std::max(left.height, right.height) + 1 &&
               node.bytes == left.bytes + right.bytes &&
               node.characters == left.characters + right.characters &&
               node.breaks == left.breaks + right.breaks && node.text.empty() && sound(left) &&
               sound(right);
    }
};

TextState::TextState(std::string_view text) : root_(Tree::built(text)) {}

int TextState::characters() const {
    return root_ != nullptr ? root_->characters : 0;
}

std::size_t TextState::bytes() const {
    return root_ != nullptr ? root_->bytes : 0;
}

int TextState::lines() const {
    return (root_ != nullptr ? root_->breaks : 0) + 1;
}

void TextState::read(int from, int to, const std::function<bool(std::string_view)>& take) const {
    from = std::max(from, 0);
    to = std::min(to, characters());
    if (from < to) {
        Tree::read(*root_, from, to, take);
    }
}

std::string TextState::all() const {
    std::string text;
    text.reserve(bytes());
    read(0, characters(), [&text](std::string_view part) {
        text.append(part);
        return true;
    });
    return text;
}

std::string TextState::piece(int from, int to) const {
    std::string text;
    read(from, to, [&text](std::string_view part) {
        text.append(part);
        return true;
    });
    return text;
}

int TextState::line_of(int at) const {
    int line = 0;
    at = std::max(at, 0);
    const Node* node = root_.get();
    if (node == nullptr || at >= node->characters) {
        return node != nullptr ? node->breaks : 0;
    }
    while (node->height > 0) {
        const Node& left = *node->left;
        if (at < left.characters) {
            node = &left;
        } else {
            at -= left.characters;
            line += left.breaks;
            node = node->right.get();
        }
    }
    return line + breaks_in(std::string_view(node->text).substr(0, node->byte(at)));
}

int TextState::line_start(int line) const {
    if (line <= 0) {
        return 0;
    }
    const Node* node = root_.get();
    if (node == nullptr || line > node->breaks) {
        return characters();
    }
    int before = 0;
    while (node->height > 0) { // behind the break number `line`, counted from 1
        const Node& left = *node->left;
        if (line <= left.breaks) {
            node = &left;
        } else {
            line -= left.breaks;
            before += left.characters;
            node = node->right.get();
        }
    }
    const char* at = node->text.data();
    const char* const end = at + node->text.size();
    for (; line > 0; --line) {
        at =
            static_cast<const char*>(std::memchr(at, '\n', static_cast<std::size_t>(end - at))) + 1;
    }
    const std::string_view part(node->text.data(),
                                static_cast<std::size_t>(at - node->text.data()));
    return before + characters_in(part);
}

bool TextState::starts_line(int at) const {
    at = std::min(at, characters());
    if (at <= 0) {
        return true;
    }
    bool starts = false;
    read(at - 1, at, [&starts](std::string_view part) {
        starts = part == "\n";
        return true;
    });
    return starts;
}

TextState TextState::replaced(int from, int to, std::string_view with) const {
    from = std::clamp(from, 0, characters());
    to = std::clamp(to, from, characters());
    if (from == to && with.empty()) {
        return *this;
    }
    if (root_ != nullptr) {
        if (Link root = Tree::edited(root_, from, to, with)) {
            return TextState(std::move(root));
        }
    }
    const auto [before, rest] = Tree::parted(root_, from);
    const auto [gone, behind] = Tree::parted(rest, to - from);
    return TextState(Tree::joined(Tree::joined(before, Tree::built(with)), behind));
}

bool TextState::sound() const {
    return root_ == nullptr || Tree::sound(*root_);
}

TextState TextState::remade(const TextState& text) const {
    const TextChange change = change_between(*this, text);
    if (change.added == text.characters()) {
        return text; // nothing is the same
    }
    return replaced(change.at, change.at + change.removed,
                    text.piece(change.at, change.at + change.added));
}

std::vector<const TextState::Node*> TextState::pieces() const {
    std::vector<const Node*> all;
    all.reserve(bytes() / kFew);
    std::vector<const Node*> way;
    for (const Node* node = root_.get(); node != nullptr;) {
        if (node->height > 0) {
            way.push_back(node->right.get());
            node = node->left.get();
            continue;
        }
        all.push_back(node);
        node = nullptr;
        if (!way.empty()) {
            node = way.back();
            way.pop_back();
        }
    }
    return all;
}

// A piece that both hold is not read: of two texts that came from one another that is nearly all.
TextChange change_between(const TextState& before, const TextState& after) {
    if (before.same_as(after)) {
        return {before.characters(), 0, 0};
    }
    const std::vector<const TextState::Node*> a = before.pieces();
    const std::vector<const TextState::Node*> b = after.pieces();
    std::size_t left = std::min(before.bytes(), after.bytes()); // what no end has yet
    int front = 0;
    std::size_t i = 0;
    std::size_t j = 0;
    std::size_t in_a = 0; // bytes of the piece that are done
    std::size_t in_b = 0;
    while (i < a.size() && j < b.size()) {
        std::size_t count = std::min(a[i]->bytes - in_a, b[j]->bytes - in_b);
        if (a[i] == b[j] && in_a == in_b) {
            front += in_a == 0 ? a[i]->characters
                               : characters_in(std::string_view(a[i]->text).substr(in_a));
        } else {
            const std::string_view one = std::string_view(a[i]->text).substr(in_a, count);
            const std::string_view other = std::string_view(b[j]->text).substr(in_b, count);
            std::size_t same = static_cast<std::size_t>(
                std::mismatch(one.begin(), one.end(), other.begin()).first - one.begin());
            if (same < count) {
                while (same > 0 && !begins_character(one[same])) {
                    --same; // both are in the middle of a character that begins alike
                }
                front += characters_in(one.substr(0, same));
                left -= same;
                break;
            }
            front += characters_in(one);
        }
        left -= count;
        in_a += count;
        in_b += count;
        if (in_a == a[i]->bytes) {
            ++i;
            in_a = 0;
        }
        if (in_b == b[j]->bytes) {
            ++j;
            in_b = 0;
        }
    }
    int back = 0;
    i = a.size();
    j = b.size();
    in_a = 0; // now from the end
    in_b = 0;
    while (left > 0) {
        const TextState::Node& piece = *a[i - 1];
        const TextState::Node& other_piece = *b[j - 1];
        const std::size_t count = std::min({piece.bytes - in_a, other_piece.bytes - in_b, left});
        if (&piece == &other_piece && in_a == 0 && in_b == 0 && count == piece.bytes) {
            back += piece.characters;
        } else {
            const std::string_view one =
                std::string_view(piece.text).substr(piece.bytes - in_a - count, count);
            const std::string_view other =
                std::string_view(other_piece.text).substr(other_piece.bytes - in_b - count, count);
            const std::size_t same = static_cast<std::size_t>(
                std::mismatch(one.rbegin(), one.rend(), other.rbegin()).first - one.rbegin());
            back += characters_in(one.substr(count - same)); // each counts where it begins
            if (same < count) {
                break;
            }
        }
        left -= count;
        in_a += count;
        in_b += count;
        if (in_a == piece.bytes) {
            --i;
            in_a = 0;
        }
        if (in_b == other_piece.bytes) {
            --j;
            in_b = 0;
        }
    }
    return {front, before.characters() - front - back, after.characters() - front - back};
}

bool same_text(const TextState& one, const TextState& other) {
    if (one.bytes() != other.bytes() || one.characters() != other.characters()) {
        return false;
    }
    const TextChange change = change_between(one, other);
    return change.removed == 0 && change.added == 0;
}

} // namespace vermilion
