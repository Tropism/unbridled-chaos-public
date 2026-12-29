// Reading a video file back, for the tests: through Windows' own decoder (Media Foundation).
#pragma once
#include "core/Image.h"
#include "core/Video.h"

#include "doctest.h"

#include <windows.h>

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <cstdlib>
#include <filesystem>
#include <string>

// Whether this Windows has what videos are saved with, looked for here in the tests' own way and
// not by asking the program.
inline bool windowsHasMediaFoundation() {
    for (const wchar_t* needed : {L"mfplat.dll", L"mfreadwrite.dll"}) {
        const HMODULE found = LoadLibraryExW(needed, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!found) return false;
        FreeLibrary(found);
    }
    return true;
}

// Whether this Windows can save videos at all. Some cannot (the "N" editions, and a Windows Server
// without its media feature): a test that writes a video asks first, says so and passes itself over
// there. What the program does on such a Windows has a test of its own, which runs everywhere.
// Where Windows has what it takes and the program says it cannot, that is a failure, not a passing
// over: otherwise a fault in the asking would quietly switch every video test off.
inline bool canSaveVideos() {
    std::string why;
    if (uc::videoAvailable(why)) return true;
    wchar_t pretend[512] = {};
    GetEnvironmentVariableW(L"UC_PRETEND", pretend, 512);
    const bool pretending = std::wstring(pretend).find(L"no-video") != std::wstring::npos;
    if (windowsHasMediaFoundation() && !pretending) {
        FAIL_CHECK("this Windows has what videos are saved with, and the program says it cannot save one: " << why);
        return false;
    }
    MESSAGE("passed over, since this Windows cannot save videos: " << why);
    return false;
}

// What a video file holds, read back through Windows' own decoder.
struct Played {
    bool ok = false;
    int width = 0, height = 0;
    int frames = 0;
    double seconds = 0.0;  // when the last frame ends
    uc::Image frame;       // the frame asked for
};

// How far apart two pictures of one size are in brightness alone, on average, on a 0 to 255 scale.
// (A video keeps colour at half the sharpness, so fine coloured detail differs in colour however
// well it is made; its brightness is what shows whether the frame is the right one, well kept.)
inline double brightnessApart(const uc::Image& a, const uc::Image& b) {
    if (a.width != b.width || a.height != b.height || a.rgba.size() != b.rgba.size() || a.rgba.empty()) return 255.0;
    double sum = 0.0;
    for (size_t i = 0; i + 3 < a.rgba.size(); i += 4) {
        const double x = 0.2126 * a.rgba[i] + 0.7152 * a.rgba[i + 1] + 0.0722 * a.rgba[i + 2];
        const double y = 0.2126 * b.rgba[i] + 0.7152 * b.rgba[i + 1] + 0.0722 * b.rgba[i + 2];
        sum += x > y ? x - y : y - x;
    }
    return sum / static_cast<double>(a.rgba.size() / 4);
}

inline Played play(const std::filesystem::path& file, int wanted) {
    Played played;
    if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) return played;
    {
        Microsoft::WRL::ComPtr<IMFAttributes> attributes;
        Microsoft::WRL::ComPtr<IMFSourceReader> reader;
        Microsoft::WRL::ComPtr<IMFMediaType> asked, given;
        HRESULT hr = MFCreateAttributes(&attributes, 1);
        if (SUCCEEDED(hr)) hr = attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
        if (SUCCEEDED(hr)) hr = MFCreateSourceReaderFromURL(file.c_str(), attributes.Get(), &reader);
        if (SUCCEEDED(hr)) hr = MFCreateMediaType(&asked);
        if (SUCCEEDED(hr)) hr = asked->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        if (SUCCEEDED(hr)) hr = asked->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        const DWORD video = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
        if (SUCCEEDED(hr)) hr = reader->SetCurrentMediaType(video, nullptr, asked.Get());
        if (SUCCEEDED(hr)) hr = reader->GetCurrentMediaType(video, &given);
        UINT32 width = 0, height = 0;
        if (SUCCEEDED(hr)) hr = MFGetAttributeSize(given.Get(), MF_MT_FRAME_SIZE, &width, &height);
        LONG stride = static_cast<LONG>(width) * 4;
        if (SUCCEEDED(hr)) {
            UINT32 said = 0;
            if (SUCCEEDED(given->GetUINT32(MF_MT_DEFAULT_STRIDE, &said))) stride = static_cast<LONG>(said);
        }
        played.width = static_cast<int>(width);
        played.height = static_cast<int>(height);
        while (SUCCEEDED(hr)) {
            DWORD flags = 0;
            LONGLONG time = 0;
            Microsoft::WRL::ComPtr<IMFSample> sample;
            hr = reader->ReadSample(video, 0, nullptr, &flags, &time, &sample);
            if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) break;
            if (!sample) continue;
            LONGLONG lasts = 0;
            sample->GetSampleDuration(&lasts);
            played.seconds = static_cast<double>(time + lasts) / 1e7;
            if (played.frames == wanted) {
                Microsoft::WRL::ComPtr<IMFMediaBuffer> buffer;
                BYTE* data = nullptr;
                DWORD length = 0;
                if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)) && SUCCEEDED(buffer->Lock(&data, nullptr, &length))) {
                    const size_t row = static_cast<size_t>(std::abs(stride));
                    if (length >= row * height) {
                        played.frame.width = played.width;
                        played.frame.height = played.height;
                        played.frame.rgba.resize(static_cast<size_t>(width) * height * 4);
                        for (UINT32 y = 0; y < height; ++y) {
                            // (A stride below zero means the rows come bottom first.) Blue, green, red in the file's order.
                            const BYTE* from = data + row * (stride < 0 ? height - 1 - y : y);
                            uint8_t* to = &played.frame.rgba[static_cast<size_t>(y) * width * 4];
                            for (UINT32 x = 0; x < width; ++x) {
                                to[x * 4 + 0] = from[x * 4 + 2];
                                to[x * 4 + 1] = from[x * 4 + 1];
                                to[x * 4 + 2] = from[x * 4 + 0];
                                to[x * 4 + 3] = 255;
                            }
                        }
                    }
                    buffer->Unlock();
                }
            }
            ++played.frames;
        }
        played.ok = SUCCEEDED(hr);
    }
    MFShutdown();
    return played;
}
