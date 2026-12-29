#include "core/Image.h"

#include "core/Log.h"
#include "core/Text.h"

#include <windows.h>

#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdlib>

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

namespace uc {

struct PngWriter::State {
    fs::path file, part;
    UINT width = 0, height = 0, written = 0;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    std::vector<BYTE> band;  // rows on their way to the file, as blue, green, red
};

PngWriter::PngWriter() = default;
PngWriter::~PngWriter() {
    cancel();
}

bool PngWriter::open() const {
    return state_ != nullptr;
}
int PngWriter::rowsWritten() const {
    return state_ ? static_cast<int>(state_->written) : 0;
}

bool PngWriter::begin(const fs::path& file, int width, int height) {
    cancel();
    // A row is handed to Windows as one buffer whose size is a 32-bit number.
    if (width <= 0 || height <= 0 || width > 400'000'000) {
        log::error("png: %s was not written: the picture is empty or too wide", pathUtf8(file).c_str());
        return false;
    }
    auto state = std::make_unique<State>();
    state->file = file;
    state->part = file;
    state->part += L".part";
    state->width = static_cast<UINT>(width);
    state->height = static_cast<UINT>(height);

    std::error_code ec;
    if (file.has_parent_path()) fs::create_directories(file.parent_path(), ec);

    ComPtr<IWICImagingFactory> factory;
    ComPtr<IPropertyBag2> properties;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr)) hr = factory->CreateStream(&state->stream);
    if (SUCCEEDED(hr)) hr = state->stream->InitializeFromFilename(state->part.c_str(), GENERIC_WRITE);
    if (SUCCEEDED(hr)) hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &state->encoder);
    if (SUCCEEDED(hr)) hr = state->encoder->Initialize(state->stream.Get(), WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = state->encoder->CreateNewFrame(&state->frame, &properties);
    if (SUCCEEDED(hr)) hr = state->frame->Initialize(properties.Get());
    if (SUCCEEDED(hr)) hr = state->frame->SetSize(state->width, state->height);
    if (SUCCEEDED(hr)) hr = state->frame->SetPixelFormat(&format);
    if (SUCCEEDED(hr) && format != GUID_WICPixelFormat24bppBGR) hr = E_UNEXPECTED;
    state_ = std::move(state);
    if (FAILED(hr)) {
        log::error("png: starting %s: %s", pathUtf8(file).c_str(), hrToString(hr).c_str());
        cancel();
        return false;
    }
    return true;
}

bool PngWriter::write(const uint8_t* rgba, int rows) {
    if (!state_ || !rgba || rows <= 0 || static_cast<UINT>(rows) > state_->height - state_->written) return false;
    State& s = *state_;
    const size_t w = s.width;
    // Handed over about 4 MB at a time.
    const UINT bandRows = static_cast<UINT>(std::max<size_t>(1, (size_t(4) << 20) / (w * 3)));
    HRESULT hr = S_OK;
    for (UINT y = 0; SUCCEEDED(hr) && y < static_cast<UINT>(rows); y += bandRows) {
        const UINT count = std::min(bandRows, static_cast<UINT>(rows) - y);
        s.band.resize(static_cast<size_t>(count) * w * 3);
        for (UINT r = 0; r < count; ++r) {
            const uint8_t* src = rgba + (static_cast<size_t>(y) + r) * w * 4;
            BYTE* dst = s.band.data() + static_cast<size_t>(r) * w * 3;
            for (size_t x = 0; x < w; ++x) {
                dst[x * 3 + 0] = src[x * 4 + 2];  // WIC's 24-bit format is blue, green, red
                dst[x * 3 + 1] = src[x * 4 + 1];
                dst[x * 3 + 2] = src[x * 4 + 0];
            }
        }
        hr = s.frame->WritePixels(count, static_cast<UINT>(w * 3), static_cast<UINT>(s.band.size()), s.band.data());
        if (SUCCEEDED(hr)) s.written += count;
    }
    if (FAILED(hr)) {
        log::error("png: writing %s: %s", pathUtf8(s.file).c_str(), hrToString(hr).c_str());
        cancel();
        return false;
    }
    return true;
}

bool PngWriter::finish() {
    if (!state_) return false;
    State& s = *state_;
    HRESULT hr = s.written == s.height ? S_OK : E_UNEXPECTED;
    if (SUCCEEDED(hr)) hr = s.frame->Commit();
    if (SUCCEEDED(hr)) hr = s.encoder->Commit();
    if (FAILED(hr)) {
        log::error("png: finishing %s: %s", pathUtf8(s.file).c_str(), hrToString(hr).c_str());
        cancel();
        return false;
    }
    // Windows keeps the file open until the last of these lets go.
    s.frame.Reset();
    s.encoder.Reset();
    s.stream.Reset();
    const fs::path file = s.file, part = s.part;
    state_.reset();
    // Something else may hold the new file for a moment (a virus scanner, the indexer): try for a
    // couple of seconds. If it still cannot be renamed the picture is complete all the same, so it is
    // left where it is, under its working name, not thrown away.
    DWORD error = 0;
    for (int attempt = 0; attempt < 20; ++attempt) {
        if (MoveFileExW(part.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
        error = GetLastError();
        Sleep(100);
    }
    log::error("png: %s could not be given its name (error %lu); the picture is complete, in %s", pathUtf8(file).c_str(), error,
               pathUtf8(part).c_str());
    return false;
}

void PngWriter::cancel() {
    if (!state_) return;
    state_->frame.Reset();
    state_->encoder.Reset();
    state_->stream.Reset();
    std::error_code ec;
    fs::remove(state_->part, ec);
    state_.reset();
}

bool savePng(const fs::path& file, const Image& image) {
    if (image.width <= 0 || image.height <= 0 ||
        image.rgba.size() != static_cast<size_t>(image.width) * static_cast<size_t>(image.height) * 4) {
        log::error("png: %s was not written: the picture is empty or the wrong size", pathUtf8(file).c_str());
        return false;
    }
    PngWriter writer;
    return writer.begin(file, image.width, image.height) && writer.write(image.rgba.data(), image.height) && writer.finish();
}

bool loadPng(const fs::path& file, Image& image) {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    UINT w = 0, h = 0;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr))
        hr = factory->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder);
    if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);
    if (SUCCEEDED(hr)) hr = factory->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr))
        hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr)) hr = converter->GetSize(&w, &h);
    if (SUCCEEDED(hr)) {
        image.width = static_cast<int>(w);
        image.height = static_cast<int>(h);
        image.rgba.resize(static_cast<size_t>(w) * h * 4);
        hr = converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(image.rgba.size()), image.rgba.data());
    }
    if (FAILED(hr)) {
        log::error("png: reading %s: %s", pathUtf8(file).c_str(), hrToString(hr).c_str());
        return false;
    }
    return true;
}

Image thumbnail(const Image& source, int width, int height) {
    Image made;
    if (source.width <= 0 || source.height <= 0 || width <= 0 || height <= 0 ||
        source.rgba.size() != static_cast<size_t>(source.width) * static_cast<size_t>(source.height) * 4)
        return made;
    // The part of the source to use: as wide or as tall as it can be at the thumbnail's shape, centred.
    double cropWidth = source.width, cropHeight = source.height;
    if (cropWidth * height > cropHeight * width)
        cropWidth = cropHeight * width / height;
    else
        cropHeight = cropWidth * height / width;
    const double left = (source.width - cropWidth) / 2.0, top = (source.height - cropHeight) / 2.0;

    made.width = width;
    made.height = height;
    made.rgba.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 255);
    // Each thumbnail pixel is the average of the block of source it covers, with the pixels the block
    // only partly covers counted by how much of them it covers.
    for (int y = 0; y < height; ++y) {
        const double y0 = top + cropHeight * y / height, y1 = top + cropHeight * (y + 1) / height;
        for (int x = 0; x < width; ++x) {
            const double x0 = left + cropWidth * x / width, x1 = left + cropWidth * (x + 1) / width;
            double sum[3] = {0.0, 0.0, 0.0}, area = 0.0;
            for (int sy = static_cast<int>(y0); sy < source.height && sy < y1; ++sy) {
                const double tall = std::min<double>(sy + 1, y1) - std::max<double>(sy, y0);
                for (int sx = static_cast<int>(x0); sx < source.width && sx < x1; ++sx) {
                    const double share = tall * (std::min<double>(sx + 1, x1) - std::max<double>(sx, x0));
                    if (share <= 0.0) continue;
                    const uint8_t* p = &source.rgba[(static_cast<size_t>(sy) * source.width + sx) * 4];
                    sum[0] += p[0] * share;
                    sum[1] += p[1] * share;
                    sum[2] += p[2] * share;
                    area += share;
                }
            }
            uint8_t* out = &made.rgba[(static_cast<size_t>(y) * width + x) * 4];
            for (int c = 0; c < 3; ++c) out[c] = static_cast<uint8_t>(area > 0.0 ? sum[c] / area + 0.5 : 0.0);
        }
    }
    return made;
}

ImageDifference compare(const Image& a, const Image& b) {
    ImageDifference d;
    d.sameSize = a.width == b.width && a.height == b.height && a.rgba.size() == b.rgba.size();
    if (!d.sameSize || a.rgba.empty()) return d;
    double total = 0.0;
    for (size_t i = 0; i < a.rgba.size(); ++i) {
        if (i % 4 == 3) continue;  // alpha is not part of the picture
        int diff = std::abs(static_cast<int>(a.rgba[i]) - static_cast<int>(b.rgba[i]));
        total += diff;
        d.worst = std::max(d.worst, diff);
    }
    d.mean = total / (static_cast<double>(a.rgba.size()) * 0.75);
    return d;
}

}  // namespace uc
