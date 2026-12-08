// music_eval — runs the robot's music detector over many WAV files (16 kHz mono) and
// prints one line per event, plus (with -f) the features every 0.5 s.
//   ./music_eval a.wav b.wav ...          → "file  MusicStarted  12.35  bpm 118"
//   ./music_eval -f a.wav                 → also "F  t  level floor salience tonal ..."
// Used by tools/python/music_eval.py to score the detector on a whole test set.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "WavIo.h"
#include "audio/MusicDetector.h"

using namespace robot;

int main(int argc, char** argv) {
  bool feats = false;
  int first = 1;
  if (argc > 1 && std::strcmp(argv[1], "-f") == 0) {
    feats = true;
    first = 2;
  }
  if (argc <= first) {
    std::printf("usage: %s [-f] file.wav ...\n", argv[0]);
    return 1;
  }
  for (int a = first; a < argc; ++a) {
    std::vector<int16_t> pcm;
    std::string err;
    if (!wav::readMono16k(argv[a], pcm, err)) {
      std::printf("%s ERROR %s\n", argv[a], err.c_str());
      continue;
    }
    MusicDetector d;
    uint32_t t = 1000;  // like the robot: the clock is never 0
    int frames = 0;
    for (size_t i = 0; i + 256 <= pcm.size(); i += 256) {
      t += 16;
      Event ev[2];
      const int n = d.push(&pcm[i], 256, t, ev, 2);
      for (int k = 0; k < n; ++k)
        std::printf("%s %s %.2f %.1f\n", argv[a], eventName(ev[k].type), (t - 1000) / 1000.0, ev[k].intensity);
      if (feats && ++frames % 32 == 0) {
        const MusicFeatures& f = d.features();
        std::printf("F %6.2f gate %6.1f floor %6.1f exc %5.1f bed %6.1f sus %.2f dip %5.1f tonal %.2f beat %.2f reg %.2f sub %.2f "
                    "bands %d mask %d bpm %3.0f hf %5.1f chg %.2f tune %.2f age %4.1f births %4.1f bcorr %.2f glide %.2f voiced %.2f run %4.1f speech %d salient %d mode %d ev %.1f on %d\n",
                    (t - 1000) / 1000.0, f.gateDb, f.floorDb, f.excessDb, f.bedDb, f.sustain, f.dipDb, f.tonal,
                    f.periodicity, f.regularity, f.subdivision, f.beatBands, f.beatBandMask, f.bpm, f.hfDb, f.noteChange, f.inTune, f.noteAge, f.noteBirths, f.bandCorr, f.glide, f.voiced, f.voicedRun, f.speech ? 1 : 0,
                    f.salient ? 1 : 0, f.mode, f.evidence, d.musicOn() ? 1 : 0);
      }
    }
    std::printf("%s END %.2f 0\n", argv[a], (t - 1000) / 1000.0);
  }
  return 0;
}
