// L-systems: a word of letters, and rules that swap each letter for a few more, used on every letter
// at once, again and again. Then a turtle reads the word as orders (forward, turn, remember this
// place, go back to it) and what it draws is the picture.
//
// Plain sums, tested on the processor (tests/test_lsystems.cpp). The module sends the lines to the
// graphics card.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace uc::modules::lsystems {

// No picture has more lines than this: a setting that would give more is not offered.
const double kMostLines = 1200000.0;
// ...and no word is longer than this (the letters that draw nothing count too).
const size_t kMostLetters = 24000000;
// Rewriting never goes on for more generations than this, whatever it is asked.
const int kMostGenerations = 24;

// A letter, and what one generation turns it into.
struct Rule {
    char letter;
    const char* becomes;
};

struct SystemInfo {
    const char* id;     // goes into the names of its settings in scene files: never changes
    const char* name;   // in the list
    const char* page;   // the notes page about it
    const char* start;  // the word before any rule has been used (the axiom)
    std::vector<Rule> rules;
    // Several rules for one letter are picked between by chance, each as likely as the others, anew
    // for every letter of every generation.
    bool byChance;
    const char* draws;  // the letters that mean "go forward one step, drawing a line"
    double angle;       // how far + and - turn, in degrees
    double heading;     // which way the turtle faces to begin with: degrees anticlockwise from "to the right"
    int generations;    // what a new scene has
    double taper;       // a line on a side branch is this much thinner than the one it grew from
};

// What the turtle makes of each letter:
//   a letter in `draws`   forward one step, drawing
//   f                     forward one step, drawing nothing
//   +  -                  turn left, turn right, by the angle
//   |                     turn right round
//   [  ]                  remember where it is and which way it faces; go back to the last place remembered
// Every other letter is there for the rules' sake, and the turtle passes over it.
inline const std::vector<SystemInfo>& systems() {
    static const std::vector<SystemInfo> all = {
        {"snowflake", "Koch snowflake", "koch-snowflake", "F--F--F", {{'F', "F+F--F+F"}}, false, "F", 60.0, 0.0, 4, 1.0},
        {"island", "Koch island", "koch-island", "F+F+F+F", {{'F', "F+F-F-FF+F+F-F"}}, false, "F", 90.0, 0.0, 3, 1.0},
        {"arrowhead", "Sierpinski arrowhead", "arrowhead-curve", "A", {{'A', "B-A-B"}, {'B', "A+B+A"}}, false, "AB", 60.0, 0.0, 7, 1.0},
        {"dragon", "Dragon curve", "dragon-by-turns", "F", {{'F', "F+G"}, {'G', "F-G"}}, false, "FG", 90.0, 0.0, 12, 1.0},
        {"levy", "L\xc3\xa9vy C curve", "levy-by-turns", "F", {{'F', "+F--F+"}}, false, "F", 45.0, 0.0, 12, 1.0},
        {"hilbert", "Hilbert curve", "hilbert-curve", "A", {{'A', "+BF-AFA-FB+"}, {'B', "-AF+BFB+FA-"}}, false, "F", 90.0, 0.0, 5, 1.0},
        {"gosper",
         "Gosper curve",
         "gosper-curve",
         "A",
         {{'A', "A-B--B+A++AA+B-"}, {'B', "+A-BB--B-A++A+B"}},
         false,
         "AB",
         60.0,
         0.0,
         4,
         1.0},
        {"plant", "Wild grass", "branching", "X", {{'X', "F+[[X]-X]-F[-FX]+X"}, {'F', "FF"}}, false, "F", 25.0, 65.0, 6, 0.82},
        {"bush", "Bush", "branching", "F", {{'F', "FF+[+F-F-F]-[-F+F+F]"}}, false, "F", 22.5, 90.0, 4, 0.82},
        {"sticks", "Sapling", "branching", "X", {{'X', "F[+X]F[-X]+X"}, {'F', "FF"}}, false, "F", 20.0, 90.0, 7, 0.82},
        {"shrub", "Fir", "branching", "F", {{'F', "F[+FF][-FF]F[-F][+F]F"}}, false, "F", 35.0, 90.0, 4, 0.82},
        {"weed", "Weed", "branching", "F", {{'F', "FF-[XY]+[XY]"}, {'X', "+FY"}, {'Y', "-FX"}}, false, "F", 22.5, 90.0, 6, 0.82},
        {"thicket", "Reed", "branching", "Y", {{'X', "X[-FFF][+FFF]FX"}, {'Y', "YFX[+Y][-Y]"}}, false, "F", 25.7, 90.0, 6, 0.82},
        {"chance",
         "Grown by chance",
         "chance-plants",
         "F",
         {{'F', "F[+F]F[-F]F"}, {'F', "F[+F]F"}, {'F', "F[-F]F"}},
         true,
         "F",
         25.7,
         90.0,
         6,
         0.82},
    };
    return all;
}

inline int systemCount() {
    return static_cast<int>(systems().size());
}
inline const SystemInfo& systemInfo(int index) {
    return systems()[static_cast<size_t>(index >= 0 && index < systemCount() ? index : 0)];
}

inline bool isDrawn(const SystemInfo& system, char letter) {
    for (const char* d = system.draws; *d; ++d)
        if (*d == letter) return true;
    return false;
}

// Whole numbers that look picked at random, and are the same every time for the same seed.
struct Dice {
    uint32_t state;
    explicit Dice(uint32_t seed) : state(seed * 2654435761u + 0x9e3779b9u) {}
    uint32_t next() {
        state += 0x9e3779b9u;
        uint32_t z = state;
        z = (z ^ (z >> 16)) * 0x85ebca6bu;
        z = (z ^ (z >> 13)) * 0xc2b2ae35u;
        return z ^ (z >> 16);
    }
};

// One generation: every letter that has a rule is swapped for what its rule says, all of them at
// once. A letter with no rule stays as it is.
inline std::string rewrittenOnce(const SystemInfo& system, const std::string& word, Dice& dice) {
    // The rules for each letter, looked up once.
    std::vector<const char*> choices[128];
    for (const Rule& rule : system.rules) choices[static_cast<unsigned char>(rule.letter) & 127].push_back(rule.becomes);
    std::string next;
    next.reserve(word.size() * 3);
    for (const char letter : word) {
        const std::vector<const char*>& rules = choices[static_cast<unsigned char>(letter) & 127];
        if (rules.empty())
            next += letter;
        else if (rules.size() == 1 || !system.byChance)
            next += rules.front();
        else
            next += rules[dice.next() % rules.size()];
    }
    return next;
}

// How many of each letter the word has after so many generations, worked out without writing the
// word: each generation's numbers follow from the last's. For a system that goes by chance it is the
// most there could be (the rule that gives most of a letter, every time).
inline std::vector<double> lettersAfter(const SystemInfo& system, int generations) {
    std::vector<double> count(128, 0.0);
    for (const char* c = system.start; *c; ++c) count[static_cast<unsigned char>(*c) & 127] += 1.0;
    for (int g = 0; g < generations; ++g) {
        std::vector<double> next(128, 0.0);
        for (int letter = 0; letter < 128; ++letter) {
            if (count[static_cast<size_t>(letter)] == 0.0) continue;
            std::vector<double> most(128, 0.0);
            bool ruled = false;
            for (const Rule& rule : system.rules) {
                if (rule.letter != letter) continue;
                std::vector<double> made(128, 0.0);
                for (const char* c = rule.becomes; *c; ++c) made[static_cast<unsigned char>(*c) & 127] += 1.0;
                for (size_t i = 0; i < 128; ++i) most[i] = ruled ? std::max(most[i], made[i]) : made[i];
                ruled = true;
                if (!system.byChance) break;
            }
            if (!ruled) most[static_cast<size_t>(letter)] = 1.0;
            for (size_t i = 0; i < 128; ++i) next[i] += count[static_cast<size_t>(letter)] * most[i];
        }
        count = next;
    }
    return count;
}

// How many lines the picture has after so many generations (the most, for one that goes by chance).
inline double linesAfter(const SystemInfo& system, int generations) {
    const std::vector<double> count = lettersAfter(system, generations);
    double lines = 0.0;
    for (int letter = 0; letter < 128; ++letter)
        if (isDrawn(system, static_cast<char>(letter))) lines += count[static_cast<size_t>(letter)];
    return lines;
}
inline double lengthAfter(const SystemInfo& system, int generations) {
    double length = 0.0;
    for (const double count : lettersAfter(system, generations)) length += count;
    return length;
}

// The most generations a system is offered: as many as keep the picture within kMostLines and the
// word within kMostLetters.
inline int mostGenerations(const SystemInfo& system) {
    int most = 1;
    while (most < kMostGenerations && linesAfter(system, most + 1) <= kMostLines &&
           lengthAfter(system, most + 1) <= static_cast<double>(kMostLetters))
        ++most;
    return most;
}

struct Word {
    std::string letters;
    int generations = 0;  // how many were done: fewer than asked, if more would have been too long
};

// The start, rewritten so many times.
inline Word rewritten(const SystemInfo& system, int generations, uint32_t seed = 0) {
    Word word;
    word.letters = system.start;
    Dice dice(seed);
    generations = std::min(std::max(generations, 0), kMostGenerations);
    while (word.generations < generations) {
        // (Counted first: a word too long is never written out, even once.)
        if (lengthAfter(system, word.generations + 1) > static_cast<double>(kMostLetters)) break;
        word.letters = rewrittenOnce(system, word.letters, dice);
        ++word.generations;
    }
    return word;
}

// One line the turtle drew.
struct Line {
    double fromX, fromY, toX, toY;
    float heading;  // which way it points, in degrees from 0 up to 360
    int depth;      // how many places the turtle was remembering when it drew it: 0 on the trunk
};

struct Drawing {
    std::vector<Line> lines;  // in the order drawn
    // The box they fit in.
    double left = 0.0, right = 0.0, bottom = 0.0, top = 0.0;
    int deepest = 0;
};

// What the turtle draws for a word, in steps of 1, starting at (0, 0).
inline Drawing drawn(const SystemInfo& system, const std::string& word, double angle) {
    struct Place {
        double x, y;
        long long turns;  // how many times the angle it has turned, leftwards, since the start
        bool back;        // and whether it has turned right round besides
    };
    Drawing drawing;
    std::vector<Place> remembered;
    Place at{0.0, 0.0, 0, false};
    bool drawsLetter[128] = {};
    for (const char* d = system.draws; *d; ++d) drawsLetter[static_cast<unsigned char>(*d) & 127] = true;

    // The way it faces is kept as a count of turns, and worked out from the count each time: the
    // thousandth turn is then as exact as the first, and a curve that should close does.
    const double kDegree = 3.14159265358979323846 / 180.0;
    long long facedTurns = 0;
    bool facedBack = false;
    double degrees = system.heading, stepX = std::cos(degrees * kDegree), stepY = std::sin(degrees * kDegree);
    const auto face = [&]() {
        if (at.turns == facedTurns && at.back == facedBack) return;
        facedTurns = at.turns;
        facedBack = at.back;
        degrees = std::fmod(system.heading + static_cast<double>(at.turns) * angle + (at.back ? 180.0 : 0.0), 360.0);
        if (degrees < 0.0) degrees += 360.0;
        stepX = std::cos(degrees * kDegree);
        stepY = std::sin(degrees * kDegree);
    };

    for (const char letter : word) {
        const unsigned char code = static_cast<unsigned char>(letter) & 127;
        if (drawsLetter[code] || letter == 'f') {
            face();
            const double toX = at.x + stepX, toY = at.y + stepY;
            if (drawsLetter[code]) {
                drawing.lines.push_back({at.x, at.y, toX, toY, static_cast<float>(degrees), static_cast<int>(remembered.size())});
                drawing.deepest = std::max(drawing.deepest, static_cast<int>(remembered.size()));
            }
            at.x = toX;
            at.y = toY;
        } else if (letter == '+') {
            ++at.turns;
        } else if (letter == '-') {
            --at.turns;
        } else if (letter == '|') {
            at.back = !at.back;
        } else if (letter == '[') {
            remembered.push_back(at);
        } else if (letter == ']') {
            if (!remembered.empty()) {
                at = remembered.back();
                remembered.pop_back();
            }
        }
    }
    bool first = true;
    for (const Line& line : drawing.lines) {
        for (int end = 0; end < 2; ++end) {
            const double x = end ? line.toX : line.fromX, y = end ? line.toY : line.fromY;
            if (first) {
                drawing.left = drawing.right = x;
                drawing.bottom = drawing.top = y;
                first = false;
            }
            drawing.left = std::min(drawing.left, x);
            drawing.right = std::max(drawing.right, x);
            drawing.bottom = std::min(drawing.bottom, y);
            drawing.top = std::max(drawing.top, y);
        }
    }
    return drawing;
}

// How the drawing is fitted into the picture: its box's middle goes to (0, 0), and one of its steps
// is `step` long, which makes the box as big as will go into a frame kFrameHeight tall and
// kFrameWidth wide.
const double kFrameHeight = 2.0;
const double kFrameWidth = 2.0 * 16.0 / 9.0;
struct Fit {
    double middleX = 0.0, middleY = 0.0;
    double step = 1.0;
};
inline Fit fitOf(const Drawing& drawing) {
    Fit fit;
    fit.middleX = 0.5 * (drawing.left + drawing.right);
    fit.middleY = 0.5 * (drawing.bottom + drawing.top);
    const double wide = drawing.right - drawing.left, tall = drawing.top - drawing.bottom;
    if (tall > 1e-9 || wide > 1e-9)
        fit.step = std::min(kFrameHeight / std::max(tall, 1e-9), kFrameWidth / std::max(wide, 1e-9));
    else
        fit.step = kFrameHeight / 10.0;  // nothing drawn: any size will do
    return fit;
}

// Half a line's width is this much of one of the turtle's steps...
const double kHalfWidthOfStep = 0.12;
// ...but no more than this, in the picture's units: about a pixel and a half in the opening view of
// a picture 1080 high. (A drawing of few lines has long steps, and would otherwise be drawn with a
// broad brush.)
const double kWidestHalf = 0.0032;
// In a drawing that branches, the trunk is this many times as wide as that and the thinnest twig
// this many.
const double kTrunk = 2.4, kTwig = 0.5;

// Half the width of a line drawn while the turtle was remembering `depth` places, in the picture's
// units, before the Line width setting has its say.
inline double halfWidthOf(const SystemInfo& system, const Drawing& drawing, const Fit& fit, int depth) {
    const double half = std::min(kHalfWidthOfStep * fit.step, kWidestHalf);
    if (drawing.deepest <= 0) return half;
    return half * (kTwig + (kTrunk - kTwig) * std::pow(system.taper, static_cast<double>(depth)));
}

}  // namespace uc::modules::lsystems
