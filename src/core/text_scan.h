// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Reads a file's bytes once, block by block, and decides its format before the editor loads it.

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "core/file_hash.h"
#include "core/file_stamp.h"
#include "core/text_format.h"

namespace vermilion {

// Above this many characters on one line, opening a file asks first (measured by Adam at M2.2:
// 500,000 still felt fine; a setting at M2.5).
inline constexpr std::uint64_t kDefaultLongLineLimit = 350000;

// How heavy a text's heaviest line is, as the number of plain letters that would take as long: to
// be shown, and with Word Wrap (core/line_weight.h). 0 when no line is long enough to matter.
struct LineWeight {
    std::uint64_t shown = 0;
    std::uint64_t wrapped = 0;
};

struct ScanResult {
    TextFormat format; // encoding, byte-order mark and the majority line ending
    LineEndingCounts endings;
    bool mixed_line_endings = false;
    // Characters on the longest line, without its line ending and without the byte-order mark:
    // code points for UTF-8, bytes for Windows-1252 and Latin-1, 16-bit units for UTF-16.
    std::uint64_t longest_line = 0;
    LineWeight weight; // only from a scan of a file (FileProbe), as `bytes`
    // A NUL character, or a UTF-16 file with an odd number of bytes: the file looks binary.
    bool binary = false;
    std::uint64_t size = 0; // bytes fed, byte-order mark included
    // The hash (file_hash.h) of every byte fed, byte-order mark included: the file's content hash,
    // from the same pass that decided the format. It does not depend on where the blocks are split.
    std::uint64_t hash = 0;
    // Only from a scan of a file (FileProbe); TextScanner::finish() leaves both empty. Every byte
    // fed, shared so that copies of the result are cheap, and the file's modified time when it was
    // opened (RegularFile::mtime_us()): the editor shows exactly these bytes and takes their stamp
    // (file_stamp() below) as its baseline, so the file is not read a second time (F1).
    std::shared_ptr<const std::string> bytes;
    std::int64_t mtime_us = 0;
    std::int64_t changed_us = 0; // FileVersion::changed_us
    std::int64_t read_us = 0;    // when that was
    unsigned mode = 0;           // the file's type and permission bits then (st_mode)
    std::string target;          // where the name led (file_place() in core/file_place.h)
};

// The stamp of the bytes a scan read (core/file_stamp.h): the file's time at the open, the number
// of bytes and their hash (mtime_us, size and hash).
FileStamp file_stamp(const ScanResult& scan);

// Feed the whole file in blocks of any size (empty blocks are allowed), then call finish() once.
// The result does not depend on where the blocks are split. Line endings are LF, CR LF and a
// lone CR; a CR at the end of one block and an LF at the start of the next are one CR LF.
//
// Encoding: a byte-order mark decides (EF BB BF: UTF-8; FF FE: UTF-16 LE; FE FF: UTF-16 BE).
// Without one, the whole text is checked as UTF-8 (strict: no overlong forms, no surrogates,
// nothing above U+10FFFF, no sequence cut off at the end); if it is not valid UTF-8 it is
// Windows-1252, unless one of the five bytes Windows-1252 leaves undefined (0x81, 0x8D, 0x8F,
// 0x90, 0x9D) occurs, in which case it is Latin-1, which accepts every byte.
class TextScanner {
public:
    void feed(const char* data, std::size_t size);

    ScanResult finish();

private:
    enum class Mode { Detecting, Bytes, Utf16 };

    void feed_byte(unsigned char byte);
    void feed_unit(std::uint32_t unit);
    void check_utf8(unsigned char byte);
    void start_content();

    Mode mode_ = Mode::Detecting;
    unsigned char head_[3] = {0, 0, 0}; // first bytes, kept until the byte-order mark is decided
    std::size_t head_size_ = 0;
    bool big_endian_ = false;
    bool have_low_byte_ = false; // UTF-16: one byte of a unit waits for the next block
    unsigned char low_byte_ = 0;

    TextFormat format_;
    LineEndingCounts endings_;
    bool pending_cr_ = false;
    std::uint64_t line_units_ = 0;  // bytes or UTF-16 units on the current line
    std::uint64_t line_points_ = 0; // UTF-8 code points on the current line
    std::uint64_t longest_units_ = 0;
    std::uint64_t longest_points_ = 0;
    bool binary_ = false;
    std::uint64_t size_ = 0;
    StreamHasher hasher_; // every byte fed, for ScanResult::hash

    bool utf8_valid_ = true;
    int utf8_needed_ = 0;             // continuation bytes still expected
    unsigned char utf8_lower_ = 0x80; // allowed range of the next continuation byte
    unsigned char utf8_upper_ = 0xBF;
    bool cp1252_undefined_ = false;
};

// Why opening a file asks first.
enum class OpenWarning { None, Binary, LongLine, HeavyLine, ManyLines };

// Binary wins over a long line, and that over many lines; a line longer than long_line_limit
// characters is a long line, one that weighs more than so many is a heavy one, and there are many
// lines when the text takes more memory than the large-file limit stands for (needs_much_memory).
// Without a limit in megabytes nobody asks for those.
OpenWarning open_warning(const ScanResult& result, std::uint64_t long_line_limit,
                         std::optional<std::uint64_t> large_file_mb = std::nullopt);

// The same for a reload. Without the user's choice of an encoding a NUL byte means a binary file;
// with one it is what that encoding makes of it (UTF-16 without a byte-order mark has many).
// `wrapped`: the document has Word Wrap on, so its lines weigh what they weigh then, too.
OpenWarning reload_warning(const ScanResult& result, std::uint64_t long_line_limit,
                           bool encoding_chosen,
                           std::optional<std::uint64_t> large_file_mb = std::nullopt,
                           bool wrapped = false);

// How many lines the scan found, and about how much memory the editor takes for its text, in bytes.
// GTK keeps some 170 bytes for each line, however short (measured: 5 million line breaks, 5 MB,
// take 900 MB; a log of 99 MB with lines of 70 letters takes 480 MB).
std::uint64_t line_count(const ScanResult& result);
std::uint64_t memory_needed(const ScanResult& result);

// Whether that is more than the limit of `limit_mb` megabytes stands for: five times as much, which
// is what a file of that size with lines of some fifty letters takes. False for a file over the
// limit itself, which has been asked about by its size.
bool needs_much_memory(const ScanResult& result, std::uint64_t limit_mb);

// True when a file of `size` bytes is larger than `limit_mb` megabytes of 1,048,576 bytes each
// (the large-file limit of the settings): opening it asks first. A limit too large to be counted
// in bytes (above UINT64_MAX / 1,048,576) is never exceeded.
bool over_large_file_limit(std::uint64_t size, std::uint64_t limit_mb);

} // namespace vermilion
