#include "core/Video.h"

#include "core/Log.h"
#include "core/Text.h"

#include <windows.h>

#include <codecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cwctype>

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

namespace uc {

namespace {

// The largest picture Windows' own H.264 encoder takes.
const int kWidest = 4096, kTallest = 2304;
const int kSmallestSide = 64;

}  // namespace

bool videoSizeOk(int width, int height, std::string& why) {
    why.clear();
    if (width < kSmallestSide || height < kSmallestSide)
        why = "a video must be at least " + std::to_string(kSmallestSide) + " pixels each way";
    else if (width % 2 != 0 || height % 2 != 0)
        why = "a video's width and height must both be even numbers";
    else if (width > kWidest || height > kTallest)
        why = "a video can be " + std::to_string(kWidest) + " \xC3\x97 " + std::to_string(kTallest) + " at most";
    return why.empty();
}

void rgbaToVideo(const uint8_t* rgba, int width, int height, uint8_t* luma, int lumaStride, uint8_t* chroma, int chromaStride) {
    // BT.709, with brightness from 16 to 235 and colour from 16 to 240, in 16-bit fixed point.
    const int kYr = 11966, kYg = 40254, kYb = 4064;    // 0.18259, 0.61423, 0.06201
    const int kUr = -6596, kUg = -22189, kUb = 28785;  // -0.10064, -0.33857, 0.43922
    const int kVr = 28785, kVg = -26145, kVb = -2639;  // 0.43922, -0.39894, -0.04027
    for (int by = 0; by < height; by += 2) {
        uint8_t* out = chroma + static_cast<size_t>(by / 2) * chromaStride;
        for (int bx = 0; bx < width; bx += 2) {
            long long u = 0, v = 0, weight = 0;
            for (int dy = 0; dy < 2; ++dy) {
                const uint8_t* p = rgba + (static_cast<size_t>(by + dy) * width + bx) * 4;
                uint8_t* y = luma + static_cast<size_t>(by + dy) * lumaStride + bx;
                for (int dx = 0; dx < 2; ++dx, p += 4) {
                    const int r = p[0], g = p[1], b = p[2];
                    const int level = (kYr * r + kYg * g + kYb * b + 32768) >> 16;  // 0 to 219
                    y[dx] = static_cast<uint8_t>(16 + level);
                    // (A little weight even for black, so that a block of four black pixels has an average.)
                    const int w = level + 8;
                    u += static_cast<long long>(kUr * r + kUg * g + kUb * b) * w;
                    v += static_cast<long long>(kVr * r + kVg * g + kVb * b) * w;
                    weight += w;
                }
            }
            const double scale = 1.0 / (65536.0 * static_cast<double>(weight));
            out[bx] = static_cast<uint8_t>(std::min(std::max(std::lround(128.0 + static_cast<double>(u) * scale), 16L), 240L));
            out[bx + 1] = static_cast<uint8_t>(std::min(std::max(std::lround(128.0 + static_cast<double>(v) * scale), 16L), 240L));
        }
    }
}

struct VideoWriter::State {
    fs::path file, part;
    int width = 0, height = 0, rate = 0;
    int written = 0;
    bool started = false;  // Media Foundation was started, and must be shut down
    DWORD stream = 0;
    ComPtr<IMFSinkWriter> writer;
};

VideoWriter::VideoWriter() = default;
VideoWriter::~VideoWriter() {
    cancel();
}

bool VideoWriter::open() const {
    return state_ != nullptr;
}
int VideoWriter::framesWritten() const {
    return state_ ? state_->written : 0;
}

double VideoWriter::usualMegabits(int width, int height, int framesASecond) {
    // About 40 megabits a second for 1920 x 1080 at 60 frames a second; in proportion for other
    // sizes. Fewer frames a second differ more from one to the next, so each is given rather more.
    // This is a ceiling more than a size: measured on a journey into the Mandelbrot set (1280 x 720,
    // 30 frames a second), the encoder used 6 of 7 megabits offered and left the fine detail a little
    // soft, used 9.5 of 20 and kept it, and used no more than 10 of 60. So it is offered what keeps
    // the detail, and a calm picture's file comes out far smaller.
    const double megabits = 0.9e-6 * width * height * std::pow(static_cast<double>(std::max(framesASecond, 1)), 0.75);
    return std::min(std::max(megabits, 4.0), 150.0);
}

bool videoAvailable(std::string& why) {
    // (The program is linked so that these two are only looked for when first used: asking here,
    // before that, is what turns a missing one into a sentence and not a crash.)
    std::wstring pretend(512, L'\0');
    pretend.resize(GetEnvironmentVariableW(L"UC_PRETEND", pretend.data(), static_cast<DWORD>(pretend.size())));
    for (wchar_t& c : pretend) c = static_cast<wchar_t>(towlower(c));
    bool there = (L"," + pretend + L",").find(L",no-video,") == std::wstring::npos;
    for (const wchar_t* needed : {L"mfplat.dll", L"mfreadwrite.dll"}) {
        if (!there) break;
        const HMODULE found = LoadLibraryExW(needed, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (found)
            FreeLibrary(found);
        else
            there = false;
    }
    if (!there)
        why =
            "this copy of Windows has no Media Foundation, which videos are saved with (the \"N\" editions of Windows leave it "
            "out). Adding the Media Feature Pack, in Windows' Settings under Optional features, puts it in. Everything else works";
    return there;
}

bool VideoWriter::begin(const fs::path& file, int width, int height, int framesASecond, double megabitsASecond) {
    cancel();
    error_.clear();
    if (!videoAvailable(error_)) return false;
    if (!videoSizeOk(width, height, error_)) return false;
    if (framesASecond < 1 || framesASecond > 240) {
        error_ = "a video has from 1 to 240 frames a second";
        return false;
    }
    auto state = std::make_unique<State>();
    state->file = file;
    state->part = file;
    state->part += L".part";
    state->width = width;
    state->height = height;
    state->rate = framesASecond;
    const double megabits = megabitsASecond > 0.0 ? megabitsASecond : usualMegabits(width, height, framesASecond);
    const UINT32 bitrate = static_cast<UINT32>(std::min(megabits, 400.0) * 1e6);

    std::error_code ec;
    if (file.has_parent_path()) fs::create_directories(file.parent_path(), ec);

    HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
    state->started = SUCCEEDED(hr);
    // What every picture in the file is: this size and speed, square pixels, whole frames, and
    // high-definition video's own colours.
    const auto describe = [&](IMFMediaType* type, const GUID& format) {
        HRESULT result = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        if (SUCCEEDED(result)) result = type->SetGUID(MF_MT_SUBTYPE, format);
        if (SUCCEEDED(result)) result = type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        if (SUCCEEDED(result)) result = MFSetAttributeSize(type, MF_MT_FRAME_SIZE, static_cast<UINT32>(width), static_cast<UINT32>(height));
        if (SUCCEEDED(result)) result = MFSetAttributeRatio(type, MF_MT_FRAME_RATE, static_cast<UINT32>(framesASecond), 1);
        if (SUCCEEDED(result)) result = MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        if (SUCCEEDED(result)) result = type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
        if (SUCCEEDED(result)) result = type->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
        if (SUCCEEDED(result)) result = type->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
        if (SUCCEEDED(result)) result = type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
        return result;
    };
    ComPtr<IMFAttributes> container;
    ComPtr<IMFMediaType> out, in;
    if (SUCCEEDED(hr)) hr = MFCreateAttributes(&container, 1);
    // (The part-written file's name does not end in ".mp4", so the kind of file is said outright.)
    if (SUCCEEDED(hr)) hr = container->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
    if (SUCCEEDED(hr)) hr = MFCreateSinkWriterFromURL(state->part.c_str(), nullptr, container.Get(), &state->writer);
    if (SUCCEEDED(hr)) hr = MFCreateMediaType(&out);
    if (SUCCEEDED(hr)) hr = describe(out.Get(), MFVideoFormat_H264);
    if (SUCCEEDED(hr)) hr = out->SetUINT32(MF_MT_AVG_BITRATE, bitrate);
    if (SUCCEEDED(hr)) hr = out->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
    if (SUCCEEDED(hr)) hr = state->writer->AddStream(out.Get(), &state->stream);
    if (SUCCEEDED(hr)) hr = MFCreateMediaType(&in);
    if (SUCCEEDED(hr)) hr = describe(in.Get(), MFVideoFormat_NV12);
    if (SUCCEEDED(hr)) {
        // The encoder may spend more on the frames that need it and less on those that do not, so
        // long as the average is kept. If it will not be told, it is left to its own way.
        ComPtr<IMFAttributes> encoding;
        HRESULT asked = MFCreateAttributes(&encoding, 2);
        if (SUCCEEDED(asked))
            asked = encoding->SetUINT32(CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_UnconstrainedVBR);
        if (SUCCEEDED(asked)) asked = encoding->SetUINT32(CODECAPI_AVEncCommonMeanBitRate, bitrate);
        if (SUCCEEDED(asked)) asked = state->writer->SetInputMediaType(state->stream, in.Get(), encoding.Get());
        if (FAILED(asked)) hr = state->writer->SetInputMediaType(state->stream, in.Get(), nullptr);
    }
    if (SUCCEEDED(hr)) hr = state->writer->BeginWriting();
    state_ = std::move(state);
    if (FAILED(hr)) {
        error_ = "Windows could not start the video (" + hrToString(hr) + ")";
        log::error("video: starting %s: %s", pathUtf8(file).c_str(), hrToString(hr).c_str());
        cancel();
        return false;
    }
    return true;
}

bool VideoWriter::write(const uint8_t* rgba) {
    if (!state_ || !rgba) return false;
    State& s = *state_;
    const DWORD bytes = static_cast<DWORD>(s.width) * static_cast<DWORD>(s.height) * 3 / 2;
    ComPtr<IMFMediaBuffer> buffer;
    ComPtr<IMFSample> sample;
    BYTE* data = nullptr;
    HRESULT hr = MFCreateMemoryBuffer(bytes, &buffer);
    if (SUCCEEDED(hr)) hr = buffer->Lock(&data, nullptr, nullptr);
    if (SUCCEEDED(hr)) {
        rgbaToVideo(rgba, s.width, s.height, data, s.width, data + static_cast<size_t>(s.width) * s.height, s.width);
        hr = buffer->Unlock();
    }
    if (SUCCEEDED(hr)) hr = buffer->SetCurrentLength(bytes);
    if (SUCCEEDED(hr)) hr = MFCreateSample(&sample);
    if (SUCCEEDED(hr)) hr = sample->AddBuffer(buffer.Get());
    // Times are in units of 100 nanoseconds. Each frame's is worked out from its number, so that the
    // odd fractions never add up.
    const LONGLONG from = static_cast<LONGLONG>(s.written) * 10'000'000LL / s.rate;
    const LONGLONG to = static_cast<LONGLONG>(s.written + 1) * 10'000'000LL / s.rate;
    if (SUCCEEDED(hr)) hr = sample->SetSampleTime(from);
    if (SUCCEEDED(hr)) hr = sample->SetSampleDuration(to - from);
    if (SUCCEEDED(hr)) hr = s.writer->WriteSample(s.stream, sample.Get());
    if (FAILED(hr)) {
        error_ = "Windows could not write the video (" + hrToString(hr) + ")";
        log::error("video: writing %s: %s", pathUtf8(s.file).c_str(), hrToString(hr).c_str());
        return false;
    }
    ++s.written;
    return true;
}

bool VideoWriter::finish() {
    if (!state_) return false;
    State& s = *state_;
    HRESULT hr = s.written > 0 ? s.writer->Finalize() : E_FAIL;
    s.writer.Reset();  // lets go of the file
    if (SUCCEEDED(hr)) {
        // Something else may hold the new file for a moment (a virus scanner, the indexer), or a
        // player may have the file it replaces open: try for a couple of seconds. If it still cannot
        // be renamed the video is complete all the same, so it is left where it is, under its
        // working name, not thrown away.
        DWORD problem = 0;
        bool named = false;
        for (int attempt = 0; attempt < 20 && !named; ++attempt) {
            named = MoveFileExW(s.part.c_str(), s.file.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
            if (!named) {
                problem = GetLastError();
                Sleep(100);
            }
        }
        if (!named) {
            error_ = "the video is complete but could not be given its name. It is " + pathUtf8(s.part) +
                     ": rename it to end in .mp4 to keep it";
            log::error("video: %s could not be given its name (error %lu); the video is complete, in %s", pathUtf8(s.file).c_str(), problem,
                       pathUtf8(s.part).c_str());
            const bool started = s.started;
            state_.reset();
            if (started) MFShutdown();
            return false;
        }
    }
    if (FAILED(hr)) {
        error_ = s.written > 0 ? "Windows could not finish the video (" + hrToString(hr) + ")" : "the video has no frames";
        log::error("video: finishing %s: %s", pathUtf8(s.file).c_str(), hrToString(hr).c_str());
        cancel();
        return false;
    }
    const bool started = s.started;
    state_.reset();
    if (started) MFShutdown();
    return true;
}

void VideoWriter::cancel() {
    if (!state_) return;
    state_->writer.Reset();
    std::error_code ec;
    fs::remove(state_->part, ec);
    const bool started = state_->started;
    state_.reset();
    if (started) MFShutdown();
}

}  // namespace uc
