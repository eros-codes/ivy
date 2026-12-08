// Tiny WAV reader/writer (16-bit PCM) for the command-line tools.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace wav {

inline bool write(const std::string& path, const std::vector<int16_t>& pcm, uint32_t rate) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const uint32_t dataBytes = static_cast<uint32_t>(pcm.size() * 2);
  const uint32_t riffSize = 36 + dataBytes, fmtSize = 16, byteRate = rate * 2;
  const uint16_t fmt = 1, channels = 1, align = 2, bits = 16;
  std::fwrite("RIFF", 1, 4, f); std::fwrite(&riffSize, 4, 1, f); std::fwrite("WAVE", 1, 4, f);
  std::fwrite("fmt ", 1, 4, f); std::fwrite(&fmtSize, 4, 1, f); std::fwrite(&fmt, 2, 1, f);
  std::fwrite(&channels, 2, 1, f); std::fwrite(&rate, 4, 1, f); std::fwrite(&byteRate, 4, 1, f);
  std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f);
  std::fwrite("data", 1, 4, f); std::fwrite(&dataBytes, 4, 1, f);
  std::fwrite(pcm.data(), 2, pcm.size(), f);
  std::fclose(f);
  return true;
}

// Reads 16-bit PCM WAV (mono or stereo, any rate) and returns mono 16 kHz samples.
inline bool readBytes(void* dst, size_t size, size_t count, FILE* f) {
  return std::fread(dst, size, count, f) == count;
}

inline bool readMono16k(const std::string& path, std::vector<int16_t>& out, std::string& err) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) { err = "cannot open file"; return false; }
  char id[4];
  uint32_t size = 0;
  if (!readBytes(id, 1, 4, f) || std::memcmp(id, "RIFF", 4) != 0 || !readBytes(&size, 4, 1, f) ||
      !readBytes(id, 1, 4, f) || std::memcmp(id, "WAVE", 4) != 0) {
    err = "not a WAV file";
    std::fclose(f);
    return false;
  }
  uint16_t fmt = 0, channels = 0, bits = 0;
  uint32_t rate = 0;
  std::vector<int16_t> raw;
  while (readBytes(id, 1, 4, f) && readBytes(&size, 4, 1, f)) {
    if (std::memcmp(id, "fmt ", 4) == 0) {
      std::vector<uint8_t> b(size < 16 ? 16 : size);
      if (!readBytes(b.data(), 1, size, f)) break;
      std::memcpy(&fmt, &b[0], 2); std::memcpy(&channels, &b[2], 2);
      std::memcpy(&rate, &b[4], 4); std::memcpy(&bits, &b[14], 2);
    } else if (std::memcmp(id, "data", 4) == 0) {
      raw.resize(size / 2);
      raw.resize(std::fread(raw.data(), 2, raw.size(), f));  // tolerate truncated files
      break;
    } else {
      std::fseek(f, size + (size & 1), SEEK_CUR);
    }
  }
  std::fclose(f);
  if (fmt != 1 || bits != 16 || channels == 0 || rate == 0) { err = "need 16-bit PCM WAV"; return false; }
  std::vector<float> mono(raw.size() / channels);
  for (size_t i = 0; i < mono.size(); ++i) {
    float s = 0;
    for (int c = 0; c < channels; ++c) s += raw[i * channels + c];
    mono[i] = s / channels;
  }
  // Linear resampling to 16 kHz.
  const double ratio = static_cast<double>(rate) / 16000.0;
  const size_t n = static_cast<size_t>(mono.size() / ratio);
  out.resize(n);
  for (size_t i = 0; i < n; ++i) {
    const double p = i * ratio;
    const size_t k = static_cast<size_t>(p);
    const double a = p - k;
    const float v0 = mono[k], v1 = k + 1 < mono.size() ? mono[k + 1] : v0;
    out[i] = static_cast<int16_t>(v0 + (v1 - v0) * a);
  }
  return true;
}

}  // namespace wav
