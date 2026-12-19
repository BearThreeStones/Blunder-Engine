#include "runtime/function/media/video_decoder.h"

#include <algorithm>
#include <cstring>

#include "runtime/core/base/macro.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#endif

namespace Blunder {

VideoDecoder::~VideoDecoder() { close(); }

#ifdef _WIN32

namespace {

void releaseReader(void*& ptr) {
  if (ptr != nullptr) {
    static_cast<IMFSourceReader*>(ptr)->Release();
    ptr = nullptr;
  }
}

void bgraToRgba(const uint8_t* src, uint32_t src_stride, uint32_t width,
                uint32_t height, eastl::vector<uint8_t>& dst) {
  dst.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u);
  for (uint32_t y = 0; y < height; ++y) {
    const uint8_t* row_src = src + static_cast<size_t>(y) * src_stride;
    uint8_t* row_dst = dst.data() + static_cast<size_t>(y) * width * 4u;
    for (uint32_t x = 0; x < width; ++x) {
      row_dst[x * 4u + 0u] = row_src[x * 4u + 2u];
      row_dst[x * 4u + 1u] = row_src[x * 4u + 1u];
      row_dst[x * 4u + 2u] = row_src[x * 4u + 0u];
      row_dst[x * 4u + 3u] = 255u;
    }
  }
}

}  // namespace

bool VideoDecoder::open(const std::filesystem::path& file_path, bool loop) {
  close();
  std::error_code ec;
  if (file_path.empty() || !std::filesystem::is_regular_file(file_path, ec)) {
    return false;
  }

  const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (SUCCEEDED(com_hr)) {
    m_com_started = true;
  }

  const HRESULT mf_hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
  if (FAILED(mf_hr)) {
    LOG_WARN("[VideoDecoder] MFStartup failed: 0x{:08x}",
             static_cast<unsigned>(mf_hr));
    return false;
  }
  m_mf_started = true;

  IMFAttributes* attrs = nullptr;
  MFCreateAttributes(&attrs, 2);
  if (attrs != nullptr) {
    attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
  }

  IMFSourceReader* reader = nullptr;
  const HRESULT sr_hr = MFCreateSourceReaderFromURL(
      file_path.wstring().c_str(), attrs, &reader);
  if (attrs != nullptr) {
    attrs->Release();
  }
  if (FAILED(sr_hr) || reader == nullptr) {
    LOG_WARN("[VideoDecoder] failed to open '{}': 0x{:08x}",
             file_path.generic_string(), static_cast<unsigned>(sr_hr));
    MFShutdown();
    m_mf_started = false;
    return false;
  }

  // Deselect all streams except first video stream.
  reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS),
                             FALSE);
  reader->SetStreamSelection(
      static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), TRUE);

  IMFMediaType* target_type = nullptr;
  MFCreateMediaType(&target_type);
  target_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
  target_type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
  const HRESULT mt_hr = reader->SetCurrentMediaType(
      static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr,
      target_type);
  target_type->Release();
  if (FAILED(mt_hr)) {
    LOG_WARN("[VideoDecoder] SetCurrentMediaType(RGB32) failed: 0x{:08x}",
             static_cast<unsigned>(mt_hr));
    reader->Release();
    MFShutdown();
    m_mf_started = false;
    return false;
  }

  IMFMediaType* current_type = nullptr;
  if (SUCCEEDED(reader->GetCurrentMediaType(
          static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM),
          &current_type)) &&
      current_type != nullptr) {
    UINT32 w = 0, h = 0;
    MFGetAttributeSize(current_type, MF_MT_FRAME_SIZE, &w, &h);
    m_width = w;
    m_height = h;
    UINT32 stride = 0;
    if (SUCCEEDED(current_type->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride))) {
      m_stride = stride;
    } else {
      m_stride = w * 4u;
    }
    UINT32 num = 0, den = 0;
    if (SUCCEEDED(MFGetAttributeRatio(current_type, MF_MT_FRAME_RATE, &num, &den)) &&
        num > 0 && den > 0) {
      m_frame_duration_s = static_cast<double>(den) / static_cast<double>(num);
    }
    current_type->Release();
  }

  if (m_width == 0 || m_height == 0) {
    reader->Release();
    MFShutdown();
    m_mf_started = false;
    return false;
  }

  m_reader = reader;
  m_open = true;
  m_loop = loop;
  m_ended = false;
  m_accumulator_s = 0.0;
  m_has_first_frame = false;
  LOG_INFO("[VideoDecoder] opened '{}' ({}x{}, {:.2f} fps)",
           file_path.generic_string(), m_width, m_height,
           1.0 / std::max(m_frame_duration_s, 1e-4));
  return true;
}

void VideoDecoder::close() {
  releaseReader(m_reader);
  if (m_mf_started) {
    MFShutdown();
    m_mf_started = false;
  }
  if (m_com_started) {
    CoUninitialize();
    m_com_started = false;
  }
  m_open = false;
  m_ended = false;
  m_width = 0;
  m_height = 0;
  m_stride = 0;
  m_has_first_frame = false;
  m_accumulator_s = 0.0;
  m_scratch_rgba.clear();
}

bool VideoDecoder::readNextFrame(eastl::vector<uint8_t>& out_rgba) {
  if (!m_open || m_reader == nullptr) {
    return false;
  }
  auto* reader = static_cast<IMFSourceReader*>(m_reader);
  for (int attempt = 0; attempt < 2; ++attempt) {
    DWORD stream_index = 0;
    DWORD flags = 0;
    LONGLONG timestamp = 0;
    IMFSample* sample = nullptr;
    const HRESULT hr = reader->ReadSample(
        static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0,
        &stream_index, &flags, &timestamp, &sample);
    if (FAILED(hr)) {
      m_ended = true;
      return false;
    }
    if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
      if (sample != nullptr) {
        sample->Release();
      }
      if (m_loop && attempt == 0) {
        PROPVARIANT start{};
        PropVariantInit(&start);
        start.vt = VT_I8;
        start.hVal.QuadPart = 0;
        reader->SetCurrentPosition(GUID_NULL, start);
        PropVariantClear(&start);
        continue;
      }
      m_ended = true;
      return false;
    }
    if (sample == nullptr) {
      continue;
    }
    IMFMediaBuffer* buffer = nullptr;
    bool got = false;
    if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)) &&
        buffer != nullptr) {
      BYTE* data = nullptr;
      DWORD max_len = 0;
      DWORD cur_len = 0;
      if (SUCCEEDED(buffer->Lock(&data, &max_len, &cur_len)) && data != nullptr) {
        const uint32_t row_stride =
            (m_stride >= m_width * 4u) ? m_stride : (m_width * 4u);
        if (static_cast<size_t>(cur_len) >=
            static_cast<size_t>(row_stride) * m_height) {
          bgraToRgba(data, row_stride, m_width, m_height, out_rgba);
          got = true;
        }
        buffer->Unlock();
      }
      buffer->Release();
    }
    sample->Release();
    if (got) {
      return true;
    }
  }
  return false;
}

bool VideoDecoder::advance(float delta_seconds,
                           eastl::vector<uint8_t>& out_rgba) {
  if (!m_open || m_ended) {
    return false;
  }
  if (!m_has_first_frame) {
    m_has_first_frame = true;
    return readNextFrame(out_rgba);
  }
  m_accumulator_s += std::max(0.0, static_cast<double>(delta_seconds));
  bool updated = false;
  int steps = 0;
  while (m_accumulator_s >= m_frame_duration_s && steps < 4) {
    m_accumulator_s -= m_frame_duration_s;
    if (readNextFrame(m_scratch_rgba)) {
      out_rgba.swap(m_scratch_rgba);
      updated = true;
    } else {
      break;
    }
    ++steps;
  }
  return updated;
}

#else

bool VideoDecoder::open(const std::filesystem::path&, bool) { return false; }
void VideoDecoder::close() {
  m_open = false;
  m_ended = false;
}
bool VideoDecoder::readNextFrame(eastl::vector<uint8_t>&) { return false; }
bool VideoDecoder::advance(float, eastl::vector<uint8_t>&) { return false; }

#endif

}  // namespace Blunder
