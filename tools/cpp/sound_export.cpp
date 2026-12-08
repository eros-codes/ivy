// sound_export — writes every robot sound to ./sounds/<name>.wav so you can listen.
//   ./sound_export [output_dir] [pitch]
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "WavIo.h"
#include "audio/SoundPlayer.h"

using namespace robot;

int main(int argc, char** argv) {
  const std::string dir = argc > 1 ? argv[1] : "sounds";
  const float pitch = argc > 2 ? std::stof(argv[2]) : 1.0f;
  std::string mk = "mkdir -p \"" + dir + "\"";
#ifdef _WIN32
  mk = "mkdir \"" + dir + "\" 2>nul";
#endif
  if (std::system(mk.c_str()) != 0) {}
  const uint32_t rate = 16000;
  for (int i = 1; i < static_cast<int>(SoundId::Count); ++i) {
    const SoundId id = static_cast<SoundId>(i);
    SoundPlayer p(rate);
    p.start(id, pitch, 1.0f);
    std::vector<int16_t> pcm(rate * (soundDurationMs(id) + 100) / 1000);
    p.render(pcm.data(), pcm.size());
    const std::string path = dir + "/" + soundName(id) + ".wav";
    std::printf("%-12s %4u ms  -> %s\n", soundName(id), soundDurationMs(id), path.c_str());
    if (!wav::write(path, pcm, rate)) std::printf("  ! could not write %s\n", path.c_str());
  }
  return 0;
}
