#include "kit/Notes.h"

#include <cstring>

namespace uc {

namespace {

bool startsWith(const std::string& text, const char* prefix) {
    return text.rfind(prefix, 0) == 0;
}

std::string trimmed(const std::string& text) {
    size_t from = 0, to = text.size();
    while (from < to && (text[from] == ' ' || text[from] == '\t')) ++from;
    while (to > from && (text[to - 1] == ' ' || text[to - 1] == '\t')) --to;
    return text.substr(from, to - from);
}

// Adds words to the spans, joining them to the last span if it is of the same kind.
void add(std::vector<NoteSpan>& spans, const std::string& text, NoteStyle style, const std::string& link) {
    if (text.empty()) return;
    if (!spans.empty() && spans.back().style == style && spans.back().link == link) {
        spans.back().text += text;
        return;
    }
    NoteSpan span;
    span.text = text;
    span.style = style;
    span.link = link;
    spans.push_back(span);
}

// A paragraph's text as spans. `*` and `**` switch emphasis and strength on and off; `[words](target)`
// is a link. A `[` that does not begin a link is an ordinary character.
bool inlineSpans(const std::string& text, std::vector<NoteSpan>& spans, std::string& error) {
    bool strong = false, emphasis = false;
    std::string run;
    auto style = [&] { return strong ? NoteStyle::Strong : emphasis ? NoteStyle::Emphasis : NoteStyle::Plain; };
    auto flush = [&] {
        add(spans, run, style(), {});
        run.clear();
    };
    for (size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (c == '*') {
            flush();
            if (i + 1 < text.size() && text[i + 1] == '*') {
                strong = !strong;
                i += 2;
            } else {
                emphasis = !emphasis;
                i += 1;
            }
            continue;
        }
        if (c == '[') {
            const size_t close = text.find(']', i + 1);
            if (close != std::string::npos && close + 1 < text.size() && text[close + 1] == '(') {
                const size_t end = text.find(')', close + 2);
                if (end == std::string::npos) {
                    error = "a link's address is not closed with \")\"";
                    return false;
                }
                const std::string words = text.substr(i + 1, close - i - 1), target = trimmed(text.substr(close + 2, end - close - 2));
                std::string rest;
                if (words.empty() || noteLinkKind(target, rest) == NoteLinkKind::Unknown || rest.empty()) {
                    error = "a link to \"" + target +
                            "\": the address must begin https://, page: or show:, and the link needs words "
                            "(brackets in a web address are written %28 and %29)";
                    return false;
                }
                if (words.find_first_of("[*") != std::string::npos) {
                    error = "a link's words cannot hold \"[\" or \"*\"";
                    return false;
                }
                flush();
                add(spans, words, style(), target);
                i = end + 1;
                continue;
            }
        }
        if (c == ']') {
            // What was meant as a link and is not one must not pass as ordinary words.
            size_t after = i + 1;
            while (after < text.size() && text[after] == ' ') ++after;
            if (after < text.size() && text[after] == '(') {
                error = "a \"]\" followed by \"(\" that is not a link";
                return false;
            }
        }
        run += c;
        ++i;
    }
    flush();
    if (strong || emphasis) {
        error = "a * or ** is left open";
        return false;
    }
    return true;
}

}  // namespace

NoteLinkKind noteLinkKind(const std::string& target, std::string& rest) {
    if (startsWith(target, "https://")) {
        // An address is handed to Windows to open, so it is held to plain printing characters: no
        // spaces, quotes, brackets or backslashes, nothing a second argument could be made of.
        rest = target;
        bool plain = target.size() > 8;
        for (const char c : target) {
            const unsigned char u = static_cast<unsigned char>(c);
            if (u <= 0x20 || u >= 0x7F || std::strchr("\"<>()\\^|`", c)) plain = false;
        }
        return plain ? NoteLinkKind::Web : NoteLinkKind::Unknown;
    }
    if (startsWith(target, "page:")) {
        rest = target.substr(5);
        return NoteLinkKind::Page;
    }
    if (startsWith(target, "show:")) {
        rest = target.substr(5);
        return NoteLinkKind::Show;
    }
    rest.clear();
    return NoteLinkKind::Unknown;
}

bool parseNote(const std::string& text, NotePage& page, std::string& error) {
    page.title.clear();
    page.brief.clear();
    page.blocks.clear();

    // The lines, without their ends (and without the mark some editors put at the start of a file).
    std::vector<std::string> lines;
    {
        std::string line;
        size_t from = startsWith(text, "\xEF\xBB\xBF") ? 3 : 0;
        for (size_t i = from; i <= text.size(); ++i) {
            if (i == text.size() || text[i] == '\n') {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                lines.push_back(line);
                line.clear();
            } else {
                line += text[i];
            }
        }
    }

    bool haveBrief = false;
    std::string gathered;  // the paragraph or list item being put together, from one line or several
    NoteBlockKind gatheredKind = NoteBlockKind::Paragraph;
    int gatheredLine = 0;
    auto fail = [&](int line, const std::string& why) {
        error = "line " + std::to_string(line) + ": " + why;
        return false;
    };
    auto finish = [&]() {
        if (gathered.empty()) return true;
        std::vector<NoteSpan> spans;
        std::string why;
        if (!inlineSpans(gathered, spans, why)) return fail(gatheredLine, why);
        gathered.clear();
        if (!haveBrief) {
            if (gatheredKind != NoteBlockKind::Paragraph) return fail(gatheredLine, "the page must begin with a paragraph: its brief note");
            page.brief = spans;
            haveBrief = true;
            return true;
        }
        NoteBlock block;
        block.kind = gatheredKind;
        block.spans = spans;
        page.blocks.push_back(block);
        return true;
    };

    for (size_t index = 0; index < lines.size(); ++index) {
        const std::string& line = lines[index];
        const int number = static_cast<int>(index) + 1;
        const std::string words = trimmed(line);
        if (words.empty()) {
            if (!finish()) return false;
            continue;
        }
        if (page.title.empty()) {
            if (!startsWith(line, "# ") || trimmed(line.substr(2)).empty())
                return fail(number, "the page must begin with its title: \"# Title\"");
            page.title = trimmed(line.substr(2));
            continue;
        }
        if (startsWith(line, "# ")) return fail(number, "a page has one title");
        if (startsWith(line, "## ")) {
            if (!finish()) return false;
            if (!haveBrief) return fail(number, "the page must begin with a paragraph: its brief note");
            NoteBlock block;
            block.kind = NoteBlockKind::Heading;
            add(block.spans, trimmed(line.substr(3)), NoteStyle::Plain, {});
            if (block.spans.empty()) return fail(number, "a heading with no words");
            page.blocks.push_back(block);
            continue;
        }
        if (startsWith(line, "    ") || line[0] == '\t') {
            // A formula: kept as it is written, marks and all.
            if (!finish()) return false;
            if (!haveBrief) return fail(number, "the page must begin with a paragraph: its brief note");
            NoteBlock block;
            block.kind = NoteBlockKind::Formula;
            add(block.spans, words, NoteStyle::Plain, {});
            page.blocks.push_back(block);
            continue;
        }
        if (startsWith(line, "- ")) {
            if (!finish()) return false;
            gathered = trimmed(line.substr(2));
            gatheredKind = NoteBlockKind::Item;
            gatheredLine = number;
            if (gathered.empty()) return fail(number, "a list item with no words");
            continue;
        }
        if (line[0] == '#') return fail(number, "headings are \"# \" for the title and \"## \" for the rest");
        if (startsWith(words, "- ")) return fail(number, "a list item's dash must be the first thing on its line");
        // One more line of the paragraph or list item under way, or the first of a new paragraph.
        if (gathered.empty()) {
            gathered = words;
            gatheredKind = NoteBlockKind::Paragraph;
            gatheredLine = number;
        } else {
            gathered += " " + words;
        }
    }
    if (!finish()) return false;
    if (page.title.empty()) return fail(1, "the page must begin with its title: \"# Title\"");
    if (!haveBrief) return fail(static_cast<int>(lines.size()), "the page has no brief note: a paragraph after the title");
    return true;
}

std::string noteWords(const std::vector<NoteSpan>& spans) {
    std::string words;
    for (const NoteSpan& span : spans) words += span.text;
    return words;
}

std::vector<std::string> noteLinks(const NotePage& page) {
    std::vector<std::string> links;
    for (const NoteSpan& span : page.brief)
        if (!span.link.empty()) links.push_back(span.link);
    for (const NoteBlock& block : page.blocks)
        for (const NoteSpan& span : block.spans)
            if (!span.link.empty()) links.push_back(span.link);
    return links;
}

}  // namespace uc
