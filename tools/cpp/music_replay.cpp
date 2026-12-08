// music_replay — runs the robot's music detector on a WAV file and prints a timeline.
//   ./music_replay recording.wav
// Use it with the same files you analyse in tools/python/music_proto.py.
#include <cstdio>
#include <string>
#include <vector>

#include "WavIo.h"
#include "audio/MusicDetector.h"

using namespace robot;

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: %s file.wav\n", argv[0]);
    return 1;
  }
  std::vector<int16_t> pcm;
  std::string err;
  if (!wav::readMono16k(argv[1], pcm, err)) {
    std::printf("error: %s\n", err.c_str());
    return 1;
  }
  MusicDetector d;
  uint32_t t = 0;
  int frames = 0;
  std::printf("  time  level  room above  bed steady  dips notes tune n/s change beat  reg  sub bands  bpm glide talk near mode   ev music  song drive sect hype\n");
  for (size_t i = 0; i + 512 <= pcm.size(); i += 512) {
    t += 32;
    Event ev[2];
    const int n = d.push(&pcm[i], 512, t, ev, 2);
    for (int k = 0; k < n; ++k)
      if (ev[k].type != EventType::MusicTempo)
        std::printf(">> %6.1fs  %s  (bpm %.0f)\n", t / 1000.0, eventName(ev[k].type), ev[k].intensity);
    if (++frames % 16 == 0) {
      const MusicFeatures& f = d.features();
      std::printf("%6.1fs %6.1f %5.1f %5.1f %5.1f %6.2f %5.1f %5.2f %4.2f %3.0f %6.2f %4.2f %4.2f %4.2f %5d %4.0f %5.2f %4d %4d %4s %4.1f %5s %5.0f %5.2f %4.1f %4s\n",
                  t / 1000.0, f.gateDb, f.floorDb, f.excessDb, f.bedDb, f.sustain, f.dipDb, f.tonal, f.inTune,
                  f.noteBirths, f.noteChange, f.periodicity, f.regularity, f.subdivision, f.beatBands, f.bpm, f.glide,
                  f.speech ? 1 : 0, f.salient ? 1 : 0, f.mode == 1 ? "note" : (f.mode == 2 ? "beat" : "-"), f.evidence,
                  d.musicOn() ? "ON" : "-", f.songBpm, f.drive, f.sectionDb, f.hype ? "HYPE" : "-");
    }
  }
  return 0;
}
