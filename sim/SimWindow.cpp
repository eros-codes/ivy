#include "SimWindow.h"

#include <QApplication>
#include <QByteArray>
#include <QDate>
#include <QCloseEvent>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>
#include <memory>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "SimViews.h"
#include "voice/VoiceCommands.h"

using namespace robot;

namespace {
const double kSpeeds[] = {1.0, 10.0, 60.0, 600.0};
constexpr int kSpeedCount = 4;
inline QString fa(const char* s) { return QString::fromUtf8(s); }
}  // namespace

// ---------------------------------------------------------------- hints ----
// What each key/button does and what you should SEE. Shown under the face and as tooltips.
QString SimWindow::hintFor(int k) const {
  switch (k) {
    case Qt::Key_H: return fa("لمس سر (نگه دار): لمس کوتاه = یک واکنش کوچک. دو بار پشت‌سرهم = ساعت، سه بار = تایمر، ۲ ثانیه نگه داشتن = لغو. روی ساعت ۲ ثانیه نگه داشتن = تنظیم ساعت (سر +۱، پشت −۱، نگه داشتن = دقیقه، باز نگه داشتن = ذخیره). روی ابزار تولد (بعد از سکه) همین‌طور برای ماه و روز شمسی.");
    case Qt::Key_B: return fa("لمس پشت (نگه دار): حدود ۱ ثانیه نگه داشتن = ناز کردن. باید خوشحال و آرام بشه (خرخر).");
    case Qt::Key_Q: return fa("تکان آرام. باید متعجب یا گیج بشه.");
    case Qt::Key_W: return fa("تکان شدید. باید سرگیجه بگیره (چشم‌های گرد و چرخان) و لرزش بده.");
    case Qt::Key_A: return fa("ضربه‌ی سبک. باید ناراحت یا متعجب بشه.");
    case Qt::Key_Z: return fa("ضربه‌ی شدید. باید عصبانی بشه و لرزش دوتایی بده.");
    case Qt::Key_X: return fa("پرت کردن به هوا. وسط هوا: چشم‌های گرد و دهن باز (ویی!). بعد از گرفتن: خوشحال. سه بار پشت‌سرهم = سرگیجه.");
    case Qt::Key_D: return fa("انداختن (بدون هل اولیه). موقع افتادن: ترسیده. بعد از خوردن به میز: ناراحت و «آخ».");
    case Qt::Key_Comma: return fa("کج کردن: سمت چپِ صفحه پایین می‌ره. چشم‌ها باید آرام به سمت پایین‌تر سُر بخورن. (نباید تکان یا ضربه حساب بشه)");
    case Qt::Key_Period: return fa("کج کردن: سمت راستِ صفحه پایین می‌ره. چشم‌ها باید آرام به سمت پایین‌تر سُر بخورن. (نباید تکان یا ضربه حساب بشه)");
    case Qt::Key_Slash: return fa("صاف کردن. چشم‌ها برمی‌گردن وسط.");
    case Qt::Key_V: return fa("وارونه کردن. اول گیج، اگه نگه داری کلافه و عصبانی. دوباره بزنی = نفس راحت می‌کشه.");
    case Qt::Key_P: return fa("آدم از کنار وارد می‌شه (دوباره P: از کنار بیرون می‌ره). وارد شد: نگاهش می‌کنه؛ رفت: همون لحظه می‌فهمه؛ برگشت: دوباره متوجه می‌شه. پیش‌نمایش دوربین مثل آینه‌ست: آدم را با ماوس بکش.");
    case Qt::Key_QuoteLeft: return fa("«Hey Ivy» (اسم ربات، آپدیت ۳۹؛ قبلاً «Hi ESP»): وسط چشم‌ها «!» و صدای «وویی؟»، چند ثانیه گوش می‌دهد. دکمه‌های فرمان، «Hey Ivy» و فرمان را با هم می‌فرستند.");
    case Qt::Key_9: return fa("قایم‌باشک: دست روی دوربین (دوباره بزن = دست را بردار). ربات کارش را ول می‌کند، کنجکاو منتظر می‌ماند و وقتی دست را برداشتی می‌خندد. ۱۰ ثانیه برنگردی دست می‌کشد.");
    case Qt::Key_6: return fa("تشخیص صورت روشن/خاموش. روی ربات خاموش است (آپدیت ۲۳: فقط حرکت)؛ اینجا برای دیدن قابلیت‌های صورت (تقلید، خیلی نزدیک) روشنش کن.");
    case Qt::Key_7: return fa("کج کردن سر آدم (راست / چپ / صاف). وقتی ربات بیکار است چشم‌هایش مثل آینه کج می‌شوند.");
    case Qt::Key_8: return fa("لبخند آدم. وقتی ربات بیکار است بعد از چند ثانیه آشنایی، لبخندت را جواب می‌دهد.");
    case Qt::Key_S: return fa("آدم خیلی نزدیک به دوربین (صورت کل تصویر را می‌گیرد). ربات باید یک لحظه خودش را عقب بکشد (چشم‌ها کوچک‌تر)، حتی وسط سرگرمی‌اش.");
    case Qt::Key_F: return fa("رو به دوربین = صورت تشخیص داده می‌شه (کادر سبز). پشت به دوربین = فقط به بالای ناحیه‌ی حرکت نگاه می‌کنه.");
    case Qt::Key_L: return fa("چراغ اتاق. شب + تاریکی = کم‌کم می‌خوابه. صبح + روشنایی = خواب‌آلود بیدار می‌شه.");
    case Qt::Key_M: return fa("آهنگ. بعد از حدود ۵ ثانیه هیجان‌زده می‌شه و چشم‌ها با ضرب بالا و پایین می‌رن.");
    case Qt::Key_N: return fa("صحبت آدم‌ها. نباید به‌عنوان موسیقی تشخیص داده بشه.");
    case Qt::Key_T: return fa("ساعت می‌ره ۲۲:۵۵. چراغ را خاموش کن (L) و سرعت را بالا ببر ([ ])؛ بعد از چند دقیقه‌ی شبیه‌سازی خمیازه می‌کشه و می‌خوابه.");
    case Qt::Key_Y: return fa("ساعت می‌ره ۰۵:۵۵ (صبح).");
    case Qt::Key_U: return fa("ساعت می‌ره ۱۲:۰۰ (ظهر).");
    case Qt::Key_1: return fa("جشن تولد (آپدیت ۳۸): کیک با ۵ شمع، آهنگ Happy Birthday، بعد «BLOW!» — با «فوت» (2) شمع‌ها خاموش می‌شوند؛ ۴۰ ثانیه فوت نکنی خودش فوت می‌کند. نگه داشتن سر = تمام. روز تولد واقعی خودش جشن می‌گیرد، اولین باری که کسی را ببیند یا لمسش کنند.");
    case Qt::Key_2: return fa("فوت کردن روی میکروفون (نزدیک یک ثانیه صدای «فووو»). فقط وقتی کیک تولد منتظر فوت است کاری می‌کند.");
    case Qt::Key_I: return fa("انیمیشن تولد (حدود ۱۱ ثانیه): تایپ hello, world ← تپش قلب ← انفجار نور ← بیدار شدن ← نگاه به دنیا ← شادی.");
    case Qt::Key_O: return fa("سرگرمی خودش (کدنویسی / کتاب / چای / نقاشی). هر بار بزنی بعدی. با لمس یا آهنگ تموم می‌شه. خودش هم بعد از ۵ تا ۱۰ دقیقه بی‌محلی شروع می‌کنه.");
    case Qt::Key_E: return fa("غذا خوردن (هر بار وعده‌ی بعدی: صبحانه / ناهار / شام). لقمه‌لقمه می‌خوره، بعد «به‌به» و مسواک. ناز کردن قطعش نمی‌کنه؛ ابزار یا تکان = غذا کنار می‌ره؛ پرت کردن = تمام. خودش هم سر وقت می‌خوره.");
    case Qt::Key_R: return fa("حمام: قطره و حباب و آواز، آخرش مثل سگ خودش را می‌تکاند و برق می‌زند. خودش یک شب درمیان حدود یک ساعت بعد از شام می‌رود.");
    case Qt::Key_G: return fa("سکسکه. چند بار «هیک» با پرش کوچک.");
    case Qt::Key_J: return fa("صدای بلند ناگهانی (دست زدن). باید از جا بپره. اگه خواب باشه فقط تکون می‌خوره.");
    case Qt::Key_BracketLeft: return fa("سرعت زمان کمتر (1x / 10x / 60x / 600x).");
    case Qt::Key_BracketRight: return fa("سرعت زمان بیشتر (1x / 10x / 60x / 600x).");
    case Qt::Key_Left: return fa("آدم به چپ پیش‌نمایش می‌ره. چشم‌ها باید به همون سمت نگاه کنن.");
    case Qt::Key_Right: return fa("آدم به راست پیش‌نمایش می‌ره. چشم‌ها باید به همون سمت نگاه کنن.");
    default: return QString();
  }
}

SimWindow::SimWindow(QWidget* parent) : QWidget(parent) {
  setWindowTitle(QStringLiteral("Desk Robot Simulator"));
  setFocusPolicy(Qt::StrongFocus);

  audio_ = new SimAudio(this);
  host_ = new RobotHost(robot_, display_, *audio_, haptics_);
  robot_.begin(simNow_, 1234);
  {
    const QDate d = QDate::currentDate();
    simDay_ = days2000FromGregorian(d.year(), d.month(), d.day());
  }
  vision_.setImageEgo(false);  // like the robot with its motion sensor: only the IMU says "the camera moved"
  loadMemory();

  buildUi();

  timer_ = new QTimer(this);
  connect(timer_, &QTimer::timeout, this, &SimWindow::onTick);
  timer_->start(10);
  testTimer_ = new QTimer(this);
  connect(testTimer_, &QTimer::timeout, this, &SimWindow::tickSelfTest);
  clock_.start();
  resize(1280, 760);
}

void SimWindow::buildUi() {
  oled_ = new OledView(display_, this);
  camView_ = new CameraView(this);
  status_ = new QLabel(this);
  status_->setTextFormat(Qt::RichText);
  status_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
  status_->setStyleSheet(QStringLiteral("font-family: monospace; font-size: 12px;"));
  log_ = new QPlainTextEdit(this);
  log_->setReadOnly(true);
  log_->setFocusPolicy(Qt::NoFocus);
  log_->setStyleSheet(QStringLiteral("font-family: monospace; font-size: 11px;"));
  log_->setMinimumHeight(150);

  lastEvent_ = new QLabel(fa("آخرین رویداد: —"), this);
  lastEvent_->setStyleSheet(QStringLiteral("font-size: 16px; font-weight: bold; padding: 4px 6px;"));
  lastEvent_->setLayoutDirection(Qt::RightToLeft);
  hint_ = new QLabel(fa("روی یک دکمه کلیک کن (یا کلید انگلیسی کنارش را بزن). اینجا می‌نویسم باید چه ببینی."), this);
  hint_->setWordWrap(true);
  hint_->setLayoutDirection(Qt::RightToLeft);
  hint_->setStyleSheet(QStringLiteral("font-size: 13px; padding: 4px 6px; background: #E8F3EC; color: #14472B; border-radius: 6px;"));

  auto* left = new QVBoxLayout;
  left->addWidget(oled_, 3);
  left->addWidget(lastEvent_);
  left->addWidget(hint_);
  auto* camRow = new QHBoxLayout;
  camRow->addWidget(camView_);
  camRow->addWidget(log_, 1);
  left->addLayout(camRow, 2);

  // ---- right column: status + buttons + test results (scrollable on small screens)
  auto* panel = new QWidget;
  auto* pv = new QVBoxLayout(panel);

  auto addBtn = [this, panel](QGridLayout* g, int r, int c, const QString& label, int key, bool held = false) {
    auto* b = new QPushButton(label, panel);
    b->setFocusPolicy(Qt::NoFocus);  // keep the keyboard working after a click
    b->setToolTip(hintFor(key));
    if (held) {
      connect(b, &QPushButton::pressed, this, [this, key]() { doAction(key); });
      connect(b, &QPushButton::released, this, [this, key]() { releaseAction(key); });
    } else {
      connect(b, &QPushButton::clicked, this, [this, key]() { doAction(key); });
    }
    g->addWidget(b, r, c);
  };
  auto group = [&](const char* title) {
    auto* box = new QGroupBox(fa(title), panel);
    box->setLayoutDirection(Qt::RightToLeft);
    pv->addWidget(box);
    auto* g = new QGridLayout(box);
    g->setSpacing(4);
    return g;
  };

  QGridLayout* g = group("لمس (نگه داشتن دکمه = دست روی سنسور)");
  addBtn(g, 0, 0, fa("لمس سر  (H)"), Qt::Key_H, true);
  addBtn(g, 0, 1, fa("لمس پشت  (B)"), Qt::Key_B, true);

  g = group("حرکت و تماس فیزیکی");
  addBtn(g, 0, 0, fa("تکان آرام  (Q)"), Qt::Key_Q);
  addBtn(g, 0, 1, fa("تکان شدید  (W)"), Qt::Key_W);
  addBtn(g, 1, 0, fa("ضربه‌ی سبک  (A)"), Qt::Key_A);
  addBtn(g, 1, 1, fa("ضربه‌ی شدید  (Z)"), Qt::Key_Z);
  addBtn(g, 2, 0, fa("پرت کردن به هوا  (X)"), Qt::Key_X);
  addBtn(g, 2, 1, fa("انداختن  (D)"), Qt::Key_D);
  addBtn(g, 3, 0, fa("کج کردن ◄ چپ  (,)"), Qt::Key_Comma);
  addBtn(g, 3, 1, fa("کج کردن راست ►  (.)"), Qt::Key_Period);
  addBtn(g, 4, 0, fa("صاف کردن  (/)"), Qt::Key_Slash);
  addBtn(g, 4, 1, fa("وارونه / برگرداندن  (V)"), Qt::Key_V);

  g = group("دنیای اطراف");
  addBtn(g, 0, 0, fa("آدم بیاد / بره  (P)"), Qt::Key_P);
  addBtn(g, 0, 1, fa("رو به دوربین / پشت  (F)"), Qt::Key_F);
  addBtn(g, 1, 0, fa("◄ آدم به چپ"), Qt::Key_Left);
  addBtn(g, 1, 1, fa("آدم به راست ►"), Qt::Key_Right);
  addBtn(g, 2, 0, fa("چراغ اتاق  (L)"), Qt::Key_L);
  addBtn(g, 2, 1, fa("آهنگ  (M)"), Qt::Key_M);
  addBtn(g, 3, 0, fa("صحبت آدم‌ها  (N)"), Qt::Key_N);
  addBtn(g, 3, 1, fa("صدای بلند / دست  (J)"), Qt::Key_J);
  addBtn(g, 4, 0, fa("سرگرمی خودش  (O)"), Qt::Key_O);
  addBtn(g, 4, 1, fa("سکسکه  (G)"), Qt::Key_G);
  addBtn(g, 5, 0, fa("غذا  (E)"), Qt::Key_E);
  addBtn(g, 5, 1, fa("حمام  (R)"), Qt::Key_R);
  addBtn(g, 6, 0, fa("خیلی نزدیک  (S)"), Qt::Key_S);
  addBtn(g, 6, 1, fa("قایم‌باشک: دست روی دوربین  (9)"), Qt::Key_9);
  addBtn(g, 8, 0, fa("تشخیص صورت روشن/خاموش  (6)"), Qt::Key_6);
  addBtn(g, 7, 0, fa("کج کردن سر  (7)"), Qt::Key_7);
  addBtn(g, 7, 1, fa("لبخند  (8)"), Qt::Key_8);
  addBtn(g, 8, 1, fa("جشن تولد  (1)"), Qt::Key_1);
  addBtn(g, 9, 0, fa("فوت روی میکروفون  (2)"), Qt::Key_2);

  g = group("فرمان صوتی (آپدیت ۲۴ و ۲۵): «Hey Ivy» + فرمان");
  addBtn(g, 0, 0, fa("«Hey Ivy» فقط  (`)"), Qt::Key_QuoteLeft);
  {
    auto* b = new QPushButton(fa("…و نفهمید"), panel);
    b->setFocusPolicy(Qt::NoFocus);
    connect(b, &QPushButton::clicked, this, [this]() { voice(-1, true); });
    g->addWidget(b, 0, 1);
    for (int c = 0; c < static_cast<int>(VoiceCommand::Count); ++c) {
      auto* cb = new QPushButton(QString::fromUtf8(voiceCommandName(static_cast<VoiceCommand>(c))), panel);
      cb->setFocusPolicy(Qt::NoFocus);
      connect(cb, &QPushButton::clicked, this, [this, c]() { voice(c); });
      g->addWidget(cb, 1 + c / 2, c % 2);
    }
  }

  g = group("زمان");
  addBtn(g, 0, 0, fa("شب ۲۲:۵۵  (T)"), Qt::Key_T);
  addBtn(g, 0, 1, fa("صبح ۰۵:۵۵  (Y)"), Qt::Key_Y);
  addBtn(g, 1, 0, fa("ظهر  (U)"), Qt::Key_U);
  addBtn(g, 2, 0, fa("سرعت کمتر  ([)"), Qt::Key_BracketLeft);
  addBtn(g, 2, 1, fa("سرعت بیشتر  (])"), Qt::Key_BracketRight);

  g = group("بررسی و ابزار");
  auto* selfBtn = new QPushButton(fa("تست خودکار همه‌ی قابلیت‌ها (حدود ۱٫۵ دقیقه)"), panel);
  selfBtn->setFocusPolicy(Qt::NoFocus);
  selfBtn->setStyleSheet(QStringLiteral("font-weight: bold; padding: 6px;"));
  connect(selfBtn, &QPushButton::clicked, this, [this]() { startSelfTest(false); });
  g->addWidget(selfBtn, 0, 0, 1, 2);
  auto* introBtn = new QPushButton(fa("انیمیشن تولد — Hello World  (I)"), panel);
  introBtn->setFocusPolicy(Qt::NoFocus);
  connect(introBtn, &QPushButton::clicked, this, [this]() { doAction(Qt::Key_I); });
  g->addWidget(introBtn, 2, 0, 1, 2);
  auto* resetBtn = new QPushButton(fa("پاک کردن حافظه‌ی ربات"), panel);
  resetBtn->setFocusPolicy(Qt::NoFocus);
  connect(resetBtn, &QPushButton::clicked, this, [this]() {
    robot_.restoreState(PersistentState());
    saveMemory();
    robot_.askBirthdayIfUnknown();
    hint_->setText(fa("حافظه پاک شد. ربات از اول با تو آشنا می‌شود."));
  });
  g->addWidget(resetBtn, 1, 0, 1, 2);

  testLog_ = new QPlainTextEdit(panel);
  testLog_->setReadOnly(true);
  testLog_->setFocusPolicy(Qt::NoFocus);
  testLog_->setLayoutDirection(Qt::RightToLeft);
  testLog_->setMinimumHeight(190);
  testLog_->setPlaceholderText(fa("نتیجه‌ی تست خودکار اینجا می‌آید (✓ درست، ✗ مشکل)."));
  pv->addWidget(testLog_);
  auto* statTitle = new QLabel(fa("وضعیت لحظه‌ای ربات (برای کنجکاوها):"), panel);
  statTitle->setLayoutDirection(Qt::RightToLeft);
  statTitle->setStyleSheet(QStringLiteral("font-weight: bold; margin-top: 8px;"));
  pv->addWidget(statTitle);
  pv->addWidget(status_);
  pv->addStretch(1);

  auto* scroll = new QScrollArea(this);
  scroll->setWidget(panel);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setMinimumWidth(430);
  scroll->setFocusPolicy(Qt::NoFocus);

  auto* root = new QHBoxLayout(this);
  root->addLayout(left, 3);
  root->addWidget(scroll, 2);

  connect(camView_, &CameraView::personDragged, this, [this](float x, float y) {
    personX_ = x;
    personY_ = y;
    personTargetX_ = kNotWalking;
    walkingOut_ = false;
    personVisible_ = true;
  });
}

void SimWindow::setTimeOfDay(int hour, int minute) { secOfDay_ = hour * 3600.0 + minute * 60.0; }

void SimWindow::setSpeedIndex(int i) { speedIdx_ = i < 0 ? 0 : (i >= kSpeedCount ? kSpeedCount - 1 : i); }

void SimWindow::scheduleScreenshot(const QString& path, int afterMs) {
  QTimer::singleShot(afterMs, this, [this, path]() {
    grab().save(path);
    QApplication::quit();
  });
}

// ----------------------------------------------------------------- memory --
// The robot's long-term memory (affection, days lived...) survives restarts,
// like the NVS flash on the real robot.
void SimWindow::loadMemory() {
  QSettings st(QStringLiteral("DeskRobot"), QStringLiteral("Simulator"));
  const QByteArray blob = st.value(QStringLiteral("memory")).toByteArray();
  PersistentState s;
  if (PersistentState::load(blob.constData(), static_cast<size_t>(blob.size()), s)) {  // (older, shorter saves too)
    robot_.restoreState(s);
  } else {
    robot_.playIntro(simNow_);  // first run ever: the robot is born ("hello, world")
    saveMemory();
  }
  robot_.askBirthdayIfUnknown();  // update 38: "BIRTHDAY?" once (after the birth animation)
}

void SimWindow::saveMemory() {
  if (selfTesting()) return;  // the test must not leave traces in the robot's memory
  const PersistentState s = robot_.persistentState();
  QSettings st(QStringLiteral("DeskRobot"), QStringLiteral("Simulator"));
  st.setValue(QStringLiteral("memory"), QByteArray(reinterpret_cast<const char*>(&s), sizeof(s)));
  robot_.markStateSaved();
}

void SimWindow::closeEvent(QCloseEvent* e) {
  saveMemory();
  QWidget::closeEvent(e);
}

// ------------------------------------------------------------------ input --
// What the robot's recogniser sends: its name at once, the command (or "didn't understand")
// a moment later, as when someone speaks.
void SimWindow::voice(int cmd, bool unheard) {
  robot_.postEvent(makeEvent(EventType::VoiceWake, simNow_));
  if (cmd < 0 && !unheard) return;
  QTimer::singleShot(1500, this, [this, cmd, unheard]() {
    if (unheard) robot_.postEvent(makeEvent(EventType::VoiceUnheard, simNow_));
    else robot_.postEvent(makeEvent(EventType::VoiceCommand, simNow_, static_cast<float>(cmd), 0.4f));
  });
}

bool SimWindow::doAction(int key) {
  switch (key) {
    case Qt::Key_H: headKey_ = true; break;
    case Qt::Key_B: backKey_ = true; break;
    case Qt::Key_Q: gesture_ = ImuGesture::GentleShake; gestureSample_ = 0; break;
    case Qt::Key_W: gesture_ = ImuGesture::StrongShake; gestureSample_ = 0; break;
    case Qt::Key_A: gesture_ = ImuGesture::LightHit; gestureSample_ = 0; break;
    case Qt::Key_Z: gesture_ = ImuGesture::StrongHit; gestureSample_ = 0; break;
    case Qt::Key_X: gesture_ = ImuGesture::Toss; gestureSample_ = 0; break;
    case Qt::Key_D: gesture_ = ImuGesture::Drop; gestureSample_ = 0; break;
    case Qt::Key_Comma: rollTarget_ -= 15.0f; break;
    case Qt::Key_Period: rollTarget_ += 15.0f; break;
    case Qt::Key_Slash: rollTarget_ = 0.0f; break;
    case Qt::Key_V: upsideDown_ = !upsideDown_; break;
    case Qt::Key_F: facing_ = !facing_; break;
    case Qt::Key_9: hiding_ = !hiding_; break;
    case Qt::Key_6: facesOn_ = !facesOn_; break;
    case Qt::Key_7: headTilt_ = headTilt_ == 0 ? 1 : (headTilt_ == 1 ? -1 : 0); break;
    case Qt::Key_8: smiling_ = !smiling_; break;
    case Qt::Key_QuoteLeft: voice(-1); break;
    case Qt::Key_S:
      close_ = !close_;
      if (close_) personVisible_ = true;
      break;
    case Qt::Key_P:
      // Update 23: people walk in from the side and walk out of the side (they don't pop up or
      // vanish) — so the robot can see them come and go.
      if (!personVisible_ || walkingOut_) {
        if (!personVisible_) {
          personX_ = nextSpawnOnViewRight_ ? -30.0f : 190.0f;  // image coordinates: left of the image = right of the mirror view
          personY_ = 70.0f;
        }
        personVisible_ = true;
        walkingOut_ = false;
        personTargetX_ = nextSpawnOnViewRight_ ? 40.0f : 120.0f;
        nextSpawnOnViewRight_ = !nextSpawnOnViewRight_;
      } else {
        walkingOut_ = true;  // out of the nearer side
        personTargetX_ = personX_ < 80.0f ? -30.0f : 190.0f;
      }
      break;
    // The preview is a mirror: "right" on screen is the left of the raw image.
    case Qt::Key_Left: personX_ += 8; break;
    case Qt::Key_Right: personX_ -= 8; break;
    case Qt::Key_Up: personY_ -= 6; break;
    case Qt::Key_Down: personY_ += 6; break;
    case Qt::Key_L: roomLight_ = !roomLight_; break;
    case Qt::Key_K: ldrAvailable_ = !ldrAvailable_; break;
    case Qt::Key_M: musicPlaying_ = !musicPlaying_; break;
    case Qt::Key_N: speechPlaying_ = !speechPlaying_; break;
    case Qt::Key_Minus: batteryV_ -= 0.05f; break;
    case Qt::Key_Equal: case Qt::Key_Plus: batteryV_ += 0.05f; break;
    case Qt::Key_BracketLeft: setSpeedIndex(speedIdx_ - 1); break;
    case Qt::Key_BracketRight: setSpeedIndex(speedIdx_ + 1); break;
    case Qt::Key_T: setTimeOfDay(22, 55); break;
    case Qt::Key_Y: setTimeOfDay(5, 55); break;
    case Qt::Key_U: setTimeOfDay(12, 0); break;
    case Qt::Key_C: oled_->toggleColor(); break;
    case Qt::Key_I: robot_.playIntro(simNow_); break;
    case Qt::Key_1: robot_.startParty(simNow_); break;
    case Qt::Key_2: blowLeftMs_ = 900; break;
    case Qt::Key_O: robot_.behavior().debugStartSolo(simNow_); break;
    case Qt::Key_G: robot_.behavior().debugHiccups(simNow_); break;
    case Qt::Key_E: robot_.behavior().debugStartMeal(simNow_); break;
    case Qt::Key_R: robot_.behavior().debugStartBath(simNow_); break;
    case Qt::Key_J: robot_.postEvent(makeEvent(EventType::LoudSound, simNow_, 1.0f)); break;
    default: return false;
  }
  rollTarget_ = rollTarget_ < -60.0f ? -60.0f : (rollTarget_ > 60.0f ? 60.0f : rollTarget_);
  if (!walking()) personX_ = personX_ < 10 ? 10 : (personX_ > 150 ? 150 : personX_);
  personY_ = personY_ < 30 ? 30 : (personY_ > 110 ? 110 : personY_);
  batteryV_ = batteryV_ < 3.0f ? 3.0f : (batteryV_ > 4.2f ? 4.2f : batteryV_);
  const QString h = hintFor(key);
  if (!h.isEmpty() && !selfTesting()) hint_->setText(h);
  return true;
}

void SimWindow::releaseAction(int key) {
  if (key == Qt::Key_H) headKey_ = false;
  else if (key == Qt::Key_B) backKey_ = false;
}

void SimWindow::keyPressEvent(QKeyEvent* e) {
  if (e->isAutoRepeat()) return;
  if (!doAction(e->key())) QWidget::keyPressEvent(e);
}

void SimWindow::keyReleaseEvent(QKeyEvent* e) {
  if (e->isAutoRepeat()) return;
  if (e->key() == Qt::Key_H || e->key() == Qt::Key_B) releaseAction(e->key());
  else QWidget::keyReleaseEvent(e);
}

// ------------------------------------------------------------------- loop --
void SimWindow::onTick() {
  const qint64 real = clock_.elapsed();
  double realDt = static_cast<double>(real - lastReal_);
  lastReal_ = real;
  if (realDt > 100.0) realDt = 100.0;
  const double speed = kSpeeds[speedIdx_];
  const double simDt = realDt * speed;

  if (walking()) {  // walk at ~80 px/s
    const float step = static_cast<float>(80.0 * realDt / 1000.0);
    if (std::fabs(personTargetX_ - personX_) <= step) {
      personX_ = personTargetX_;
      personTargetX_ = kNotWalking;
      if (walkingOut_) {  // out of the picture: gone
        walkingOut_ = false;
        personVisible_ = false;
        personX_ = 80.0f;
      }
    } else {
      personX_ += personTargetX_ > personX_ ? step : -step;
    }
  }

  // Robot logic in sub-steps (≤ 50 per real tick).
  const double sub = simDt / 50.0 > 10.0 ? simDt / 50.0 : 10.0;
  for (double done = 0.0; done < simDt; done += sub) {
    const double step = (simDt - done) < sub ? (simDt - done) : sub;
    simNow_ += static_cast<uint32_t>(step);
    secOfDay_ += step / 1000.0;
    if (secOfDay_ >= 86400.0) {
      secOfDay_ -= 86400.0;
      ++simDay_;
    }
    robot_.setCalendarDay(static_cast<uint16_t>(simDay_));
    while (!script_.empty() && static_cast<int32_t>(simNow_ - script_.front()[0]) >= 0) {
      headKey_ = script_.front()[1] != 0;
      backKey_ = script_.front()[2] != 0;
      script_.erase(script_.begin());
    }
    robot_.setTouch(headKey_, backKey_);
    robot_.setLight(roomLight_ ? 0.8f : 0.05f, ldrAvailable_);
    robot_.setBatteryVoltage(batteryV_);
    Event ev[2];
    const int n = vision_.update(simNow_, ev, 2);
    for (int i = 0; i < n; ++i) robot_.postEvent(ev[i]);
    host_->step(simNow_, static_cast<uint32_t>(secOfDay_));
    int ch = 0, cm = 0;
    if (robot_.takeClockSet(ch, cm)) setTimeOfDay(ch, cm);  // set by touch (update 38)
  }

  // Sensors run on the real-time clock (sample rates are physical).
  feedImu(static_cast<int>(realDt / 5.0 + 0.5));
  feedMic(static_cast<int>(realDt * 16.0));
  camAccumMs_ += realDt;
  const PowerHints hints = robot_.powerHints();
  const double camPeriod = hints.cameraOn && hints.cameraFps > 0 ? 1000.0 / hints.cameraFps : 500.0;
  if (camAccumMs_ >= camPeriod) {
    camAccumMs_ = 0;
    feedCamera();
  }

  audio_->pump();
  oled_->setVibration(haptics_.duty());
  oled_->update();

  saveAccumMs_ += realDt;
  if (saveAccumMs_ >= 5000.0) {
    saveAccumMs_ = 0;
    if (robot_.stateDirty()) saveMemory();
  }

  panelAccumMs_ += realDt;
  if (panelAccumMs_ >= 100.0) {
    panelAccumMs_ = 0;
    refreshPanel();
  }
}

void SimWindow::feedImu(int samples) {
  for (int s = 0; s < samples; ++s) {
    // Turn towards the target at ~60°/s (a hand, not a teleport).
    const float stepDeg = 60.0f * 0.005f;
    if (rollDeg_ < rollTarget_) rollDeg_ = rollDeg_ + stepDeg > rollTarget_ ? rollTarget_ : rollDeg_ + stepDeg;
    else if (rollDeg_ > rollTarget_) rollDeg_ = rollDeg_ - stepDeg < rollTarget_ ? rollTarget_ : rollDeg_ - stepDeg;
    // Resting reading = "up" in the robot frame (x = robot's right). Lowering the screen's right
    // side = lowering the robot's LEFT side → "up" leans to the robot's right → ax > 0.
    const float roll = rollDeg_ * synth::kPi / 180.0f;
    const float baseX = upsideDown_ ? 0.0f : std::sin(roll);
    const float baseZ = upsideDown_ ? -1.0f : std::cos(roll);
    float ax = baseX + 0.01f * rng_.sym(), ay = 0.01f * rng_.sym(), az = baseZ + 0.01f * rng_.sym();
    const float tt = gestureSample_ * 0.005f;
    switch (gesture_) {
      case ImuGesture::GentleShake: ax += 0.8f * std::sin(2.0f * synth::kPi * 4.0f * tt); break;
      case ImuGesture::StrongShake: ax += 1.6f * std::sin(2.0f * synth::kPi * 5.0f * tt); break;
      case ImuGesture::LightHit:
      case ImuGesture::StrongHit: {
        static const float shape[5] = {0.4f, 0.8f, 1.0f, 0.7f, 0.3f};
        const float g = gesture_ == ImuGesture::LightHit ? 2.2f : 4.5f;
        if (gestureSample_ < 5) ax += g * shape[gestureSample_];
        break;
      }
      case ImuGesture::Toss:  // push up 150 ms → fly 0.5 s → caught
        if (gestureSample_ < 30) az += 1.5f;
        else if (gestureSample_ < 130) { ax = 0.02f * rng_.sym(); ay = 0.02f * rng_.sym(); az = 0.02f * rng_.sym(); }
        else if (gestureSample_ < 133) az += 1.5f;
        break;
      case ImuGesture::Drop:  // fall 0.35 s → hits the desk
        if (gestureSample_ < 70) { ax = 0.02f * rng_.sym(); ay = 0.02f * rng_.sym(); az = 0.02f * rng_.sym(); }
        else if (gestureSample_ < 73) az += 2.5f;
        break;
      default: break;
    }
    if (gesture_ != ImuGesture::None) {
      int len = 300;
      if (gesture_ == ImuGesture::LightHit || gesture_ == ImuGesture::StrongHit) len = 5;
      if (gesture_ == ImuGesture::Toss) len = 140;
      if (gesture_ == ImuGesture::Drop) len = 80;
      if (++gestureSample_ >= len) gesture_ = ImuGesture::None;
    }
    // The vibration motor really shakes the IMU → this is what the mask is for.
    const float vib = haptics_.duty() / 255.0f * 0.25f;
    ax += vib * rng_.sym();
    ay += vib * rng_.sym();
    imu_.setMotorActive(robot_.imuMasked(simNow_), simNow_);
    // Everything above is in the robot's frame; the robot reads a real IMU, mounted as Config.h
    // says (update 23: on the real board its x points to the robot's left).
    float raw[3] = {0.0f, 0.0f, 0.0f};
    raw[cfg::kImuRightAxis] = ax * cfg::kImuRightSign;
    raw[cfg::kImuForwardAxis] = ay * cfg::kImuForwardSign;
    raw[cfg::kImuUpAxis] = az * cfg::kImuUpSign;
    Event ev[4];
    const int n = imu_.push(raw[0], raw[1], raw[2], simNow_, ev, 4);
    for (int i = 0; i < n; ++i) robot_.postEvent(ev[i]);
  }
  // Gravity direction → robot (gravity eyes, upside-down detection).
  float gx, gy, gz, rx, ry, rz;
  imu_.gravity(gx, gy, gz);
  imuToRobotFrame(gx, gy, gz, rx, ry, rz);
  robot_.setGravity(rx, ry, rz);
}

void SimWindow::feedMic(int samples) {
  const PowerHints hints = robot_.powerHints();
  if (!hints.micOn || samples <= 0) {
    if (!hints.micOn) music_.reset();
    return;
  }
  if (static_cast<int32_t>(robot_.micMuteUntil() - simNow_) > 0) music_.muteUntil(robot_.micMuteUntil());
  static int16_t a[4096], b[4096];
  if (samples > 4096) samples = 4096;
  roomNoise_.render(a, samples);
  if (musicPlaying_) {
    musicSrc_.render(b, samples);
    for (int i = 0; i < samples; ++i) a[i] = static_cast<int16_t>(a[i] + b[i]);
  }
  if (speechPlaying_) {
    speechSrc_.render(b, samples);
    for (int i = 0; i < samples; ++i) a[i] = static_cast<int16_t>(a[i] + b[i]);
  }
  if (blowLeftMs_ > 0) {  // breath on the microphone: loud, rough noise
    for (int i = 0; i < samples; ++i) {
      const int v = a[i] + static_cast<int>(11000.0f * rng_.sym());
      a[i] = static_cast<int16_t>(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
    }
    blowLeftMs_ -= samples / 16;
  }
  Event ev[8];  // several frames per call: MusicStarted / MusicTempo / LoudSound
  const int n = music_.push(a, static_cast<size_t>(samples), simNow_, ev, 8);
  for (int i = 0; i < n; ++i) robot_.postEvent(ev[i]);
  // the birthday candles: it learns the room's level all the time (not its own sounds), and
  // listens for a blow only while they wait for one
  if (static_cast<int32_t>(robot_.micMuteUntil() - simNow_) <= 0 &&
      blow_.push(a, static_cast<size_t>(samples), simNow_, robot_.partyWantsBlow(simNow_)))
    robot_.postEvent(makeEvent(EventType::Blow, simNow_));
}

void SimWindow::feedCamera() {
  const PowerHints hints = robot_.powerHints();
  scene_.render(camImg_, personVisible_, personX_, personY_, roomLight_ ? 1.0f : 0.3f);
  if (hiding_) {  // peekaboo: a hand on the camera — nearly dark, a little skin-light leaking through
    for (int i = 0; i < 160 * 120; ++i) camImg_[i] = static_cast<uint8_t>(camImg_[i] / 9 + 3);
  }
  vision_.setRoomLight(ldrAvailable_ ? (roomLight_ ? 0.8f : 0.05f) : -1.0f);
  if (!hints.cameraOn) {
    vision_.reset();
    static const uint8_t empty[40 * 30] = {};
    camView_->setImage(camImg_, empty, false);
    return;
  }
  Event ev[8];
  int n = vision_.processFrame(camImg_, simNow_, imu_.moving(simNow_), ev, 8);
  for (int i = 0; i < n; ++i) robot_.postEvent(ev[i]);
  camView_->setImage(camImg_, vision_.changedMask(), true);

  // Face: on the robot the camera's face detector finds it; here we know where the head is.
  const bool face = facesOn_ && personVisible_ && facing_ && !hiding_;
  const float headX = personX_, headY = personY_ - 22.0f;
  camView_->setFaceBox(face, headX, headY, 13.0f);
  FaceObs o;
  o.cx = headX / 160.0f * 2.0f - 1.0f;
  o.cy = headY / 120.0f * 2.0f - 1.0f;
  o.size = close_ ? 0.9f : 0.16f;  // very close: the face fills the picture
  o.score = 1.0f;
  // the face's 5 points (update 19): eyes, nose, mouth corners — tilted / smiling on request
  {
    const float a = headTilt_ * 20.0f * 3.14159265f / 180.0f;  // + = the image-left eye lower
    const float w = smiling_ ? 1.35f : 1.0f;
    const float px[5] = {-4.5f, -3.0f * w, 0.0f, 4.5f, 3.0f * w};
    const float py[5] = {-2.0f, 6.0f, 2.0f, -2.0f, 6.0f};
    o.marks = true;
    for (int i = 0; i < 5; ++i) {
      const float x = headX + px[i] * std::cos(a) + py[i] * std::sin(a);
      const float y = headY - px[i] * std::sin(a) + py[i] * std::cos(a);
      o.mx[i] = x / 160.0f * 2.0f - 1.0f;
      o.my[i] = y / 120.0f * 2.0f - 1.0f;
    }
  }
  n = vision_.onFaces(&o, face ? 1 : 0, simNow_, ev, 8);
  for (int i = 0; i < n; ++i) robot_.postEvent(ev[i]);
}

// ------------------------------------------------------------------ panel --
QString SimWindow::bar(float v, float lo, float hi) const {
  const int n = static_cast<int>((v - lo) / (hi - lo) * 20.0f + 0.5f);
  QString s;
  for (int i = 0; i < 20; ++i) s += i < n ? QChar(0x2588) : QChar(0x00B7);
  return s;
}

// Event names in the robot's log → plain Persian, for the big "what just happened" line.
QString SimWindow::persianEvent(const QString& t) const {
  struct M { const char* key; const char* text; };
  static const M table[] = {
      {"Tossed", "پرت شد به هوا!"},          {"Dropped", "افتاد!"},
      {"Landed", "فرود آمد / گرفته شد"},      {"UpsideDown", "وارونه شد"},
      {"Upright", "دوباره صاف شد"},          {"GentleShake", "تکان آرام خورد"},
      {"StrongShake", "تکان شدید خورد"},      {"LightHit", "ضربه‌ی سبک خورد"},
      {"StrongHit", "ضربه‌ی شدید خورد"},      {"PersonAppeared", "یک آدم ظاهر شد"},
      {"PersonLeft", "آدم رفت"},             {"MusicStarted", "موسیقی شروع شد"},
      {"MusicStopped", "موسیقی تمام شد"},    {"TimerFinished", "تایمر تمام شد"},
      {"VoiceWake", "«Hey Ivy» — گوش می‌دهد"}, {"VoiceUnheard", "فرمان را نفهمید"},
      {"gesture HeadTap", "لمس سر"},         {"gesture Pet", "ناز کردن"},
      {"gesture BackTap", "لمس پشت"},        {"gesture HeadHold", "نگه داشتن سر"},
      {"-> SLEEP", "خوابید"},                {"-> IDLE", "بیدار شد"},
      {"-> DROWSY_SLEEP", "خواب‌آلود شد"},
      {"new day", "روز جدید"},               {"boot", "روشن شد"},
  };
  for (const M& m : table)
    if (t.contains(QLatin1String(m.key))) return fa(m.text);
  return t;
}

float SimWindow::eyeCentroidX() const {
  long sx = 0, n = 0;
  for (int y = 0; y < 48; ++y)
    for (int x = 0; x < 128; ++x)
      if (display_.pixel(x, y)) { sx += x; ++n; }
  return n > 0 ? static_cast<float>(sx) / n : 64.0f;
}

void SimWindow::refreshPanel() {
  const RobotStatus s = robot_.status();
  const PowerHints p = robot_.powerHints();
  const MusicFeatures& mf = music_.features();
  QString html;
  html += QStringLiteral("<h3 style='margin:0'>%1:%2:%3 %4 &nbsp; x%5</h3>")
              .arg(s.hour, 2, 10, QChar('0'))
              .arg(s.minute, 2, 10, QChar('0'))
              .arg(s.second, 2, 10, QChar('0'))
              .arg(s.night ? QStringLiteral("night") : QStringLiteral("day"))
              .arg(kSpeeds[speedIdx_]);
  html += QStringLiteral("<b>state</b> %1<br><b>face</b> %2 &nbsp; <b>reaction</b> %3<br>")
              .arg(activityName(s.activity), expressionName(s.expression), reactionName(s.reaction));
  if (s.gazing) {
    html += QStringLiteral("<b>looking at</b> x=%1 y=%2 &nbsp;(%3)<br>")
                .arg(s.gazeX, 0, 'f', 2).arg(s.gazeY, 0, 'f', 2)
                .arg(s.gazeX > 0.15f ? QStringLiteral("screen RIGHT") : (s.gazeX < -0.15f ? QStringLiteral("screen LEFT") : QStringLiteral("centre")));
  } else {
    html += QStringLiteral("<b>looking at</b> nothing (free)<br>");
  }
  html += QStringLiteral("<br><b>valence</b> %1 %2<br>").arg(bar(s.valence, -1, 1)).arg(s.valence, 5, 'f', 2);
  html += QStringLiteral("<b>arousal</b> %1 %2<br>").arg(bar(s.arousal, 0, 1)).arg(s.arousal, 5, 'f', 2);
  html += QStringLiteral("<b>energy&nbsp;</b> %1 %2<br>").arg(bar(s.energy, 0, 1)).arg(s.energy, 5, 'f', 2);
  html += QStringLiteral("<b>affection</b> %1 %2 &nbsp; day %3%4<br>")
              .arg(bar(s.affection, 0, 1)).arg(s.affection, 4, 'f', 2).arg(s.dayIndex)
              .arg(s.lonely ? QStringLiteral(" &nbsp;<b>LONELY</b>") : QString());
  QString tilt = QStringLiteral("level");
  if (rollDeg_ > 1.0f) tilt = QStringLiteral("screen-RIGHT side down %1°").arg(rollDeg_, 0, 'f', 0);
  else if (rollDeg_ < -1.0f) tilt = QStringLiteral("screen-LEFT side down %1°").arg(-rollDeg_, 0, 'f', 0);
  html += QStringLiteral("<b>tilt</b> %1 %2<br>").arg(tilt).arg(s.upsideDown ? QStringLiteral("<b>UPSIDE DOWN</b>") : QString());
  html += QStringLiteral("<br><b>sleep time?</b> %1<br>").arg(s.sleepTime ? "yes" : "no");
  html += QStringLiteral("<b>touch</b> head=%1 back=%2<br>").arg(s.headTouched ? "ON" : "-", s.backTouched ? "ON" : "-");
  const char* uiName = "face";
  switch (s.uiMode) {
    case UiMode::Face: uiName = "face"; break;
    case UiMode::Clock: uiName = "clock"; break;
    case UiMode::TimerSetup: uiName = "timer setup"; break;
    case UiMode::Stopwatch: uiName = "stopwatch"; break;
    case UiMode::Dice: uiName = "dice"; break;
    case UiMode::CoinFlip: uiName = "coin flip"; break;
    case UiMode::Birthday: uiName = "birthday"; break;
    case UiMode::BirthdayAsk: uiName = "BIRTHDAY?"; break;
  }
  html += QStringLiteral("<b>ui</b> %1 &nbsp; <b>timer</b> %2")
              .arg(uiName, timerStateName(s.timerState));
  if (s.timerState == TimerState::Running)
    html += QStringLiteral(" %1:%2").arg(s.timerRemainingMs / 60000).arg((s.timerRemainingMs / 1000) % 60, 2, 10, QChar('0'));
  if (s.timerState == TimerState::Setup) html += QStringLiteral(" %1 min").arg(s.setupMinutes);
  html += QStringLiteral("<br><br><b>light</b> %1 %2 (LDR %3)<br>")
              .arg(s.lightLevel, 4, 'f', 2)
              .arg(s.dark ? "dark" : "bright", s.lightAvailable ? "on" : "off");
  html += QStringLiteral("<b>battery</b> %1 V %2<br>").arg(s.batteryVolts, 4, 'f', 2).arg(batteryStateName(s.battery));
  html += QStringLiteral("<b>person</b> %1%2 &nbsp; <b>music</b> %3<br>")
              .arg(s.personPresent ? "present" : "-")
              .arg(personVisible_ ? (facing_ ? QStringLiteral(" (face)") : QStringLiteral(" (turned away)")) : QString())
              .arg(s.musicOn ? "ON" : "-");
  html += QStringLiteral("<br><b>music detector</b> (%1)<br>&nbsp;above room %2 dB (%3), steady %4, dips %5 dB"
                         "<br>&nbsp;notes %6 in tune %7 (%8/s) &nbsp;beat %9 reg %10 bands %11 bpm %12"
                         "<br>&nbsp;talking %13 &nbsp;evidence %14 s"
                         "<br>&nbsp;song %15 bpm &nbsp;drive %16 section %17 dB %18<br>")
              .arg(mf.mode == 1 ? QStringLiteral("by notes") : (mf.mode == 2 ? QStringLiteral("by beat") : QStringLiteral("-")))
              .arg(mf.excessDb, 0, 'f', 1).arg(mf.salient ? QStringLiteral("near") : QStringLiteral("far/quiet"))
              .arg(mf.sustain, 0, 'f', 2).arg(mf.dipDb, 0, 'f', 1)
              .arg(mf.tonal, 0, 'f', 2).arg(mf.inTune, 0, 'f', 2).arg(mf.noteBirths, 0, 'f', 0)
              .arg(mf.periodicity, 0, 'f', 2).arg(mf.regularity, 0, 'f', 2).arg(mf.beatBands).arg(mf.bpm, 0, 'f', 0)
              .arg(mf.speech ? QStringLiteral("yes") : QStringLiteral("no")).arg(mf.evidence, 0, 'f', 1)
              .arg(mf.songBpm, 0, 'f', 0).arg(mf.drive, 0, 'f', 2).arg(mf.sectionDb, 0, 'f', 1)
              .arg(mf.hype ? QStringLiteral("<b>HIGH POINT</b>") : QStringLiteral("-"));
  html += QStringLiteral("<b>imu</b> rms %1 active %2<br>")
              .arg(imu_.debug().rms, 0, 'f', 2).arg(imu_.debug().activeFrac, 0, 'f', 2);
  html += QStringLiteral("<br><b>power</b> camera %1 mic %2 contrast %3<br>&nbsp;cpuLow %4 lightSleep %5 deepSleep %6<br>")
              .arg(p.cameraOn ? QString::number(p.cameraFps) + "fps" : QStringLiteral("off"))
              .arg(p.micOn ? "on" : "off").arg(p.contrast)
              .arg(p.cpuLow ? "yes" : "no", p.lightSleep ? "yes" : "no", p.deepSleep ? "YES" : "no");
  html += QStringLiteral("<br><b>sound</b> %1 %2<br><b>vibration</b> %3")
              .arg(audio_->lastSound(), audio_->available() ? "" : "(no audio device: logged only)")
              .arg(haptics_.duty());
  status_->setText(html);

  const QString top = QString::fromUtf8(robot_.logLine(0));
  if (top != lastLogTop_) {
    lastLogTop_ = top;
    QString text;
    for (int i = robot_.logCount() - 1; i >= 0; --i) text += QString::fromUtf8(robot_.logLine(i)) + '\n';
    log_->setPlainText(text);
    log_->moveCursor(QTextCursor::End);
    // Big plain-language line: skip "sound ..." lines, show the latest real event.
    for (int i = 0; i < robot_.logCount(); ++i) {
      const QString line = QString::fromUtf8(robot_.logLine(i));
      if (line.contains(QLatin1String(" sound ")) || line.contains(QLatin1String("BatteryOk"))) continue;
      lastEvent_->setText(fa("آخرین رویداد: ") + persianEvent(line.mid(9)));
      break;
    }
  }
}

// -------------------------------------------------------------- self test --
void SimWindow::testLine(const QString& text) {
  testLog_->appendPlainText(text);
  std::printf("%s\n", text.toUtf8().constData());
  std::fflush(stdout);
}

void SimWindow::resetWorld() {
  personVisible_ = false;
  personTargetX_ = kNotWalking;
  walkingOut_ = false;
  facing_ = true;
  close_ = false;
  hiding_ = false;
  facesOn_ = false;
  smiling_ = false;
  headTilt_ = 0;
  headKey_ = backKey_ = false;
  script_.clear();
  gesture_ = ImuGesture::None;
  rollTarget_ = 0.0f;
  upsideDown_ = false;
  musicPlaying_ = speechPlaying_ = false;
  roomLight_ = true;
  ldrAvailable_ = true;
  batteryV_ = 3.95f;
  speedIdx_ = 0;
  setTimeOfDay(12, 0);
}

void SimWindow::buildScenarios() {
  scenarios_.clear();
  auto st = [this]() { return robot_.status(); };
  // NOTE: the list is copied into a std::vector — capturing a std::initializer_list in a lambda
  // would keep a pointer to a temporary array that is already gone when the check runs.
  auto reactionIs = [st](std::vector<ReactionKind> kinds) {
    return [st, kinds]() {
      const ReactionKind r = st().reaction;
      for (ReactionKind k : kinds)
        if (r == k) return true;
      return false;
    };
  };
  auto shift = [this]() { return eyeCentroidX() - baselineX_; };

  scenarios_.push_back({fa("لمس کوتاه سر"), [this]() {
                          doAction(Qt::Key_H);
                          QTimer::singleShot(100, this, [this]() { releaseAction(Qt::Key_H); });
                        },
                        {{fa("به لمس سر واکنش نشان می‌دهد"),
                          reactionIs({ReactionKind::Touch, ReactionKind::Greeting, ReactionKind::Annoyed}), 3000, {}}},
                        {}, {}});
  scenarios_.push_back({fa("ناز کردن (نگه داشتن پشت)"), [this]() {
                          doAction(Qt::Key_B);
                          QTimer::singleShot(1300, this, [this]() { releaseAction(Qt::Key_B); });
                        },
                        {{fa("با ناز کردن خوشحال می‌شود"),
                          reactionIs({ReactionKind::Pet, ReactionKind::Greeting}), 3500, {}}},
                        {}, {}});
  scenarios_.push_back({fa("تکان آرام"), [this]() { doAction(Qt::Key_Q); },
                        {{fa("تکان آرام را می‌فهمد"), reactionIs({ReactionKind::GentleShake}), 3500, {}}}, {}, {}});
  scenarios_.push_back({fa("تکان شدید"), [this]() { doAction(Qt::Key_W); },
                        {{fa("تکان شدید را می‌فهمد (سرگیجه)"), reactionIs({ReactionKind::StrongShake}), 3500, {}}}, {}, {}});
  scenarios_.push_back({fa("ضربه‌ی سبک"), [this]() { doAction(Qt::Key_A); },
                        {{fa("ضربه‌ی سبک را می‌فهمد"), reactionIs({ReactionKind::LightHit}), 2500, {}}}, {}, {}});
  scenarios_.push_back({fa("ضربه‌ی شدید"), [this]() { doAction(Qt::Key_Z); },
                        {{fa("ضربه‌ی شدید را می‌فهمد (عصبانی)"), reactionIs({ReactionKind::StrongHit}), 2500, {}}}, {}, {}});
  scenarios_.push_back({fa("پرت کردن به هوا"), [this]() { doAction(Qt::Key_X); },
                        {{fa("وسط هوا: چهره‌ی «ویی!»"), [st]() { return st().expression == Expression::Whee; }, 2000, {}},
                         {fa("بعد از گرفتن: واکنش فرود"), reactionIs({ReactionKind::Landing}), 3000, {}}}, {}, {}});
  scenarios_.push_back({fa("انداختن (بدون هل اولیه)"), [this]() { doAction(Qt::Key_D); },
                        {{fa("موقع افتادن: ترسیده"), [st]() { return st().expression == Expression::Scared; }, 2000, {}},
                         {fa("بعد از خوردن به میز: ناراحت"),
                          [st]() { return st().reaction == ReactionKind::Landing && st().expression == Expression::Sad; }, 3000, {}}},
                        {}, {}});
  scenarios_.push_back({fa("کج کردن آرام (سمت راست صفحه پایین)"),
                        [this]() { doAction(Qt::Key_Period); doAction(Qt::Key_Period); doAction(Qt::Key_Period); },
                        {{fa("چشم‌ها به سمت پایین‌تر سُر می‌خورند"), [shift]() { return shift() > 4.0f; }, 3500, {}},
                         {fa("و تا ۱٫۵ ثانیه بعد هیچ تکان یا ضربه‌ی اشتباهی حساب نشد"),
                          [this]() { return phaseElapsed() >= 1500; }, 2500, {}}},
                        [reactionIs]() {
                          return reactionIs({ReactionKind::GentleShake, ReactionKind::StrongShake, ReactionKind::LightHit,
                                             ReactionKind::StrongHit, ReactionKind::Toss, ReactionKind::Drop})();
                        },
                        fa("کج کردن اشتباهاً تکان/ضربه/پرتاب حساب شد")});
  scenarios_.push_back({fa("کج کردن به سمت دیگر"),
                        [this]() { doAction(Qt::Key_Comma); doAction(Qt::Key_Comma); doAction(Qt::Key_Comma); },
                        {{fa("چشم‌ها به سمت چپ سُر می‌خورند"), [shift]() { return shift() < -4.0f; }, 3500, {}}}, {}, {}});
  scenarios_.push_back({fa("وارونه شدن"), [this]() { doAction(Qt::Key_V); },
                        {{fa("وارونه بودن را می‌فهمد"), [st]() { return st().upsideDown; }, 3500, {}},
                         {fa("اعتراض می‌کند (گیج)"), reactionIs({ReactionKind::UpsideDown}), 2000, {}},
                         {fa("برگردانده می‌شود: دیگر وارونه نیست"), [st]() { return !st().upsideDown; }, 4000,
                          [this]() { doAction(Qt::Key_V); }},
                         {fa("نفس راحت می‌کشد"), reactionIs({ReactionKind::Relief}), 2000, {}}},
                        {}, {}});
  scenarios_.push_back({fa("دنبال کردن حرکت (بدون تشخیص صورت، مثل ربات)"),
                        [this]() { personVisible_ = true; facing_ = false; personX_ = 40.0f; personY_ = 70.0f; },
                        {{fa("کسی سمت راستِ پیش‌نمایش آمد ← چشم‌ها به راست می‌روند"),
                          [st, shift]() { return st().gazing && st().gazeX > 0.3f && shift() > 4.0f; }, 3500, {}},
                         {fa("به سمت چپ می‌رود ← چشم‌ها تمام راه دنبالش می‌کنند"),
                          [st, shift]() { return st().gazing && st().gazeX < -0.3f && shift() < -4.0f; }, 4500,
                          [this]() { personTargetX_ = 120.0f; }},
                         {fa("آرام می‌ایستد ← چند ثانیه بعد دیگر خیره نمی‌ماند"),
                          [st]() { return !st().gazing; }, 6000, {}},
                         {fa("دوباره راه می‌افتد (برمی‌گردد) ← دوباره نگاهش می‌کند"),
                          [st]() { return st().gazing && st().gazeX > 0.3f; }, 4500,
                          [this]() { personTargetX_ = 40.0f; }}},
                        {}, {}});
  scenarios_.push_back({fa("آمدن و رفتن"), [this]() { personVisible_ = false; },
                        {{fa("کسی از کنار وارد می‌شود ← نگاهش می‌کند"),
                          [this, st]() { return st().gazing && !walking(); }, 5000,
                          [this]() { doAction(Qt::Key_P); }},
                         {fa("از کنار بیرون می‌رود ← همان لحظه می‌فهمد که رفت (نه ۳ دقیقه بعد)"),
                          [st]() { return !st().personPresent; }, 6000, [this]() { doAction(Qt::Key_P); }},
                         {fa("برمی‌گردد ← دوباره متوجه می‌شود و نگاهش می‌کند"),
                          [st]() { return st().personPresent && st().gazing; }, 6000, [this]() { doAction(Qt::Key_P); }}},
                        {}, {}});
  scenarios_.push_back({fa("خیلی نزدیک (با تشخیص صورت)"),
                        [this]() { facesOn_ = true; personVisible_ = true; facing_ = true; personX_ = 80.0f; personY_ = 70.0f; },
                        {{fa("آدم جلوی دوربین است (هنوز فاصله‌ی معمولی)"),
                          [this]() { return robot_.behavior().face(simNow_).leanBackAt == 0; }, 1500, {}},
                         {fa("آدم خیلی نزدیک می‌شود ← ربات یک لحظه خودش را عقب می‌کشد"),
                          [this]() { return robot_.behavior().face(simNow_).leanBackAt != 0; }, 3000,
                          [this]() { close_ = true; }}},
                        {}, {}});
  scenarios_.push_back({fa("قایم‌باشک"),
                        [this]() { personVisible_ = true; facing_ = true; personX_ = 80.0f; personY_ = 70.0f; },
                        {{fa("آدم آرام جلوی دوربین نشسته"), [this]() { return phaseElapsed() >= 2500; }, 3500, {}},
                         {fa("دست روی دوربین ← منتظر می‌ماند (کنجکاو)"),
                          [this]() { return robot_.behavior().peekWaiting(); }, 3000, [this]() { hiding_ = true; }},
                         {fa("دست را برمی‌دارد ← می‌خندد"), reactionIs({ReactionKind::Peekaboo}), 3000,
                          [this]() { hiding_ = false; }}},
                        {}, {}});
  scenarios_.push_back({fa("تقلید صورت (با تشخیص صورت)"),
                        [this]() { facesOn_ = true; personVisible_ = true; facing_ = true; personX_ = 80.0f; personY_ = 70.0f; },
                        {{fa("اول صاف و معمولی نگاه می‌کند (ربات چهره‌ی معمولی‌اش را یاد می‌گیرد)"),
                          [this, t0 = std::make_shared<uint32_t>(0)]() {
                            if (*t0 == 0) *t0 = simNow_ ? simNow_ : 1;
                            return simNow_ - *t0 >= 2500;
                          }, 4000, {}},
                         {fa("سرش را کج می‌کند ← چشم‌ها مثل آینه کج می‌شوند"),
                          [this]() { return robot_.behavior().face(simNow_).headRoll > 0.3f; }, 4000,
                          [this]() { headTilt_ = 1; }},
                         {fa("لبخند می‌زند ← لبخند جواب می‌دهد"),
                          [st]() { return st().expression == Expression::Happy; }, 5000,
                          [this]() { headTilt_ = 0; smiling_ = true; }}},
                        {}, {}});
  scenarios_.push_back({fa("فرمان صوتی (آپدیت ۲۴ و ۲۵)"), [this]() { personVisible_ = false; },
                        {{fa("«Hey Ivy» ← وسط چشم‌ها «!» و گوش می‌دهد"),
                          [this]() { return robot_.behavior().face(simNow_).alertAt != 0; }, 2000,
                          [this]() { voice(-1); }},
                         {fa("«roll the dice» ← تاس می‌اندازد"), [st]() { return st().uiMode == UiMode::Dice; }, 4000,
                          [this]() { voice(static_cast<int>(VoiceCommand::Dice)); }},
                         {fa("«dance» ← بدون آهنگ می‌رقصد"),
                          [this]() { return robot_.behavior().face(simNow_).bounceBpm > 0.0f; }, 4000,
                          [this]() { voice(static_cast<int>(VoiceCommand::Dance)); }},
                         {fa("«I love you» ← سرخ می‌شود"), [this]() { return robot_.behavior().face(simNow_).blush; }, 4000,
                          [this]() { voice(static_cast<int>(VoiceCommand::Love)); }},
                         {fa("نفهمید ← گیج"), [st]() { return st().expression == Expression::Confused; }, 4000,
                          [this]() { voice(-1, true); }},
                         {fa("«eat pizza» ← پیتزا می‌خورد"),
                          [this]() { return robot_.behavior().currentDish() == Dish::Pizza; }, 4000,
                          [this]() { voice(static_cast<int>(VoiceCommand::EatPizza)); }},
                         {fa("«draw a cat» ← غذا را ول می‌کند و گربه می‌کشد"),
                          [this]() {
                            const FaceDirective d = robot_.behavior().face(simNow_);
                            return d.solo == Solo::Drawing && d.soloVariant == 1 && robot_.behavior().routine() == Routine::None;
                          },
                          4000, [this]() { voice(static_cast<int>(VoiceCommand::DrawCat)); }},
                         {fa("«look at me» ← دست از نقاشی می‌کشد و نگاهت می‌کند"),
                          [this]() { return robot_.behavior().solo() == Solo::None && robot_.behavior().face(simNow_).gazeOverride; },
                          4000, [this]() { voice(static_cast<int>(VoiceCommand::LookAtMe)); }},
                         {fa("«go to sleep» ← خمیازه و می‌خوابد"), [st]() { return st().activity == Activity::Sleep; }, 12000,
                          [this]() { voice(static_cast<int>(VoiceCommand::Sleep)); }},
                         {fa("یک لمس بیدارش می‌کند"), [st]() { return st().activity != Activity::Sleep; }, 3000,
                          [this]() { robot_.postEvent(makeEvent(EventType::Tap, simNow_)); }}},
                        {}, {}});
  scenarios_.push_back({fa("تشخیص موسیقی"), [this]() { musicPlaying_ = true; },
                        {{fa("بعد از چند ثانیه موسیقی را تشخیص می‌دهد"), [st]() { return st().musicOn; }, 16000, {}}}, {}, {}});

  // ---- update 38: setting the clock by touch, and the birthday party
  scenarios_.push_back(
      {fa("تنظیم ساعت با لمس"), [this]() {
         // clock (double tap) → hold: hour, 3 taps +3 → hold: minute, a back tap −1 → hold: saved
         // (taps of 180 ms: a slow, sanitizer-checked build ticks only every ~100 ms)
         touchScript({{0, 1, 0}, {150, 0, 0}, {300, 1, 0}, {450, 0, 0},
                      {1100, 1, 0}, {3500, 0, 0},
                      {4100, 1, 0}, {4280, 0, 0}, {4800, 1, 0}, {4980, 0, 0}, {5500, 1, 0}, {5680, 0, 0},
                      {6300, 1, 0}, {8700, 0, 0},
                      {9300, 0, 1}, {9480, 0, 0},
                      {10100, 1, 0}, {12500, 0, 0}});
       },
       {{fa("روی ساعت، نگه داشتن سر = تنظیم ساعت"), [this]() { return robot_.ui().editing(); }, 5000, {}},
        {fa("سه لمس سر و یک لمس پشت ← ساعت ۱۵:۵۹ ذخیره می‌شود (دو لمس پشت‌سرهم به تایمر نمی‌رود)"),
         [this]() {
           const int sec = static_cast<int>(secOfDay_);
           return !robot_.ui().editing() && sec / 3600 == 15 && (sec / 60) % 60 == 59;
         },
         13000, {}}},
       [st]() { return st().uiMode == UiMode::TimerSetup || st().uiMode == UiMode::Dice; },
       fa("وسط تنظیم، لمس‌ها ابزار را عوض کردند")});
  scenarios_.push_back(
      {fa("جشن تولد"), [this]() {
         const JalaliDate j = jalaliFromDays2000(simDay_);
         robot_.setBirthday(j.month, j.day);  // today
         personVisible_ = true;
         facing_ = true;
         personX_ = 80.0f;
         personY_ = 70.0f;
       },
       {{fa("روز تولد، کسی را که می‌بیند جشن می‌گیرد (کیک و آهنگ)"), [this]() { return robot_.partyActive(); }, 9000, {}},
        {fa("آهنگ تمام شد: «BLOW!» منتظر فوت است"), [this]() { return robot_.partyWantsBlow(simNow_); }, 16000, {}},
        {fa("فوت روی میکروفون ← شمع‌ها خاموش می‌شوند"),
         [this]() { return robot_.party().blownBySomeone() && robot_.party().candlesLit(simNow_) == 0; }, 5000,
         [this]() { blowLeftMs_ = 900; }},
        {fa("«YAY!» و جشن تمام می‌شود"), [this]() { return !robot_.partyActive(); }, 9000, {}}},
       {}, {}});
}

void SimWindow::touchScript(const std::vector<std::array<int, 3>>& steps) {
  // On the simulated clock (a slow build ticks seldom on the real one: a short tap could fall
  // between two ticks and never be seen).
  script_.clear();
  for (const auto& st : steps)
    script_.push_back({simNow_ + static_cast<uint32_t>(st[0]), static_cast<uint32_t>(st[1]), static_cast<uint32_t>(st[2])});
}

void SimWindow::startSelfTest(bool quitWhenDone) {
  if (selfTesting()) return;
  quitWhenDone_ = quitWhenDone;
  savedMemory_ = robot_.persistentState();
  robot_.skipIntro();
  robot_.cancelBirthdayQuestion();  // (update 38) and no party in the middle of the other checks
  robot_.clearBirthday();
  buildScenarios();
  testLog_->clear();
  passed_ = failed_ = 0;
  scIdx_ = -1;
  testLine(fa("— شروع تست خودکار (دست به ماوس و کیبورد نزن) —"));
  resetWorld();
  testPhase_ = TestPhase::Settle;
  phaseStart_ = clock_.elapsed() - 1800;  // short first settle
  scIdx_ = 0;
  hint_->setText(fa("تست خودکار در حال اجراست... هر کارِ ربات رو می‌تونی روی صفحه ببینی."));
  testTimer_->start(50);
}

void SimWindow::tickSelfTest() {
  if (!selfTesting()) return;
  auto nextScenario = [this]() {
    ++scIdx_;
    resetWorld();
    if (scIdx_ >= static_cast<int>(scenarios_.size())) {
      finishSelfTest();
      return;
    }
    testPhase_ = TestPhase::Settle;
    phaseStart_ = clock_.elapsed();
  };

  if (testPhase_ == TestPhase::Settle) {
    if (phaseElapsed() < 3300) return;  // let the previous reaction fade and gravity settle
    baselineX_ = eyeCentroidX();
    testPhase_ = TestPhase::Run;
    exIdx_ = 0;
    phaseStart_ = clock_.elapsed();
    const Scenario& sc = scenarios_[scIdx_];
    hint_->setText(fa("تست: ") + sc.name);
    sc.setup();
    if (!sc.expects.empty() && sc.expects[0].enter) sc.expects[0].enter();
    return;
  }

  const Scenario& sc = scenarios_[scIdx_];
  if (sc.forbid && sc.forbid()) {
    testLine(fa("✗ ") + sc.name + fa(" — ") + sc.forbidWhat);
    ++failed_;
    nextScenario();
    return;
  }
  const Expect& ex = sc.expects[exIdx_];
  if (ex.ok()) {
    testLine(fa("✓ ") + sc.name + fa(": ") + ex.what);
    ++passed_;
    ++exIdx_;
    phaseStart_ = clock_.elapsed();
    if (exIdx_ >= sc.expects.size()) {
      nextScenario();
    } else if (sc.expects[exIdx_].enter) {
      sc.expects[exIdx_].enter();
    }
  } else if (phaseElapsed() > ex.timeoutMs) {
    testLine(fa("✗ ") + sc.name + fa(": ") + ex.what + fa("  (اتفاق نیفتاد)"));
    if (std::getenv("DEBUG_TEST"))
      for (int i = 7; i >= 0; --i) std::fprintf(stderr, "  log: %s\n", robot_.logLine(i));
    ++failed_;
    nextScenario();
  }
}

void SimWindow::finishSelfTest() {
  testTimer_->stop();
  testPhase_ = TestPhase::Off;
  blowLeftMs_ = 0;
  robot_.restoreState(savedMemory_);  // leave the robot's memory exactly as it was
  robot_.markStateSaved();
  resetWorld();
  testLine(QString());
  testLine(fa("نتیجه: %1 مورد درست، %2 مورد مشکل").arg(passed_).arg(failed_));
  hint_->setText(failed_ == 0 ? fa("همه‌ی بررسی‌ها درست بود ✓") : fa("بعضی بررسی‌ها مشکل داشتند ✗ (فهرست سمت راست)"));
  if (quitWhenDone_) QApplication::exit(failed_ == 0 ? 0 : 1);
}
