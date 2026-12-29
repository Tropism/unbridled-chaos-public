// The notes: the reader of their small Markdown (kit/Notes.h), and the pages themselves.
#include "doctest.h"

#include "NotesLibrary.h"

#include "core/Paths.h"
#include "kit/Module.h"
#include "kit/Notes.h"

#include <set>
#include <string>
#include <vector>

namespace {

uc::NotePage parsed(const std::string& text) {
    uc::NotePage page;
    std::string error;
    const bool ok = uc::parseNote(text, page, error);
    CAPTURE(error);
    REQUIRE(ok);
    return page;
}

std::string refusal(const std::string& text) {
    uc::NotePage page;
    std::string error;
    CHECK(!uc::parseNote(text, page, error));
    return error;
}

int words(const std::string& text) {
    int count = 0;
    bool inWord = false;
    for (const char c : text) {
        if (c == ' ') {
            inWord = false;
        } else if (!inWord) {
            inWord = true;
            ++count;
        }
    }
    return count;
}

}  // namespace

TEST_CASE("notes: a page's title, brief note and blocks") {
    const uc::NotePage page = parsed(
        "# The title\r\n"
        "\r\n"
        "The brief note,\r\n"
        "on two lines.\r\n"
        "\r\n"
        "## A heading\r\n"
        "\r\n"
        "A paragraph.\r\n"
        "\r\n"
        "    z -> z*z + c\r\n"
        "\r\n"
        "- One\r\n"
        "- Two,\r\n"
        "  carried on\r\n"
        "\r\n"
        "Last.\r\n");
    CHECK(page.title == "The title");
    CHECK(uc::noteWords(page.brief) == "The brief note, on two lines.");
    REQUIRE(page.blocks.size() == 6);
    CHECK(page.blocks[0].kind == uc::NoteBlockKind::Heading);
    CHECK(uc::noteWords(page.blocks[0].spans) == "A heading");
    CHECK(page.blocks[1].kind == uc::NoteBlockKind::Paragraph);
    // A formula is kept as written: its stars are not marks.
    CHECK(page.blocks[2].kind == uc::NoteBlockKind::Formula);
    CHECK(uc::noteWords(page.blocks[2].spans) == "z -> z*z + c");
    CHECK(page.blocks[3].kind == uc::NoteBlockKind::Item);
    CHECK(uc::noteWords(page.blocks[3].spans) == "One");
    CHECK(page.blocks[4].kind == uc::NoteBlockKind::Item);
    CHECK(uc::noteWords(page.blocks[4].spans) == "Two, carried on");
    CHECK(page.blocks[5].kind == uc::NoteBlockKind::Paragraph);
    CHECK(uc::noteWords(page.blocks[5].spans) == "Last.");
}

TEST_CASE("notes: strong and emphasised words, and links") {
    const uc::NotePage page = parsed(
        "# T\n\nPlain **strong** and *leaning*, a [link to a page](page:chaos), "
        "[the web](https://example.org/a_b), [Show me: there](show:mandelbrot/01-x) "
        "and the keys [ and ] as they are.\n");
    REQUIRE(page.brief.size() == 11);
    CHECK(page.brief[0].text == "Plain ");
    CHECK(page.brief[1].text == "strong");
    CHECK(page.brief[1].style == uc::NoteStyle::Strong);
    CHECK(page.brief[3].text == "leaning");
    CHECK(page.brief[3].style == uc::NoteStyle::Emphasis);
    CHECK(page.brief[5].text == "link to a page");
    CHECK(page.brief[5].link == "page:chaos");
    CHECK(page.brief[7].link == "https://example.org/a_b");
    CHECK(page.brief[9].link == "show:mandelbrot/01-x");
    CHECK(page.brief[10].text == " and the keys [ and ] as they are.");
    CHECK(uc::noteLinks(page) == std::vector<std::string>{"page:chaos", "https://example.org/a_b", "show:mandelbrot/01-x"});

    std::string rest;
    CHECK(uc::noteLinkKind("page:chaos", rest) == uc::NoteLinkKind::Page);
    CHECK(rest == "chaos");
    CHECK(uc::noteLinkKind("show:density", rest) == uc::NoteLinkKind::Show);
    CHECK(rest == "density");
    CHECK(uc::noteLinkKind("https://example.org/", rest) == uc::NoteLinkKind::Web);
    CHECK(rest == "https://example.org/");
    // Nothing but https goes to the browser.
    CHECK(uc::noteLinkKind("http://example.org/", rest) == uc::NoteLinkKind::Unknown);
    CHECK(uc::noteLinkKind("file:///C:/Windows", rest) == uc::NoteLinkKind::Unknown);
    CHECK(uc::noteLinkKind("https://exa mple.org/", rest) == uc::NoteLinkKind::Unknown);
    CHECK(uc::noteLinkKind("calc.exe", rest) == uc::NoteLinkKind::Unknown);
    // Nor anything a second argument, or a different address, could be made of.
    CHECK(uc::noteLinkKind("https://example.org/a\"b", rest) == uc::NoteLinkKind::Unknown);
    CHECK(uc::noteLinkKind("https://example.org/a\\b", rest) == uc::NoteLinkKind::Unknown);
    CHECK(uc::noteLinkKind("https://example.org/Foo_(bar", rest) == uc::NoteLinkKind::Unknown);
    CHECK(uc::noteLinkKind("https://example.org/a\x01"
                           "b",
                           rest) == uc::NoteLinkKind::Unknown);
    CHECK(uc::noteLinkKind("https://example.org/Foo_%28bar%29?a=1&b=2#c", rest) == uc::NoteLinkKind::Web);
    CHECK(uc::noteLinkKind("https://", rest) == uc::NoteLinkKind::Unknown);
}

TEST_CASE("notes: what is not a page is refused, with the line") {
    CHECK(refusal("").find("title") != std::string::npos);
    CHECK(refusal("No title\n\nWords.\n").find("line 1") != std::string::npos);
    CHECK(refusal("# T\n").find("brief") != std::string::npos);
    CHECK(refusal("# T\n\n## Heading first\n\nWords.\n").find("line 3") != std::string::npos);
    CHECK(refusal("# T\n\n- An item first\n").find("brief") != std::string::npos);
    CHECK(refusal("# T\n\nWords with a **mark left open.\n").find("left open") != std::string::npos);
    CHECK(refusal("# T\n\nBrief.\n\nA [link](http://example.org) that is not https.\n").find("line 5") != std::string::npos);
    CHECK(refusal("# T\n\nBrief.\n\nA [link](page:) to nowhere.\n").find("line 5") != std::string::npos);
    CHECK(refusal("# T\n\nBrief.\n\nA [link](page:x that is not closed.\n").find("not closed") != std::string::npos);
    CHECK(refusal("# T\n\nBrief.\n\n# Another title\n").find("one title") != std::string::npos);
    // What was meant as a link and is not one is refused, not shown as words.
    CHECK(refusal("# T\n\nA [page (with brackets)](https://example.org/Foo_(bar)) here.\n").find("%28") != std::string::npos);
    CHECK(refusal("# T\n\nA [link [inside] another](page:x) here.\n").find("not a link") != std::string::npos);
    CHECK(refusal("# T\n\nA [link [inside another](page:x) here.\n").find("cannot hold") != std::string::npos);
    CHECK(refusal("# T\n\nA [link] (page:x) with a space.\n").find("not a link") != std::string::npos);
    CHECK(refusal("# T\n\nA [link with *marks*](page:x) here.\n").find("cannot hold") != std::string::npos);
    CHECK(refusal("# T\n\nA [](page:x) with no words.\n").find("needs words") != std::string::npos);
    CHECK(refusal("# T\n\nA lone * star.\n").find("left open") != std::string::npos);
    CHECK(refusal("# T\n\nBrief.\n\n- One\n  - Two, set in\n").find("line 6") != std::string::npos);
    CHECK(refusal("# T\n\nBrief.\n\n### Too deep\n").find("line 5") != std::string::npos);
}

TEST_CASE("notes: files as editors leave them") {
    // A mark at the start of the file, Windows line ends, no line end at the very end, a tab for a formula.
    const uc::NotePage page = parsed("\xEF\xBB\xBF# T\r\n\r\nBrief.\r\n\r\n\tz -> z*z   + c");
    CHECK(page.title == "T");
    CHECK(uc::noteWords(page.brief) == "Brief.");
    REQUIRE(page.blocks.size() == 1);
    CHECK(page.blocks[0].kind == uc::NoteBlockKind::Formula);
    CHECK(uc::noteWords(page.blocks[0].spans) == "z -> z*z   + c");  // its spaces kept
    // A formula straight after the title is not a brief note.
    CHECK(refusal("# T\n\n    z -> z*z + c\n").find("brief") != std::string::npos);
    CHECK(refusal("# T\n\nBrief.\n\n### Too deep\n").find("line 5") != std::string::npos);
}

TEST_CASE("notes: the pages are all readable, and every link in them goes somewhere") {
    NotesLibrary notes;
    notes.load(uc::shaderRoot());
    for (const std::string& problem : notes.problems()) FAIL_CHECK(problem);
    const std::vector<const uc::NotePage*> pages = notes.pages();
    CHECK(pages.size() >= 24);
    REQUIRE(notes.find("contents") != nullptr);

    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);

    std::set<std::string> fromContents;
    for (const std::string& link : uc::noteLinks(*notes.find("contents"))) {
        std::string rest;
        if (uc::noteLinkKind(link, rest) == uc::NoteLinkKind::Page) fromContents.insert(rest);
    }
    for (const uc::NotePage* page : pages) {
        CAPTURE(page->id);
        // The brief note is brief: it is shown on a small card beside the picture.
        CHECK(words(uc::noteWords(page->brief)) <= 60);
        CHECK(words(uc::noteWords(page->brief)) >= 8);
        int web = 0;
        for (const std::string& link : uc::noteLinks(*page)) {
            CAPTURE(link);
            std::string rest;
            switch (uc::noteLinkKind(link, rest)) {
            case uc::NoteLinkKind::Web:
                ++web;
                // The places the pages send a reader to. Another needs thinking about first. (mathr.co.uk
                // is Claude Heiland-Allen's, who writes deep-zoom programs: the deep zoom page's source.
                // The next three are the magnets pages' sources: the paper about that very pendulum, a
                // page that sets out its sums, and the original program's source, kept by one of its authors.
                // The last is Scott Draves's own fractal flame program, where the flames' sums come from.)
                CHECK((rest.rfind("https://en.wikipedia.org/wiki/", 0) == 0 || rest.rfind("https://paulbourke.net/", 0) == 0 ||
                       rest.rfind("https://mathr.co.uk/", 0) == 0 || rest.rfind("https://arxiv.org/abs/", 0) == 0 ||
                       rest.rfind("https://beltoforion.de/", 0) == 0 || rest.rfind("https://github.com/rudyrucker/chaos", 0) == 0 ||
                       rest.rfind("https://github.com/scottdraves/flam3", 0) == 0));
                break;
            case uc::NoteLinkKind::Page:
                CHECK(notes.find(rest) != nullptr);
                break;
            case uc::NoteLinkKind::Show: {
                uc::Scene scene;
                bool asItOpens = false;
                std::string error;
                const bool found = notes.sceneFor(rest, scene, asItOpens, error);
                CAPTURE(error);
                CHECK(found);
                CHECK(registry.find(scene.module) != nullptr);
                break;
            }
            default:
                FAIL_CHECK("a link of no known kind");
            }
        }
        if (page->id != "contents") {
            // Every page ends with somewhere to read more, and can be reached from the contents.
            CHECK(web >= 1);
            REQUIRE(!page->blocks.empty());
            bool lastIsWeb = false;
            for (const uc::NoteSpan& span : page->blocks.back().spans) {
                std::string rest;
                if (!span.link.empty() && uc::noteLinkKind(span.link, rest) == uc::NoteLinkKind::Web) lastIsWeb = true;
            }
            CHECK(lastIsWeb);
            CHECK(fromContents.count(page->id) == 1);
        }
    }

    // A scene's name cannot be used to reach outside the modules' folders.
    uc::Scene scene;
    bool asItOpens = false;
    std::string error;
    CHECK(!notes.sceneFor("mandelbrot/../../../secrets", scene, asItOpens, error));
    CHECK(!notes.sceneFor("..", scene, asItOpens, error));
    CHECK(!notes.sceneFor("mandelbrot/no-such-place", scene, asItOpens, error));
    CHECK(notes.sceneFor("mandelbrot", scene, asItOpens, error));
    CHECK(asItOpens);
}

TEST_CASE("notes: every module has a page for each thing it can show") {
    NotesLibrary notes;
    notes.load(uc::shaderRoot());
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    REQUIRE(registry.modules().size() >= 3);
    std::set<std::string> named;
    for (const auto& module : registry.modules()) {
        CAPTURE(module->info().id);
        // The module's own page, by its id, and the page for each value of each of its choices.
        CHECK(notes.find(module->info().id) != nullptr);
        uc::Scene scene = module->defaultScene();
        CHECK(notes.find(module->note(scene)) != nullptr);
        for (const uc::ParamSpec& spec : module->params()) {
            if (spec.kind != uc::ParamSpec::Kind::Choice && spec.kind != uc::ParamSpec::Kind::Toggle) continue;
            const int values = spec.kind == uc::ParamSpec::Kind::Choice ? static_cast<int>(spec.choices.size()) : 2;
            for (int value = 0; value < values; ++value) {
                uc::Scene other = module->defaultScene();
                other.params[spec.id] = value;
                module->tidy(other);
                const std::string id = module->note(other);
                CAPTURE(spec.id);
                CAPTURE(value);
                CAPTURE(id);
                CHECK(notes.find(id) != nullptr);
                named.insert(id);
            }
        }
    }
    // Each formula, system and map is somebody's note.
    for (const char* id : {"mandelbrot", "julia", "multibrot", "burning-ship", "newton", "lorenz", "rossler", "aizawa", "thomas",
                           "halvorsen", "chen", "butterfly-effect", "clifford", "de-jong", "svensson", "fractal-dream"}) {
        CAPTURE(id);
        CHECK(named.count(id) == 1);
    }
}
