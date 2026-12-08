#include "SimDevices.h"

#include <vector>

#ifdef SIM_HAS_AUDIO
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QMediaDevices>
#endif

SimAudio::SimAudio(QObject* parent) : QObject(parent) {
#ifdef SIM_HAS_AUDIO
  QAudioFormat fmt;
  fmt.setSampleRate(16000);
  fmt.setChannelCount(1);
  fmt.setSampleFormat(QAudioFormat::Int16);
  const QAudioDevice dev = QMediaDevices::defaultAudioOutput();
  if (!dev.isNull() && dev.isFormatSupported(fmt)) {
    sink_ = new QAudioSink(dev, fmt, this);
    sink_->setBufferSize(16000 / 5 * 2);  // ~200 ms
    io_ = sink_->start();
    available_ = io_ != nullptr;
  }
#endif
}

void SimAudio::play(const robot::SoundRequest& req) {
  last_ = robot::soundName(req.id);
  player_.start(req.id, req.pitch, req.volume);
}

void SimAudio::pump() {
#ifdef SIM_HAS_AUDIO
  if (!available_ || !player_.playing()) return;
  const qint64 freeBytes = sink_->bytesFree();
  const qint64 samples = freeBytes / 2;
  if (samples <= 0) return;
  std::vector<int16_t> buf(static_cast<size_t>(samples));
  player_.render(buf.data(), buf.size());
  io_->write(reinterpret_cast<const char*>(buf.data()), samples * 2);
#else
  // Without Qt Multimedia the sound is only shown in the log/status panel.
  if (player_.playing()) {
    int16_t buf[160];
    player_.render(buf, 160);
  }
#endif
}
