// =============================================================================
// SongClip.h — آهنگی که ربات بعد از «Hey Ivy» و دو بار دست زدن پخش می‌کند (آپدیت ۴۴)
//
// یک تکه‌ی ضبط‌شده (نه سنتز): PCM 16 بیتی مونو، ۱۶ کیلوهرتز، در حافظه‌ی فلش.
// فایل SongClip.cpp را tools/python/make_song_clip.py از هر فایل صوتی می‌سازد؛
// برای عوض کردن آهنگ همان اسکریپت را با فایل دیگر اجرا کن.
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

constexpr uint32_t kSongClipRate = 16000;
extern const int16_t kSongClip[];
extern const uint32_t kSongClipSamples;

}  // namespace robot
