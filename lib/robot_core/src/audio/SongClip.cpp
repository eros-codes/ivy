// The song after "Hey Ivy" + two claps (update 44). Update 51: the samples live in SongClip.inc,
// which tools/python/make_song_clip.py writes from any audio file and which is NOT in the
// repository (a real song is somebody's music). Without it the robot simply plays no song.
#include "audio/SongClip.h"

namespace robot {

#if __has_include("SongClip.inc")
const int16_t kSongClip[] = {
#include "SongClip.inc"
};
const uint32_t kSongClipSamples = sizeof(kSongClip) / sizeof(kSongClip[0]);
#else
const int16_t kSongClip[] = {0};
const uint32_t kSongClipSamples = 0;
#endif

}  // namespace robot
