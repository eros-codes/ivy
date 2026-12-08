// Desk Robot Simulator — runs the exact same core as the ESP32 firmware.
//   robot_sim                         normal interactive window
//   robot_sim --time 22:55            start at a given time of day
//   robot_sim --speed 2               start at speed index 0..3 (1x/10x/60x/600x)
//   robot_sim --lights-off            start with the room light off
//   robot_sim --screenshot out.png    save a screenshot after ~1.5 s and quit
//   robot_sim --screenshot-after 4000 delay for --screenshot in ms
//   robot_sim --key X@1100            press a key at 1100 ms (repeatable; handy for demos)
//   robot_sim --selftest              run the built-in check of every feature, print ✓/✗, exit 0/1
#include <QApplication>
#include <QKeyEvent>
#include <QStringList>
#include <QTimer>

#include "SimWindow.h"

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  SimWindow w;
  const QStringList args = app.arguments();
  QString shotPath;
  int shotDelay = 1500;
  bool selfTest = false;
  for (int i = 1; i < args.size(); ++i) {
    if (args[i] == "--time" && i + 1 < args.size()) {
      const QStringList hm = args[++i].split(':');
      if (hm.size() == 2) w.setTimeOfDay(hm[0].toInt(), hm[1].toInt());
    } else if (args[i] == "--speed" && i + 1 < args.size()) {
      w.setSpeedIndex(args[++i].toInt());
    } else if (args[i] == "--selftest") {
      selfTest = true;
    } else if (args[i] == "--lights-off") {
      w.setRoomLight(false);
    } else if (args[i] == "--screenshot-after" && i + 1 < args.size()) {
      shotDelay = args[++i].toInt();
    } else if (args[i] == "--screenshot" && i + 1 < args.size()) {
      shotPath = args[++i];
    } else if (args[i] == "--key" && i + 1 < args.size()) {
      const QStringList kv = args[++i].split('@');
      if (kv.size() == 2 && !kv[0].isEmpty()) {
        const QString k = kv[0];
        int key = k.at(0).toUpper().unicode();
        if (k == ",") key = Qt::Key_Comma;
        else if (k == ".") key = Qt::Key_Period;
        else if (k == "/") key = Qt::Key_Slash;
        else if (k.compare("LEFT", Qt::CaseInsensitive) == 0) key = Qt::Key_Left;
        else if (k.compare("RIGHT", Qt::CaseInsensitive) == 0) key = Qt::Key_Right;
        else if (k.compare("UP", Qt::CaseInsensitive) == 0) key = Qt::Key_Up;
        else if (k.compare("DOWN", Qt::CaseInsensitive) == 0) key = Qt::Key_Down;
        const int ms = kv[1].toInt();
        QTimer::singleShot(ms, &w, [&w, key]() {
          QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
          QApplication::sendEvent(&w, &press);
          QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier);
          QApplication::sendEvent(&w, &release);
        });
      }
    }
  }
  if (!shotPath.isEmpty()) w.scheduleScreenshot(shotPath, shotDelay);
  w.show();
  if (selfTest) QTimer::singleShot(300, &w, [&w]() { w.startSelfTest(true); });
  return app.exec();
}
