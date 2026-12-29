#include "Environment.h"
#include "core/Gpu.h"

#include "doctest.h"

#include <windows.h>

#include <cwctype>
#include <string>

namespace {

// UC_ADAPTER, set for as long as this lives.
struct AdapterAsked : Environment {
    explicit AdapterAsked(const wchar_t* name) : Environment(L"UC_ADAPTER", name) {}
};

}  // namespace

TEST_CASE("adapter: the one Windows works out on the processor can be asked for, and can do what the program needs") {
    AdapterAsked asked(L"software");
    Environment plain(L"UC_PRETEND", nullptr);  // (this is about what that adapter really can do)
    uc::Gpu gpu;
    REQUIRE(gpu.create(nullptr, false));
    CHECK(gpu.adapterName().find("software") != std::string::npos);
    CHECK(gpu.doubles());
}

TEST_CASE("adapter: one asked for by its name in small letters is the one used") {
    Environment plain(L"UC_PRETEND", nullptr);  // (a PC made out to have no adapters has none to ask for by name)
    // Whichever adapter the program takes when left to itself has a name: ask for it by that.
    AdapterAsked none(nullptr);
    std::string name;
    bool software = false;
    {
        uc::Gpu gpu;
        REQUIRE(gpu.create(nullptr, false));
        name = gpu.adapterName();
        software = gpu.software();
    }
    REQUIRE_FALSE(name.empty());
    // (On a PC with no graphics of its own that is Windows' software adapter, which is asked
    // for by the word and not by what it calls itself.)
    const std::string ask = software ? "SOFTWARE" : name;
    std::wstring small_letters;  // (plain letters only in such names; `small` is a Windows macro)
    bool changed = false;
    for (const char letter : ask) {
        const wchar_t lower = static_cast<wchar_t>(towlower(static_cast<wint_t>(static_cast<unsigned char>(letter))));
        changed = changed || lower != static_cast<wchar_t>(static_cast<unsigned char>(letter));
        small_letters += lower;
    }
    CHECK(changed);  // (or this would not show that the letters' case is left out of it)
    AdapterAsked asked(small_letters.c_str());
    uc::Gpu gpu;
    REQUIRE(gpu.create(nullptr, false));
    CHECK(gpu.adapterName() == name);
}

TEST_CASE("adapter: one that is not there is a failure, never a quiet change to another") {
    AdapterAsked asked(L"no such card anywhere");
    uc::Gpu gpu;
    CHECK_FALSE(gpu.create(nullptr, false));
}

TEST_CASE("adapter: a name far too long to be one is still a name asked for, and not found") {
    const std::wstring endless(600, L'x');
    AdapterAsked asked(endless.c_str());
    uc::Gpu gpu;
    CHECK_FALSE(gpu.create(nullptr, false));
}

TEST_CASE("adapter: Windows' software graphics are known for what they are, marked or not") {
    // Marked as software, whoever's they are.
    CHECK(uc::Gpu::softwareAdapter(0x1414, 0x8c, 2));
    CHECK(uc::Gpu::softwareAdapter(0x1234, 0x5678, 2));
    // Unmarked: what a PC with no working graphics driver, or a virtual machine, has for its first
    // adapter. Taken for a card, the program would give up on it after ten seconds of a slow picture
    // and never tell the user why everything is slow.
    CHECK(uc::Gpu::softwareAdapter(0x1414, 0x8c, 0));
    // A real card of any make is not: NVIDIA's, AMD's, Intel's, and Microsoft's own other devices.
    CHECK_FALSE(uc::Gpu::softwareAdapter(0x10de, 0x2705, 0));
    CHECK_FALSE(uc::Gpu::softwareAdapter(0x1002, 0x164e, 0));
    CHECK_FALSE(uc::Gpu::softwareAdapter(0x8086, 0x8c, 0));
    CHECK_FALSE(uc::Gpu::softwareAdapter(0x1414, 0x8d, 0));
}
