// The notes: short pages of plain text about what is on screen, written in a small part of Markdown.
//
//   # The page's title
//
//   The first paragraph is the brief note: the few lines shown beside the picture.
//
//   ## A heading
//
//   A paragraph, with **strong** and *emphasised* words and [links](page:another-page).
//
//       a formula, on a line of its own that starts with four spaces (or a tab): kept as written
//
//   - a list item
//   - another, with a link that moves the explorer: [Show me: the place](show:mandelbrot/01-seahorse-valley)
//
// A link's target is a web address ("https://..."), another page ("page:" and the page's id, which is
// its file's name without ".md") or a scene to show ("show:" and a module's id, or a module's id, a
// slash and the name of one of its places or of a scene in its notes folder).
//
// The reading is strict, so that a slip fails a test and does not reach the screen. Known limits: a
// star cannot be written as a star outside a formula; a web address holds no brackets (write %28 and
// %29); a link's words hold no marks; a list item is carried on with two spaces, not four.
#pragma once
#include <string>
#include <vector>

namespace uc {

enum class NoteStyle { Plain, Strong, Emphasis };

// A run of words in one style, perhaps a link.
struct NoteSpan {
    std::string text;
    NoteStyle style = NoteStyle::Plain;
    std::string link;  // the target, or empty
};

enum class NoteBlockKind { Paragraph, Heading, Item, Formula };

struct NoteBlock {
    NoteBlockKind kind = NoteBlockKind::Paragraph;
    std::vector<NoteSpan> spans;
};

struct NotePage {
    std::string id;
    std::string title;
    std::vector<NoteSpan> brief;    // the first paragraph
    std::vector<NoteBlock> blocks;  // everything after it
};

enum class NoteLinkKind { Web, Page, Show, Unknown };

// What kind of link a target is, and the part after its prefix (the whole address, for the web).
NoteLinkKind noteLinkKind(const std::string& target, std::string& rest);

// Reads a page. False, with the reason (and the line it is on) in `error`, if the text is not a page:
// no title, no brief note, a mark left open, a link to nowhere this program can go.
bool parseNote(const std::string& text, NotePage& page, std::string& error);

// The words of some spans, without their styles.
std::string noteWords(const std::vector<NoteSpan>& spans);

// Every link target on the page, in order, the brief note's included.
std::vector<std::string> noteLinks(const NotePage& page);

}  // namespace uc
