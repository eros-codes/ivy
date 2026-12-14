// =============================================================================
// Config.h — همه‌ی عددهای قابل تنظیم پروژه در یک‌جا
// همه‌ی مقادیر «اولیه» هستند و باید روی ربات واقعی کالیبره شوند.
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {
namespace cfg {

// ---------------------------------------------------------------- Display ---
constexpr int kScreenW = 128;
constexpr int kScreenH = 64;
constexpr uint32_t kFrameIntervalMs = 33;          // ~30 fps

// Contrast values for SSD1306 (0..255)
constexpr uint8_t kContrastDay = 0xCF;
constexpr uint8_t kContrastNight = 0x50;
constexpr uint8_t kContrastLowPower = 0x60;
constexpr uint8_t kContrastSleep = 0x10;

// -------------------------------------------------------------- Mood (L2) ---
constexpr float kValenceBase = 0.2f;
constexpr float kArousalBase = 0.3f;
constexpr float kValenceHalfLifeS = 45.0f;
constexpr float kArousalHalfLifeS = 15.0f;
constexpr float kEnergyDrainPerHour = 0.08f;
constexpr float kEnergyRestorePerHour = 0.12f;
constexpr float kEnergyInitial = 0.8f;
constexpr float kEnergyCapLowBattery = 0.3f;

// ---------------------------------------------------- Activity FSM (L1) ---
constexpr uint32_t kEngagedTimeoutMs = 10000;
constexpr uint32_t kIdleBeforeSleepMs = 8UL * 60UL * 1000UL;
constexpr uint32_t kDrowsyBeforeSleepMs = 90UL * 1000UL;
constexpr uint32_t kDarkBeforeSleepMs = 5UL * 60UL * 1000UL;
constexpr uint32_t kBrightBeforeWakeMs = 2UL * 60UL * 1000UL;
constexpr float kSleepEnergyThreshold = 0.15f;
constexpr int kNightStartMinute = 23 * 60;   // 23:00
constexpr int kNightEndMinute = 6 * 60;      // 06:00
constexpr uint32_t kPetSpeedsSleepMs = 60000; // ناز کردن در DROWSY_SLEEP: یک دقیقه زودتر خواب

// ------------------------------------------- Petting, award, afterglow ------
// A petting "session" counts touch time on head/back; gaps shorter than kPetGapMs
// (stroking: hand on, off, on...) don't end it.
constexpr uint32_t kPetGapMs = 1500;
constexpr uint32_t kPetShowMs = 400;        // a hand resting this long → head-pat / purr face
constexpr uint32_t kBlushMs = 3000;         // award 1: blush
constexpr uint32_t kHeartMs = 6000;         // award 2: a heart floats up...
constexpr uint32_t kHeartEveryMs = 3500;    // ...and another one every few seconds
constexpr uint32_t kAfterglowMs = 6000;     // after a long petting: normal eyes + a smile
constexpr uint32_t kAfterglowShortMs = 3000;  // after a short one
constexpr float kHeadPatSwayPx = 2.0f;
constexpr float kHeadPatSquish = 1.0f;      // long head pat: eyes pressed a little flatter (0..1)
constexpr float kPetLaughChance = 0.6f;     // a little laugh with (most) strokes
constexpr int kTickleGrumpyCount = 6;       // repeated tickles: cute grumpy response
constexpr int kTickleAnnoyCount = 9;        // continued tickling: angry response
constexpr uint32_t kTickleAnnoyWindowMs = 20000;

// ------------------------------------------------------------ Sleep (timer) ---
// خواب و بیدار شدن (آپدیت ۱۶) — مثل ساعت بدن، نه یک تایمر ۹ ساعته
// Update 41 — it goes to bed with you:
//  23:00–02:00  sleeps once you switch the light off (dark ~1 min, then a yawn); the light on = awake;
//  00:00–06:00  awake, but drowsy: half-lowered lids, a yawn now and then;
//  02:00–06:00  sleeps whatever the light, once nobody has touched / talked to it for a while;
//  the night's sleep: the light doesn't matter, only a pet wakes it; after 8 h it wakes by itself,
//  wide awake.
constexpr int kBedtimeDrowsyFromMinute = 0;                    // 00:00: drowsy (until kNightEndMinute)
constexpr int kLateNightFromMinute = 2 * 60;                   // 02:00: sleeps even with the light on
constexpr uint32_t kNightDarkMs = 60UL * 1000UL;              // night: "the light went off" = dark this long
constexpr uint32_t kNightDarkIdleMs = 60UL * 1000UL;          // ...and nobody touched it for this long
constexpr uint32_t kNightDarkDrowsyMs = 40UL * 1000UL;        // then a yawn, and asleep this soon
constexpr uint32_t kNightSleepMs = 8UL * 3600UL * 1000UL;     // the night's sleep: up by itself after this
// Woken (petted) — morning or still the night? Morning: 8 h of sleep, or after 06:00 with ≥ 6 h.
constexpr uint32_t kMorningMinSleepMs = 6UL * 3600UL * 1000UL;
constexpr int kMorningLatestMinute = 12 * 60;                  // "after 06:00" means 06:00–12:00
constexpr uint32_t kMaxSleepMs = 12UL * 3600UL * 1000UL;      // and in any case after 12 h
constexpr float kBedtimeLids = 0.25f;                          // drowsy after midnight: lids this low
constexpr uint32_t kBedtimeYawnMinMs = 60UL * 1000UL;
constexpr uint32_t kBedtimeYawnMaxMs = 150UL * 1000UL;
constexpr uint32_t kNightTypeSleepMs = 3UL * 3600UL * 1000UL; // بیشتر از این خوابیده (یا شب است): بیدار شدن «شبانه»
// چرت روز: فقط وقتی کسی چند دقیقه دیده نشده. چرت تاریکی تا روشن شدن چراغ؛ چرت خستگی حداکثر ۴۵ دقیقه.
constexpr uint32_t kNapNoPersonMs = 5UL * 60UL * 1000UL;
constexpr uint32_t kTiredNapMaxMs = 45UL * 60UL * 1000UL;
constexpr float kNapRestoreMul = 4.0f;                        // چرت ۴ برابر خواب شب انرژی برمی‌گرداند: ۴۵ دقیقه ≈ +۰٫۳۶ (آپدیت ۲۳)
constexpr uint32_t kBootSleepGraceMs = 30UL * 60UL * 1000UL;  // تا ۳۰ دقیقه بعد از روشن شدن خوابید (قطعی برق/ریست): قانون «۷ ساعت خواب» ندارد
constexpr uint32_t kNapMinMs = 60UL * 1000UL;                 // چراغی که زودتر از این روشن شد (چشمک) بیدارش نمی‌کند
constexpr uint32_t kLightOnMs = 2000;                         // «چراغ روشن شد» = این‌قدر پیوسته روشن
constexpr uint32_t kNightWokenIdleMs = 2UL * 60UL * 1000UL;   // نیمه‌شب بیدارش کردند: زودتر دوباره خوابش می‌گیرد
// بیدار شدن خوب (ناز، ضربه‌ی آرام با انگشت، قلقلک، یا خودش صبح): چشم نیمه‌باز، بعد آرام‌آرام باز
constexpr uint32_t kWakeDrowsyNightMs = 15000;
constexpr uint32_t kWakeEaseNightMs = 15000;
constexpr uint32_t kWakeDrowsyNapMs = 5000;
constexpr uint32_t kWakeEaseNapMs = 5000;
constexpr float kWakeLids = 0.5f;                             // چشم‌های نیمه‌باز
// بیدار شدن بد از خواب شب (ضربه، تکان شدید، افتادن): تعجب، بعد نهایت عصبانیت و خواب‌آلود
constexpr float kUpsetLids = 0.5f;                            // عصبانی با چشم‌های نیمه‌باز
constexpr uint32_t kSootheMs = 4000;                          // این‌قدر ناز در مجموع (دو کوتاه یا یکی بلند) → آشتی کامل
constexpr uint32_t kAngerFadeMs = 5UL * 60UL * 1000UL;        // بدون ناز خودش در ~۵ دقیقه آرام می‌شود
constexpr uint32_t kUpsetDrowsyMaxMs = 30000;                 // بیش از این عصبانی: دیگر خواب‌آلود نیست، فقط عصبانی
constexpr uint32_t kMadeUpDrowsyMs = 10000;                   // بعد از آشتی، این‌قدر هنوز خواب‌آلود
constexpr uint32_t kLidsOpenMs = 3000;                        // و چشم‌ها در این مدت باز می‌شوند
constexpr float kAngerShowMax = 0.5f;                         // بالاتر: نهایت عصبانیت (قهر، نگاهش را برمی‌گرداند)
constexpr float kAngerShowGrumpy = 0.12f;                     // تا اینجا: اخم
constexpr uint32_t kHmphMinMs = 4000;                         // «هِمف» هر ۴ تا ۷ ثانیه
constexpr uint32_t kHmphMaxMs = 7000;
constexpr uint32_t kNapGrumbleMs = 1500;                      // چرت روز: فقط یک غرغر کوتاه

// ------------------------------------------------------------ Hiccups --------
constexpr uint32_t kHiccupFirstMinMs = 1UL * 3600UL * 1000UL;
constexpr uint32_t kHiccupFirstMaxMs = 3UL * 3600UL * 1000UL;
constexpr uint32_t kHiccupMinMs = 3UL * 3600UL * 1000UL;    // between bouts (awake time)
constexpr uint32_t kHiccupMaxMs = 6UL * 3600UL * 1000UL;

// ------------------------------------------------- Own activities (solo) ------
constexpr uint32_t kSoloIdleMinMs = 4UL * 60UL * 1000UL;    // nobody touched it for 4..7 min →
constexpr uint32_t kSoloIdleMaxMs = 7UL * 60UL * 1000UL;    // it does its own thing
constexpr uint32_t kSoloMinMs = 5UL * 60UL * 1000UL;
constexpr uint32_t kSoloMaxMs = 10UL * 60UL * 1000UL;
constexpr float kSoloChillChance = 0.25f;                  // sometimes it just sits there
constexpr uint32_t kSoloMimicMinMs = 25000;                // while busy: a very short mimic
constexpr uint32_t kSoloMimicMaxMs = 35000;                //   (serious / annoyed / delighted / sad)
constexpr uint32_t kSoloMimicMs = 1100;                    //   lasting about a second
constexpr int kDrawPictureCount = 7;                       // house, cat, flower, sun, heart, itself, car
constexpr uint32_t kDrawPictureMs = 75000;                 // drawing hobby: one picture takes ~75 s,
constexpr uint32_t kDrawProudMs = 5000;                    //   then it shows it proudly for 5 s (silently)
constexpr uint32_t kVoiceDrawPictureMs = 15000;            // a picture asked for by name ("draw a cat"):
                                                           //   15 s (update 47; was 30), then shown proudly with a happy sound

// Daily routine: three meals (times follow the morning wake), brushing after every meal,
// a bath every second evening. Missing one never makes it sad or hungry.
constexpr int kBreakfastAfterWakeMin = 25;                 // update 41: 25 ± 10 min after waking
constexpr int kBreakfastJitterMin = 10;
constexpr int kLunchAfterWakeMin = 330;                    // 5.5 h
constexpr int kDinnerAfterWakeMin = 660;                   // 11 h
constexpr int kBreakfastDefaultMin = 8 * 60;               // no morning wake seen today
constexpr int kLunchDefaultMin = 13 * 60 + 30;
constexpr int kDinnerDefaultMin = 20 * 60;
constexpr int kMorningWakeLatestMin = 12 * 60;             // waking later than this doesn't move the meals (update 28)
constexpr int kMealJitterMin = 15;                         // ± minutes, new every day
constexpr int kMealLateMaxMin = 90;                        // later than this → skipped today
constexpr int kBathAfterDinnerMin = 60;                    // + 0..20 min
constexpr int kBathJitterMin = 20;
constexpr int kBathLateMaxMin = 120;                       // missed → tomorrow evening
constexpr uint8_t kBathEveryDays = 2;
constexpr uint32_t kMealEatMinMs = 60000;                  // the eating itself (plus yum + brushing)
constexpr uint32_t kMealEatMaxMs = 100000;
constexpr uint32_t kMealBitesMin = 6;
constexpr uint32_t kMealBitesMax = 9;
constexpr uint32_t kYumMs = 2200;
constexpr float kBurpChance = 0.35f;
constexpr uint32_t kBurpMs = 1800;
constexpr uint32_t kBrushMs = 5000;
constexpr uint32_t kSparkleMs = 1000;                      // the last part of brushing
constexpr uint32_t kBathMinMs = 50000;
constexpr uint32_t kBathMaxMs = 70000;
constexpr uint32_t kBathSingEveryMs = 9000;
constexpr uint32_t kBathShakeMs = 1600;                    // shakes itself dry like a dog
constexpr uint32_t kBathCleanMs = 2000;                    // "clean!" sparkles
constexpr uint32_t kRoutineCalmMs = 60000;                 // shaken / hit: angry, back to it after a calm minute
constexpr uint32_t kRoutineAsideMaxMs = 10UL * 60UL * 1000UL;  // set aside longer than this → skipped
constexpr uint32_t kPostLunchDrowsyMs = 30UL * 60UL * 1000UL;  // a bit sleepy after lunch
constexpr float kPostLunchLids = 0.18f;

// --------------------------------------------------------- Reactions (L3) ---
constexpr uint32_t kReactionCooldownMs = 1000;
constexpr uint32_t kDurSurprised = 1500;
constexpr uint32_t kDurConfused = 2000;
// Update 49: a gentle shake first gets only a short, quiet look; the confused face (with its sound)
// only when it is shaken again within the window.
constexpr uint32_t kDurShakeGlance = 700;
constexpr int kShakeConfusedCount = 2;
constexpr uint32_t kShakeConfusedWindowMs = 15000;
constexpr uint32_t kDurDizzy = 3000;
constexpr uint32_t kDurHappy = 1500;
constexpr uint32_t kDurAngry = 2000;
constexpr uint32_t kDurSad = 2000;
constexpr uint32_t kDurCuriousMin = 3000;
constexpr uint32_t kDurCuriousMax = 5000;
constexpr uint32_t kDurStartledMin = 3000;
constexpr uint32_t kDurStartledMax = 5000;
constexpr uint32_t kDurStir = 1200;
constexpr uint32_t kDurSleepSmile = 3000;
constexpr uint32_t kDurExcited = 2500;
constexpr uint32_t kDurYawn = 1600;
constexpr uint32_t kYawnIntervalMinMs = 40000;
constexpr uint32_t kYawnIntervalMaxMs = 90000;

// Habituation
constexpr uint32_t kHabituationWindowMs = 60000;
constexpr float kHabituationK = 0.3f;              // factor = 1 / (1 + k * n)
constexpr uint32_t kAnnoyWindowMs = 30000;
constexpr int kAnnoyConfusedCount = 8;
constexpr int kAnnoyAngryCount = 12;
constexpr float kSensitizationK = 0.5f;            // hits: factor = 1 + k * n
constexpr float kHabituatedMicroOnly = 0.4f;       // below this, only a blink
constexpr float kLoudJumpFullHab = 0.7f;           // loud sounds: full jump only the first ~2 times a minute

// Volumes
constexpr float kVolumeDay = 1.0f;
constexpr float kVolumeQuiet = 0.35f;              // night / drowsy / sleep

// ------------------------------------------------------------ Gaze ---------
constexpr uint32_t kGazeHoldMs = 2500;
constexpr float kGazeUpWhenPerson = -0.1f;    // slight upward bias (the user sits above the robot)
constexpr float kGazeVerticalScale = 0.9f;
// Face: look at the face (not the body); remember it and glance back now and then.
constexpr uint32_t kFaceNewAfterMs = 4000;     // a face after this long unseen = someone (re)appeared
constexpr uint32_t kFaceMemoryMs = 3UL * 60UL * 1000UL;
constexpr uint32_t kFaceGlanceMs = 1500;
constexpr uint32_t kFaceGlanceMinMs = 8000;
constexpr uint32_t kFaceGlanceMaxMs = 20000;
constexpr uint32_t kFaceEventMinGapMs = 200;
constexpr uint32_t kBusyGlanceGapMs = 20000;
// Following movement (update 23): a new look when the person is this far (eye directions, -1..1)
// from where it last looked; smaller movements in the same place don't renew the stare.
constexpr float kFollowShift = 0.15f;
// Too close (update 18): a face this big (box width / picture width) → the robot leans back for a
// moment. With the narrow lens of this robot's camera (~23° wide) 0.8 is roughly 45 cm away;
// it happens again only after the face got small (or went away) and kLeanBackGapMs passed.
constexpr float kTooCloseFaceSize = 0.8f;
constexpr float kTooCloseResetSize = 0.6f;
constexpr uint32_t kLeanBackGapMs = 15000;
constexpr uint32_t kLeanBackMs = 1400;          // away (0.18 s), hold, back (from 0.8 s)
constexpr float kLeanBackShrink = 0.3f;         // eyes this much smaller at the farthest   // busy (eating, drawing...): at most one glance at someone this often
constexpr float kHeadFromTop = 0.25f;          // no face: aim this far down from the top of the moving blob
// Image → eye direction: one mapping for faces and motion, kVisionGazeGainX/Y (vision section).
constexpr bool kCameraMirror = true;               // تصویر دوربین نسبت به صورت قرینه است

// ------------------------------------------------------------ Touch --------
constexpr uint32_t kTouchDebounceMs = 20;
constexpr uint32_t kTapMaxMs = 300;
constexpr uint32_t kTapSequenceGapMs = 350;
constexpr uint32_t kStrokeWindowMs = 600;   // head-down → back-down
constexpr uint32_t kStrokeGapMs = 250;      // head-up → back-down
constexpr uint32_t kBackHoldPetMs = 800;
constexpr uint32_t kHeadLongTouchPetMs = 800;
constexpr uint32_t kHeadHoldMs = 2000;
constexpr uint32_t kPetRepeatMs = 1500;
// Tickle: head and back touched in alternation (H B H B ...), each touch soon after the other.
// Update 41: one missed or doubled touch doesn't start the count over, and once it is a
// tickle it stays one while touches keep coming (any pad, any order); meanwhile no tap,
// hold or pet counts.
constexpr uint32_t kTickleGapMs = 900;
constexpr uint32_t kTickleSessionGapMs = 1200;  // a tickle ends this long after the last touch
constexpr int kTickleAlternations = 3;
constexpr uint32_t kTickleRepeatMs = 800;

// ------------------------------------------------------------ UI -----------
// Update 52: the clock, dice and coin only come by voice, and go away by themselves.
constexpr uint32_t kUiModeIdleMs = 5000;      // the clock stays this long
constexpr uint32_t kToolAnimationMs = 700;
constexpr uint32_t kToolResultShowMs = 2500;  // the dice / coin result stays this long

// ------------------------------------------------------------ IMU ----------
constexpr float kImuSampleRateHz = 200.0f;
constexpr float kImuGravityTauS = 0.6f;            // high-pass via gravity estimate
constexpr float kShakeHighPassTauS = 0.15f;        // faster high-pass for shakes: slow tilts don't look like shakes
constexpr float kShakeReversalG = 0.14f;           // hysteresis for counting back-and-forth reversals (update 49: was 0.1)
constexpr float kHitStartG = 1.2f;
constexpr float kHitEndG = 0.5f;
constexpr uint32_t kHitMaxDurationMs = 60;
constexpr uint32_t kHitQuietMs = 60;
constexpr float kHitQuietMaxG = 0.8f;
constexpr float kHitStrongG = 3.0f;
constexpr float kShakeActiveG = 0.26f;             // update 49: was 0.15 (picking it up / tilting it counted)
constexpr float kShakeActiveFraction = 0.4f;
constexpr float kShakeGentleRmsMin = 0.35f;        // update 49: was 0.2; serial SHAKE=… tries others
constexpr float kShakeStrongRms = 0.8f;
constexpr float kShakePeakG = 0.3f;
constexpr float kShakeBigPeakG = 2.0f;
constexpr int kShakeMinPeaks = 4;                  // update 49: was 3
constexpr int kShakeStrongBigPeaks = 3;
constexpr uint32_t kShakePeakSpacingMs = 60;
constexpr uint32_t kShakeEvalEveryMs = 100;
constexpr uint32_t kShakeRefractoryMs = 1200;
constexpr uint32_t kHitSuppressShakeMs = 500;
constexpr uint32_t kMotorMaskTailMs = 300;
constexpr float kSelfMotionLinG = 0.04f;           // بیشتر از این شتاب: ربات خودش تکان خورده (دوربین هم) — آپدیت ۱۵
constexpr uint32_t kSelfMotionTailMs = 250;
constexpr float kMaskHitFactor = 1.5f;
constexpr float kMaskShakeFactor = 2.5f;

// ------------------------------------------------- Toss / drop (free fall) ---
// Update 55: picked up by hand. Resting still on the table, then an upward push that lasts (a lift,
// not a knock), then it keeps moving a little (a hand is never quite still) or tilts: picked up.
// Set down: upright and still again for a moment.
constexpr float kLiftStillG = 0.025f;          // |linear acceleration| below this = still
constexpr uint32_t kLiftRestMs = 1500;         // still this long on the table before a lift counts
constexpr float kLiftUpG = 0.06f;              // upward (along gravity) more than this...
constexpr uint32_t kLiftUpMs = 80;             // ...for this long = a lift starting (a knock is shorter)
constexpr float kLiftMaxG = 1.6f;              // a jolt above this during it = a knock, not a lift
constexpr uint32_t kLiftConfirmMs = 400;       // then: not still again within this, or tilted...
constexpr float kLiftTiltDeg = 10.0f;          // ...more than this = picked up
constexpr uint32_t kPutDownStillMs = 1200;     // lifted, then upright and still this long = set down
constexpr uint32_t kLiftForgetStillMs = 6000;  // still this long in any other position: forget it was lifted
constexpr uint32_t kDurPickedUp = 1400;        // the "0o0"
// Update 55.1: a hand landing on the head (or back) jolts the robot like a light knock. A light hit
// from this long before a touch starts until this long after is the hand, not a hit (it waits that
// long before it reacts to one).
constexpr uint32_t kHitTouchBeforeMs = 400;    // the touch started up to this long before the jolt...
constexpr uint32_t kHitTouchAfterMs = 250;     // ...or starts up to this long after it
constexpr float kFreeFallG = 0.35f;           // |a| below this = falling
constexpr uint32_t kFreeFallMinMs = 100;      // confirm the fall after this long (vertical shaking dips are shorter)
constexpr float kTossLaunchG = 1.6f;          // a throw starts with a push above this
constexpr uint32_t kTossLaunchWindowMs = 400; // push → fall within this window = toss
constexpr float kLandG = 0.7f;                // back above this = caught / landed
constexpr uint32_t kLandSuppressMs = 500;     // ignore hits/shakes right after landing
constexpr uint32_t kFlightMaxMs = 3000;       // longer "falls" are sensor glitches
constexpr float kBigTossAirtimeS = 0.6f;
constexpr int kTossDizzyCount = 3;            // repeated tosses in 30 s → dizzy
constexpr int kTossAnnoyCount = 5;            // continued tossing in 30 s → annoyed
constexpr uint32_t kTossDizzyWindowMs = 30000;

// ------------------------------------------- Orientation / gravity eyes ---
// Accelerometer axes → robot frame (x = robot's right, y = towards the user,
// z = up). Change these if the IMU is mounted differently.
// Update 46: measured on the perfboard (CAL=1): standing IMU x = +1, on its left side
// IMU y = +1 (its right side up), on its back IMU z = +1 (its face up).
constexpr int kImuRightAxis = 1;    // 0 = IMU x, 1 = IMU y, 2 = IMU z
constexpr float kImuRightSign = 1.0f;
constexpr int kImuForwardAxis = 2;
constexpr float kImuForwardSign = 1.0f;
constexpr int kImuUpAxis = 0;
constexpr float kImuUpSign = 1.0f;
// (update 46: the eyes no longer slide when it is tilted - gone, not useful)
// Update 46: laid on its back (face to the ceiling), still, for a few seconds: a nap; stood up again: awake.
// Update 48: measured on the finished robot - lying on its back it rests about 78° back (its
// rounded head), "towards the user" points up 0.89. It counts from about 45° back.
constexpr float kOnBackY = 0.7f;               // "towards the user" points up this much (1 = straight up)
constexpr float kOnBackSideMax = 0.5f;         // and not on its side
constexpr uint32_t kOnBackConfirmMs = 3000;    // lying there this long before it dozes off
constexpr float kStoodUpZ = 0.75f;             // standing again: up points up this much (update 48: 0.6 → 0.75, clear of kOnBackY)
constexpr uint32_t kStoodUpConfirmMs = 500;
constexpr uint32_t kBackNapDrowsyMs = 2500;    // the yawn and heavy eyes before it's asleep
constexpr float kUpsideDownZ = -0.5f;
constexpr float kUprightZ = 0.2f;
constexpr uint32_t kUpsideDownConfirmMs = 1000;
constexpr uint32_t kUprightConfirmMs = 500;
constexpr uint32_t kUpsideProtestEveryMs = 5000;

// ------------------------------------------------ Memory / relationship ---
constexpr float kAffectionInitial = 0.5f;
constexpr float kAffectionPet = 0.010f;       // long petting session
constexpr float kAffectionPetShort = 0.003f;   // short petting session
constexpr float kAffectionTap = 0.004f;
constexpr float kAffectionPeekaboo = 0.004f;      // a round of peekaboo: as much as a tap (update 19)
constexpr float kAffectionLightHit = -0.005f;
constexpr float kAffectionStrongHit = -0.010f;
constexpr float kAffectionDrop = -0.010f;
constexpr float kAffectionDailyGainCap = 0.08f;
constexpr float kValenceBaseMin = 0.05f;       // baseline = min + span * affection
constexpr float kValenceBaseSpan = 0.3f;
constexpr float kGreetingAffection = 0.6f;     // above this the greeting is extra happy
constexpr float kAffectionContentFaceThreshold = 0.65f;
constexpr uint32_t kLonelyAfterMs = 2UL * 60UL * 60UL * 1000UL;
constexpr uint32_t kLonelyPresenceGraceMs = 10UL * 1000UL;
constexpr float kLonelyBaselineOffset = -0.18f;
constexpr uint32_t kLonelySighMinMs = 30UL * 60UL * 1000UL;
constexpr uint32_t kLonelySighMaxMs = 60UL * 60UL * 1000UL;
constexpr uint32_t kPersistMinIntervalMs = 10UL * 60UL * 1000UL;

// ------------------------------------------------------------ Light --------
constexpr float kLightTauS = 3.0f;
// Calibrated on the real robot (update 41, 3V3 → LDR → A0 → 10k → GND): a lit room reads ~0.6,
// the room dark with only a monitor on ~0.0. Check yours with CAL=1 → LIGHT.
constexpr float kLightDarkBelow = 0.15f;
constexpr float kLightBrightAbove = 0.30f;

// ------------------------------------------------------------ Battery ------
constexpr float kBatteryTauS = 10.0f;
constexpr float kBatteryLowV = 3.5f;
constexpr float kBatteryLowRecoverV = 3.6f;
constexpr float kBatteryCriticalV = 3.3f;
constexpr float kBatteryCriticalRecoverV = 3.4f;
// Update 47: the battery bar (top left): one bar each from these volts, ±0.03 V hysteresis.
constexpr float kBatteryBarV[4] = {3.55f, 3.70f, 3.85f, 4.00f};
constexpr float kBatteryBarHystV = 0.03f;
// Charging, read from the voltage: the charger lifts it ~0.1 V at once (and it drops when taken out).
constexpr float kBatteryFastTauS = 2.0f;
constexpr float kBatterySlowTauS = 90.0f;
constexpr float kBatteryChargeJumpV = 0.06f;
constexpr uint32_t kBatteryChargeConfirmMs = 5000;  // longer than any sound's dip

// ------------------------------------------------------------ Music --------
// تشخیص آهنگ (آپدیت ۱۲) — دو سؤال جدا:
//   ۱) «آیا آهنگ است؟»  نُت‌های پایدار (طیف) یا ضرب منظم چندباندی، و نه حرف زدن
//   ۲) «آیا برای من است؟» صدای غالب و نزدیک: خیلی بلندتر از صدای همیشگی اتاق
// هیچ عددی از روی یک اتاق تنظیم نشده: همه روی مجموعه‌ی تست (۲۵۷ + ۲۰۰ صدای شبیه‌سازی‌شده
// در اتاق، با ۵۰ نوع صدای محیطی، حرف زدن، ویدیو، آهنگ همسایه و شلوغی غرفه) بررسی شده‌اند.
constexpr uint32_t kMicSampleRate = 16000;
// Update 51: before every detector the microphone passes a 2nd-order high-pass (the rumble of a
// car's engine or a vibrating table no longer fills — and clips — the input). Voice commands get
// a gentler one before their own 150 Hz filter (it only stops the rumble from clipping).
constexpr float kMicHighPassHz = 80.0f;   // 100 Hz already blunted the kick drum the "high point" relies on (tests)
constexpr float kVoicePreHighPassHz = 60.0f;
constexpr int kMusicFrame = 1024;
constexpr int kMusicHop = 512;                     // 32 ms → 31.25 frames/s
constexpr int kMusicEvalEvery = 16;                // ~0.5 s
constexpr float kMusicMaxEvalStepS = 0.6f;         // بعد از مکث (صدای خود ربات) بیش از این حساب نمی‌شود
constexpr int kMusicGateFrames = 31;               // ~1 s: «بلندی فعلی» = میانه‌ی این فریم‌ها
constexpr int kMusicWindowFrames = 94;             // ~3 s: نُت‌ها، پیوستگی، حرف زدن
constexpr int kMusicBeatFrames = 188;              // ~6 s: ضرب
constexpr int kMusicFloorFrames = 312;             // ~10 s: صدای همیشگی اتاق
constexpr float kMusicMinBpm = 60.0f;              // بازه‌ی گزارش سرعت برای پرش چشم‌ها
constexpr float kMusicMaxBpm = 180.0f;
constexpr float kMusicSearchMaxBpm = 200.0f;       // جست‌وجوی ضرب تا ۲۰۰ (ترنس) — گزارش نصف می‌شود

// صدای همیشگی اتاق: صدک ۱۵ بلندی ۱۰ ثانیه‌ی اخیر. با صدای آرام‌تر فوراً پایین می‌آید؛
// بالا رفتنش آرام است و وقتی آهنگ هست تقریباً می‌ایستد (آهنگ هیچ‌وقت «صدای اتاق» نمی‌شود،
// ولی آهنگی که چند دقیقه بی‌وقفه از دور می‌آید — غرفه‌ی بغل — کم‌کم عادی می‌شود).
constexpr float kMusicFloorPercentile = 0.15f;
constexpr float kMusicFloorRiseDbPerS = 1.0f;
constexpr float kMusicFloorRiseOnDbPerS = 0.03f;
constexpr float kMusicFloorInitDb = -66.0f;          // فقط برای نمایش، تا اولین ثانیه‌ی شنیدن

// ۲) برای من است؟ (نزدیک و غالب)
// بلندی ۱ ثانیه: هم نسبت به صدای اتاق (در شلوغی غرفه هم کار کند) و هم مطلق (آهنگ همسایه از
// پشت دیوار یا آهنگ آرامِ ته اتاق در اتاق ساکت هم رد شود). dBFS ≈ dB SPL − 102 (INMP441).
constexpr float kMusicExcessDb = 6.0f;             // دست‌کم این‌قدر بالای صدای اتاق
constexpr float kMusicGateMinDb = -48.0f;          // و دست‌کم این‌قدر بلند (~۵۴ dB SPL کنار ربات)
constexpr float kMusicBedMinDb = -53.0f;           // و «کف» خود صدا (صدک ۲۰) دست‌کم این (~۴۹ dB SPL)
constexpr float kMusicClearExcessDb = 10.0f;       // شروع سریع فقط وقتی آهنگ واضحاً بلندتر از اتاق است
constexpr float kMusicActiveAboveDb = 4.0f;        // فریم «فعال» = این‌قدر بالای صدای اتاق
constexpr float kMusicMinSustain = 0.80f;          // پیوستگی: سهم فریم‌های فعال در ۲ ثانیه‌ی اخیر
constexpr int kMusicSustainFrames = 62;

// ۱) آهنگ است؟ — راه نُت‌ها
constexpr float kMusicPeakProminenceDb = 8.0f;     // قله‌ی طیف = این‌قدر بالای میانگین ۱۷ بین دورش
constexpr int kMusicStablePeakFrames = 4;          // نُت پایدار = قله‌ای که ≥۴ فریم (~۱۳۰ms) سر جایش مانده
constexpr float kMusicTonalMin = 0.25f;            // سهم انرژی ۹۰Hz..۴kHz در نُت‌های پایدار
constexpr float kMusicTonalStrong = 0.50f;
constexpr float kMusicMaxDipDb = 12.0f;            // افت‌های ۲۰۰ میلی‌ثانیه‌ای (مکث حرف زدن ~۲۰dB) کمتر از این
constexpr float kMusicMinNoteBirths = 13.0f;       // نُت تازه در ثانیه: آهنگ مدام نُت عوض می‌کند؛ بوق، آژیر، موتور نه
// کوک: نُت‌های ساز و آواز روی یک شبکه‌ی مشترک می‌نشینند (نیم‌پرده، یا ربع‌پرده برای موسیقی ایرانی/عربی).
// جیرجیر در، گریه، آژیر، ناقوس، گاو و جیرجیرک هر جایی بین نُت‌ها هستند.
constexpr float kMusicInTuneMin = 0.40f;
constexpr float kMusicMinNoteChange = 0.30f;       // نُت‌ها هر نیم ثانیه عوض می‌شوند (زنگ ساعت و جاروبرقی نه)
// ۱) آهنگ است؟ — راه ضرب
constexpr float kMusicBeatMin = 0.33f;             // قدرت ضرب (خودهمبستگی ۶ ثانیه)
constexpr float kMusicBeatRegMin = 0.30f;          // ضرب بعدی هم سر وقت است (lag و 2×lag)
constexpr float kMusicBeatRegStrong = 0.45f;       // آن‌قدر منظم که حتی با آواز/رپ پذیرفته شود
constexpr float kMusicBandBeatMin = 0.25f;         // یک باند (بم / وسط / زیر) «ضرب دارد»
constexpr int kMusicBeatBandsMin = 2;              // ضرب واقعی در ≥۲ باند تکرار می‌شود
constexpr float kMusicBeatTonalMin = 0.20f;        // …و یا بم دارد (کیک/بیس) یا کمی نُتِ عوض‌شونده؛ تیک ساعت،
constexpr float kMusicBeatNoteBirthsMin = 5.0f;    //   دست زدن، تق‌تق و وزوز برق هیچ‌کدام را ندارند
constexpr float kMusicTempoOctaveRatio = 0.75f;
// آپدیت ۴۰: بین دو سرعتِ ۳/۲ یا ۴/۳ همدیگر (های‌هت روی همه‌ی هشتم‌ها هر دو را قوی نشان می‌دهد)، آن که طبل بم تکرارش می‌کند
constexpr float kTempoBassAltMinRatio = 0.7f;      // دیگری هم باید تقریباً همان‌قدر قوی باشد
constexpr float kTempoBassMin = 0.3f;              // و بم واقعاً با آن تکرار شود
constexpr float kTempoBassMargin = 0.15f;          // و خیلی بهتر از اولی    // ضرب دو برابر سریع‌تر اگر تقریباً همان‌قدر قوی است
constexpr float kMusicBeatSustain = 0.50f;
// فقط ضرب، بدون نُت (درام خالی): باید «زیرتقسیم» داشته باشد (های‌هت بین ضرب‌ها).
// قدم زدن، چکه، تیک ساعت، وزوز برق و ریتم حرف زدن بین ضرب‌هایشان چیزی ندارند.
constexpr float kMusicSubdivisionMin = 0.25f;
constexpr float kMusicDrumMachineReg = 0.85f;      // …یا ماشین‌وار دقیق و با بم (درام ساده‌ی کیک+اسنیر)
constexpr int kMusicBeatMinFrames = 156;           // ضرب فقط با دست‌کم ۵ ثانیه شنیدن
constexpr float kMusicBeatMaxDipDb = 17.0f;
// حرف زدن: صدای «زیر و بم‌دار» که مدام سُر می‌خورد، در تکه‌های کوتاه
constexpr float kMusicVoicedAcf = 0.50f;
constexpr float kMusicGlideMin = 0.15f;            // نیم‌پرده بر فریم (۳۲ms): کمتر = نُت ثابت
constexpr float kMusicGlideMax = 1.5f;             // بیشتر = پرش (نه سُر خوردن)
constexpr float kMusicSpeechGlide = 0.42f;         // سهم فریم‌های سُرخورنده
constexpr float kMusicSpeechMaxRun = 8.0f;         // میانگین طول تکه‌های صدادار (فریم): آواز طولانی‌تر است
constexpr float kMusicSpeechMinVoiced = 0.25f;

// شروع و پایان
constexpr float kMusicStartEvidenceS = 1.5f;       // ~۱٫۵ ثانیه شواهد (شواهد قوی دو برابر سریع‌تر)
constexpr float kMusicStrongRate = 2.0f;
constexpr float kMusicKeepExcessDb = 3.0f;         // ادامه: سهل‌گیرتر (تکه‌ی آرام آهنگ، آواز شبیه حرف)
constexpr float kMusicKeepTonal = 0.18f;
constexpr float kMusicKeepBeat = 0.22f;
constexpr uint32_t kMusicOffMs = 2000;             // ۲ ثانیه سکوت (برگشت به صدای اتاق) → تمام
// وسط آهنگ (فقط خواننده، تکه‌ی آرام): ادامه بده. فقط وقتی تمام است که این‌قدر چیزی شبیه آهنگ نیاید:
constexpr uint32_t kMusicBreakMs = 12000;          // صدای غیرآهنگ (۱۲ ثانیه)
constexpr uint32_t kMusicTalkBreakMs = 8000;       // حرف زدن یا آوازِ شبیه حرف (۸ ثانیه)
constexpr uint32_t kMusicFloorHoldMs = 20000;      // بعد از آهنگ، «صدای اتاق» ۲۰ ثانیه بالا نمی‌رود

// سرعت و لحظه‌ی ضرب، در طول آهنگ (هر نیم ثانیه): چشم‌ها دقیقاً روی ضرب پایین می‌آیند.
// سرعت همیشه به یک «اکتاو» برده می‌شود: [۶۰، ۱۲۰). ۱۴۰ و ۷۰ هر دو ۷۰ هستند (هر دو ضرب یک بار)،
// پس اشتباه نصف/دو برابر دیگر دیده نمی‌شود. آرام‌تر می‌خواهی؟ ۵۰ → [۵۰، ۱۰۰).
constexpr float kBounceMinBpm = 60.0f;
constexpr float kTempoSameRatio = 0.04f;           // ±۴٪ = همان سرعت (فقط آرام دنبال می‌شود)
constexpr int kTempoChangeEvals = 3;               // سرعت تازه ۳ بار پشت‌سرهم (~۱٫۵ ثانیه) → قبول
constexpr int kTempoMeterChangeEvals = 16;         // ×۳/۲، ×۲/۳، ×۴/۳، ×۳/۴ (همان آهنگ، شمارش دیگر): ~۸ ثانیه
constexpr float kTempoFollow = 0.2f;               // چقدر از اختلاف کوچک هر بار جبران شود
constexpr int kBeatPhaseFrames = 125;              // ~۴ ثانیه‌ی اخیر برای پیدا کردن لحظه‌ی ضرب
constexpr float kBeatKeepFrames = 1.5f;            // ضربی که سر جای پیش‌بینی‌شده است کمی ترجیح دارد…
constexpr float kBeatKeepBonus = 1.3f;             // …تا ریتم یک‌دفعه روی ضرب فرعی نپرد
// از «فریمی که ضربه در آن دیده شد» تا خود ضربه (پنجره‌ی ۶۴ms): با آهنگ مصنوعی با ضرب معلوم اندازه گرفته شده
constexpr int kMusicBeatOffsetMs = 52;
constexpr uint32_t kBeatFreshMs = 3000;            // ضربِ قدیمی‌تر از این دیگر برای قفل شدن استفاده نمی‌شود
constexpr uint32_t kBounceLeadMs = 40;             // چشم‌ها کمی زودتر (تأخیر خود OLED/I2C)
constexpr uint32_t kBounceLockMs = 400;            // سرعت چسبیدن به ضرب (نرم، بدون پرش)

// اوج آهنگ (آپدیت ۱۴): وقتی آهنگ «می‌کوبد»، یعنی ضربه‌های بم/وسط بین ضرب‌ها هم به همان قوت
// می‌آیند (طبل روی هر ضربِ سرعت دوبرابر) و بلندی از میانگین خود همین آهنگ کمتر نیست،
// چشم‌ها هر ضرب یک بار تکان می‌خورند به‌جای هر دو ضرب (۷۰ → ۱۴۰). اگر دوبرابرش از سقف
// تندتر شود، به‌جایش تکان بزرگ‌تر می‌شود. تغییر فقط در مرز بخش‌ها: چند ثانیه پایداری لازم است.
constexpr float kHypeDriveMin = 0.6f;              // قوت ضربه‌های بینابین نسبت به ضرب (۰..۱+)
constexpr float kHypeDriveOff = 0.45f;             // (برای برگشتن، پایین‌تر از این)
constexpr float kHypeQuietDb = 2.0f;               // بخش آرام‌تر از میانگین آهنگ به این اندازه → اوج نیست
constexpr float kHypeRefS = 20.0f;                 // میانگین بلندی آهنگ روی ~۲۰ ثانیه
constexpr float kHypeOnS = 2.5f;                   // ~۲٫۵ ثانیه اوج → تند (آپدیت ۴۰: قبلاً ۴)
constexpr float kHypeOffS = 3.5f;                  // ~۳٫۵ ثانیه بدون اوج → آرام (قبلاً ۶)
// آپدیت ۴۰: اوجِ هر آهنگی، نه فقط آن‌هایی که بم بین ضرب‌ها دارند: بلندتر از میانگین خود آهنگ و ضربه‌های شلوغ‌تر
constexpr float kHypeLoudDb = 2.5f;                // این‌قدر بلندتر از میانگین آهنگ…
constexpr float kHypeBusyMin = 1.0f;               // …و ضربه‌ها کمتر از معمول نباشند (یک بخش بلندِ فقط-آواز اوج نیست)
constexpr float kHypeLoudOffDb = 1.0f;             // (برای ماندن در اوج، کمتر لازم است)
constexpr float kHypeBusyOff = 0.9f;
constexpr float kBounceMaxBpm = 160.0f;            // تندتر از این روی OLED فقط لرزش است
constexpr float kBounceMaxMargin = 0.05f;          // آپدیت ۴۰: حاشیه‌ی امن دور این مرز (۱۵۲ تا ۱۶۸)
constexpr float kBounceAmp = 3.0f;                 // دامنه‌ی تکان (پیکسل)
constexpr float kBounceHypeAmp = 4.0f;             // اوجِ آهنگی که نمی‌شود تندترش کرد
constexpr uint32_t kBounceSwitchMaxMs = 2500;      // تند/آرام شدن روی یک ضرب مشترک (حداکثر این‌قدر صبر)

// صدای ناگهانی بلند (مشت روی میز، دست زدن، افتادن چیزی): ربات از جا می‌پرد.
// «بلندترین ۴ میلی‌ثانیه» با بلندی معمول ۱ ثانیه‌ی اخیر مقایسه می‌شود.
constexpr float kLoudMinDb = -26.0f;               // دست‌کم این‌قدر بلند (dBFS)
constexpr float kLoudJumpDb = 14.0f;               // ۴ میلی‌ثانیه‌ی اوج: این‌قدر بلندتر از بلندی معمول اتاق
constexpr float kLoudFrameJumpDb = 11.0f;          // ۶۴ میلی‌ثانیه‌ی دورش هم (تیک مترونوم در لاگ واقعی ≤ ۹)
constexpr float kLoudNoveltyDb = 6.0f;             // و از هر صدای ۱٫۵ ثانیه‌ی اخیر (ضرب آهنگ/هجاها نه)
constexpr int kLoudRecentFrames = 47;              // ~1.5 s
constexpr uint32_t kLoudRefractoryMs = 1500;
constexpr uint32_t kMicMuteTailMs = 200;

// ------------------------------------------------------------ Vision -------
constexpr int kCamW = 160;
constexpr int kCamH = 120;
constexpr int kCamBlock = 4;                       // 160x120 → 40x30 blocks
constexpr float kMotionBigRatio = 0.08f;            // حرکت بزرگ (ربات جا می‌خورد): این سهم تصویر
// حضور = در ۳ دقیقه‌ی اخیر حرکت یا صورت دیده شده. کسی که بی‌حرکت است حرکت حساب نمی‌شود
// (ربات ۳ تا ۵ ثانیه بعد آرام می‌شود).
constexpr uint32_t kPresenceTimeoutMs = 3UL * 60UL * 1000UL;
constexpr uint32_t kPersonMovedMinGapMs = 500;
constexpr uint32_t kLowPowerAfterAbsentMs = 10UL * 60UL * 1000UL;

// بینایی آپدیت ۱۵ (VisionPipeline): حرکت خود ربات، تغییر نور، و دنبال کردن آدم از هم جدا.
// ۱) حرکت دوربین — اندازه‌ها به پیکسل تصویر 160x120
constexpr float kVisionMinSd = 6.0f;               // تصویر خیلی تاریک/صاف: نویز حسگر بزرگ نشود
constexpr float kVisionStillCost = 0.03f;          // تصویر عملاً عوض نشده (فقط نویز): دنبال تکان دوربین نگرد (صرفه‌جویی)
constexpr int kVisionCoarseCells = 3;              // جست‌وجوی درشت: تا ±۳ خانه (±۱۲ پیکسل) در هر فریم
constexpr float kVisionCoarseGain = 0.85f;         // جابه‌جایی درشت فقط اگر واقعاً بهتر جور شود
constexpr int kVisionLkIters = 4;
constexpr float kVisionRobustK = 0.6f;             // باقیمانده‌ی بزرگ (آدمِ در حال حرکت) کم‌وزن می‌شود
constexpr float kVisionMinTexture = 20.0f;         // کمتر از این بافت: نمی‌شود گفت تصویر جابه‌جا شده
constexpr float kVisionAgreeTol = 0.35f;           // یک ربع تصویر «موافق» است اگر این‌قدر نزدیک باشد (پیکسل 80x60)…
constexpr float kVisionAgreeRel = 0.3f;            // …به‌اضافه‌ی این کسر از خود جابه‌جایی
constexpr int kVisionEgoMinRegions = 5;            // تصویر ۹ تکه می‌شود؛ دست‌کم ۵ تکه‌ی بافت‌دار لازم است…
constexpr float kVisionEgoAgreeFrac = 0.75f;       // …و ۷۵٪ آن‌ها با هم: دوربین تکان خورده، نه چیزی در تصویر
constexpr float kVisionEgoMinPx = 0.2f;            // کمتر از این: دوربین ثابت (جابه‌جایی کوچک‌تر را جبران نکن)
constexpr float kVisionEgoSuppressPx = 3.0f;       // بیشتر از این (یا IMU/موتور): این فریم برای حرکت نادیده
constexpr int kVisionSettleFrames = 1;             // و یک فریم بعدش
// ۲) تغییر در هر خانه‌ی 4x4 (واحد: واریانس تصویرِ نرمال‌شده)
constexpr float kVisionAlignErrPx = 0.25f;         // خطای معمول جاافتادن دو فریم روی لبه‌ها (پیکسل)…
constexpr float kVisionAlignErrRel = 0.15f;        // …و وقتی دوربین تکان خورده، این کسر از تکان
constexpr float kVisionFlatVar = 0.002f;           // خانه‌ی بی‌الگو
constexpr float kVisionGainMin = 0.2f;             // «همان الگو، روشن‌تر/تاریک‌تر» فقط در این بازه
constexpr float kVisionGainMax = 5.0f;
constexpr float kVisionChangeK = 8.0f;             // تغییر = این‌قدر بیشتر از نویز خود خانه + خطای جاافتادن
constexpr float kVisionChangeMin = 0.004f;
constexpr float kVisionFlatDiff = 0.4f;            // فقط روشنی عوض شده (نور، نه چیز)
constexpr float kVisionNoiseInit = 0.003f;
constexpr float kVisionNoiseMin = 0.0008f;
constexpr float kVisionNoiseMax = 0.05f;           // مانیتور چشمک‌زن، برگ: نویز خانه بالا می‌رود
constexpr float kVisionNoiseRate = 0.05f;
constexpr int kVisionWarmupFrames = 10;            // دوربین تازه روشن شد: این‌قدر فریم فقط دانه‌دانه بودن تصویر را یاد بگیر (آپدیت ۳۳)
constexpr int kVisionRewarmFrames = 6;             // چراغ روشن/خاموش شد: دوباره این‌قدر فریم
constexpr float kVisionRewarmJumpRel = 0.3f;       // «چراغ»: روشنی کل تصویر یک‌باره این کسر عوض شد (آمدن یک آدم ~۱۰٪)
constexpr float kVisionNoiseWarmRate = 0.3f;
constexpr float kVisionDarkMean = 20.0f;           // میانگین روشنی تصویر کمتر از این (از ۲۵۵): آن‌قدر تاریک که کسی دیده نمی‌شود
constexpr float kVisionLightRatio = 0.2f;          // روشنی بیشتر از این سهم تصویر با هم عوض شد: نور
constexpr float kVisionLightJumpRel = 0.08f;       // یا روشنی کل تصویر یک‌باره این کسر عوض شد (+ مقدار ثابت)
constexpr float kVisionLightJumpAbs = 3.0f;
constexpr float kVisionScrambledRatio = 0.35f;     // الگو در بیشتر از این سهم با هم عوض شد: لرزش/تاری، نه آدم
// ۳) دنبال کردن آدم (مختصات تصویر -1..1)
constexpr int kVisionMinBlobCells = 3;
constexpr int kVisionAppearCells = 6;              // حرکت کافی برای «کسی آمد»
constexpr int kVisionSwitchCells = 8;              // حرکت جای دیگر فقط وقتی هدف را عوض می‌کند که این‌قدر بزرگ باشد…
constexpr uint32_t kVisionSwitchMs = 1200;         // …و هدف این‌قدر دیده نشده باشد
constexpr float kVisionTrackGate = 0.25f;          // حرکتِ «همان آدم»: این‌قدر نزدیک هدف (+ اندازه‌ی صورت)
constexpr float kVisionTrackGateNoFace = 0.25f;
constexpr float kVisionGroupGap = 0.4f;           // تکه‌های حرکتِ تا این فاصله (مختصات تصویر) = یک آدم (لبه‌های پیراهن ساده، دست) — آپدیت ۲۳
constexpr float kVisionMotionGain = 0.5f;           // هدف چقدر به سمت حرکت برود (بدون صورت)… (آپدیت ۵۱: ۰٫۳۵ → ۰٫۵، چشم دیر می‌رسید)
constexpr uint32_t kVisionCatchUpMs = 1200;       // ایستاد: چشم تا این مدت راهِ مانده تا آخرین جای دیده‌شده را می‌رود (آپدیت ۲۳)
constexpr float kVisionCatchUpEmit = 0.06f;        // …و اگر این‌قدر جابه‌جا شد، به رفتار خبر می‌دهد
constexpr float kVisionSpeedGain = 0.5f;           // سرعت حرکتِ آدم به چپ/راست (هموار)
constexpr float kVisionExitEdge = 0.75f;           // «از تصویر بیرون رفت»: آخرین بار این‌قدر کنارِ تصویر…
constexpr float kVisionExitSpeed = 0.25f;          // …رو به بیرون با این سرعت (عرض تصویر در ثانیه)…
constexpr uint32_t kVisionExitMs = 1000;           // …و بعدش این مدت هیچ حرکتی: رفت (نه ۳ دقیقه بعد)
constexpr float kVisionMotionGainFace = 0.25f;     // …و وقتی صورتش تازه دیده شده (آپدیت ۵۱: ۰٫۱۵ → ۰٫۲۵)
constexpr float kVisionFaceGain = 0.8f;
constexpr float kVisionFaceGate = 0.4f;            // صورت دیگر وقتی صورت ما همین الان اینجا بود: نادیده
constexpr uint32_t kVisionFaceHoldMs = 3000;  // 53.2: 1500 -> 3000 (a face lost for a moment keeps the eyes)
constexpr uint32_t kVisionTargetHoldMs = 8000;     // بعد از این بی‌خبری، «نمی‌دانم کجاست» (حضور تا ۳ دقیقه می‌ماند)
constexpr float kVisionGazeGainX = 1.4f;           // یک نگاشت برای صورت و حرکت: آدم ۷۰٪ کنار → چشم کاملاً کنار
constexpr float kVisionGazeGainY = 1.2f;

// ---- copying the face (update 19): from the detector's 5 points (eyes, nose, mouth corners)
constexpr float kMimicRollDeadDeg = 6.0f;          // head tilt smaller than this: straight
constexpr float kMimicRollMaxDeg = 25.0f;          // …this much = the most the eyes tilt
constexpr float kMimicYawDead = 0.08f;             // turn: nose off the eyes' middle, in eye distances
constexpr float kMimicYawMax = 0.35f;
constexpr float kMimicPitchDead = 0.05f;           // up/down: nose height between eyes and mouth vs. usual
constexpr float kMimicPitchMax = 0.2f;
constexpr float kMimicPitchLearn = 0.05f;          // how fast "usual" follows (per face seen, ~2.7 per second)
constexpr float kMimicFrontalYaw = 0.15f;          // smile is only judged on a face turned less than this
constexpr float kMimicFrontalRollDeg = 15.0f;
constexpr float kSmileOn = 1.15f;                  // mouth width / eye distance this much above usual = smiling
constexpr float kSmileOff = 1.07f;
constexpr float kSmileLearnDown = 0.3f;            // "usual" follows a narrower mouth fast…
constexpr float kSmileLearnUp = 0.03f;             // …and a wider one slowly (so a smile doesn't become usual)
// Update 53.2: by time, not by a count of faces (the detector sees ~1 face a second, not 2.7)
constexpr uint32_t kMimicWarmupMs = 2000;          // a new person: up-down judged after this long (and 2 faces)
constexpr uint32_t kSmileMaxMs = 20000;            // "smiling" this long without a break = it's their usual face
constexpr uint32_t kMimicNewPersonMs = 4000;       // a face after this long unseen = start learning again
constexpr uint32_t kMimicFreshMs = 2000;           // the robot copies a pose this long after it was seen (53.2: 900 -> 2000)
constexpr uint32_t kSmileLostMs = 1500;            // no face this long: not smiling any more
constexpr float kMimicRollPx = 24.0f;              // half the distance between the eyes: tilt = ±sin(angle)·this
constexpr float kMimicYawPx = 8.0f;                // the face turns: shifts this far (and the far eye narrows)
constexpr float kMimicPitchPx = 5.0f;
constexpr float kMimicSmoothMs = 150.0f;           // the drawn pose follows within ~this

// ---- peekaboo (update 19)
constexpr uint32_t kPeekHideMs = 800;              // covered this long (and no face) = hiding
constexpr uint32_t kPeekGiveUpMs = 10000;          // not back after this: gives up
constexpr uint32_t kPeekAgainAfterGiveUpMs = 30000;
constexpr uint32_t kPeekRefEveryMs = 500;          // the "how it looked" picture is renewed this often…
constexpr float kPeekRefCalmRatio = 0.01f;         // …while (almost) none of it changes and nothing moves
constexpr uint32_t kPeekPresentMs = 1500;          // the person was seen this recently
constexpr float kPeekCellDiff = 0.6f;              // a cell this different (in the picture's own contrast) changed
constexpr float kPeekCoverFrac = 0.15f;            // this share around the face changed (and no face found) = covered
constexpr float kPeekRevealFrac = 0.10f;           // at most this share still different = the same view again
constexpr float kPeekBrightFrac = 0.7f;            // hand on the camera: this bright again (× before) = hand gone
constexpr float kPeekDarkFrac = 0.45f;             // picture this much darker than before = camera covered
constexpr float kPeekRoomDarkFrac = 0.5f;          // …unless the room light also fell this much (lights off)
constexpr float kPeekMoveGate = 0.25f;             // the person moved this far (image -1..1) while "hiding": not a game
constexpr uint32_t kPeekFaceGoneMs = 700;          // no face found this long while covered
constexpr uint32_t kPeekFaceRecentMs = 3000;       // a face this recently (not now): wait before taking the picture
constexpr float kPeekRevealFaceSize = 0.6f;        // a face this big (× the one before) near where it was = back
constexpr uint32_t kDurPeekaboo = 1800;            // the laugh when you show up again
constexpr uint32_t kDurPeekGiveUp = 1500;
// Voice commands (update 24): "Hi ESP" → "!" between the eyes and a "woo-ee?", then a command.
constexpr uint32_t kVoiceListenMs = 5500;        // listens this long at most (update 40: the recogniser gives up after 4 s now; was 7000 / 5.8 s)
constexpr uint32_t kVoiceAlertMs = 1200;         // the "!" stays this long
constexpr uint32_t kVoiceQuestionMs = 2000;      // the "?" (not understood) stays this long — as the puzzled face
constexpr uint32_t kDurVoiceAlert = 700;         // the surprised "yes?" face
constexpr uint32_t kVoiceDanceMs = 10000;        // "dance": this long, without music
constexpr uint32_t kSongDanceTailMs = 600;       // update 44: after "Hey Ivy" + two claps it dances to the song, and this much after it
constexpr float kSongVolume = 1.0f;              // update 44: the song as loud as its sounds (LOUD= scales both)
constexpr uint32_t kShadesDropMs = 350;          // update 44: the sunglasses drop on this fast...
constexpr uint32_t kShadesLiftMs = 300;          // ...and lift off this fast at the end of the song
constexpr float kVoiceDanceBpm = 120.0f;
constexpr uint32_t kVoiceSleepDrowsyMs = 6000;   // "go to sleep": yawns, and asleep this soon
constexpr uint32_t kVoiceNapNoSightMs = 60000;   // …and for a minute only a touch wakes it (people walking by don't)
constexpr uint32_t kDurVoiceLove = 2500;
constexpr float kAffectionVoiceLove = 0.004f;    // like a tap (the daily cap applies)
// update 52.3: insults, sorry, praise, a kiss
constexpr float kAffectionInsult = 0.004f;       // an insult takes back what an "I love you" gives
// (update 54: kHurtMemoryMs went - the grudge is the emotion engine's "hurt" now)
// ---- update 54: the emotion engine (behavior/Emotions)
// how fast each one fades by itself (half-life, s)
constexpr float kEmoJoyHalfLifeS = 180.0f;
constexpr float kEmoExciteHalfLifeS = 40.0f;
constexpr float kEmoFearHalfLifeS = 8.0f;
constexpr float kEmoSadHalfLifeS = 600.0f;
constexpr float kEmoHurtHalfLifeS = 45.0f * 60.0f;         // a grudge: most of it gone in a couple of hours
constexpr float kEmoScarHalfLifeS = 10.0f * 24.0f * 3600.0f; // what a deep grudge leaves: days
constexpr float kEmoLonelyRiseS = 20.0f * 60.0f;
constexpr float kEmoLonelyEaseS = 60.0f;
constexpr float kEmoLonelyRampMs = 2.0f * 3600.0f * 1000.0f; // after kLonelyAfterMs: fully lonely this much later
// the grudge
constexpr float kEmoHurtShow = 0.15f;      // over the scar: it shows, and a sorry is for it
constexpr float kEmoHurtSmall = 0.40f;     // below: one sorry ends it
constexpr float kEmoSulk = 0.70f;          // from here: sulking - a sorry alone barely reaches it
constexpr float kEmoSorryStep = 0.25f;     // a real grudge: what one sorry takes
constexpr float kEmoSorrySulkStep = 0.12f; // sulking: what a sorry alone takes
constexpr float kEmoSorryAfterPet = 0.45f; // sulking, but petted first: what the sorry takes
constexpr uint32_t kEmoPetBeforeSorryMs = 2UL * 60UL * 1000UL;  // "petted first" = in the last 2 minutes
constexpr float kEmoPetSoothe = 0.05f;     // petting softens a grudge a little (a long petting)
constexpr float kEmoPetJoy = 0.35f;
constexpr float kEmoInsultHurt = 0.30f;    // an insult: this much...
constexpr float kEmoInsultHurtLove = 0.20f;  // ...+ this much more the closer you are (love 1)
constexpr float kEmoHitHurt = 0.15f;       // a strong hit
constexpr float kEmoScarStep = 0.03f;      // a deep grudge healed: the scar grows this much
constexpr float kEmoScarMax = 0.15f;
constexpr float kEmoScarFloor = 0.01f;     // once scarred, never quite nothing
// where each one shows on the face
constexpr float kEmoJoyShow = 0.55f;
constexpr float kEmoSadShow = 0.45f;
constexpr float kEmoLonelyShow = 0.6f;
constexpr float kEmoFearShow = 0.5f;
constexpr float kEmoExciteShow = 0.7f;
// Update 52.4: the camera's hello
constexpr uint32_t kArrivalHelloGapMs = 60UL * 1000UL;  // a hello for someone showing up: one a minute at most
constexpr uint32_t kDurArrivalHello = 1500;
constexpr uint32_t kDurSulk = 4000;              // insulted again while hurt
// update 25: eating, the bath, hobbies, "look at me" by voice
constexpr int kVoiceMealEarlyMin = 60;            // a meal asked for up to an hour early is that meal; otherwise a snack
constexpr int kVoiceSnackLunchFromMin = 11 * 60;  // "time to eat" outside meal times: breakfast before 11:00,
constexpr int kVoiceSnackDinnerFromMin = 16 * 60 + 30;  //   lunch until 16:30, then dinner
constexpr uint32_t kVoiceLookMs = 5000;           // "look at me": eyes on you this long
constexpr float kPeekSearchGaze = 0.25f;           // while waiting the eyes search a little around where you were

// update 38: the birthday (Persian calendar) and its party (update 52: set with BDAY= only)
constexpr uint32_t kPartyNoticeMs = 10000;        // a touch or a word this recent counts as "someone is here"
constexpr uint32_t kPartyAppearMs = 1200;         // the cake slides up
constexpr uint32_t kPartyBlowWaitMs = 40000;      // nobody blows: it blows the candles out itself
constexpr uint32_t kPartyCandleStepMs = 220;      // the candles go out one after the other
constexpr uint32_t kPartyCheerMs = 4000;          // hearts and "YAY!" at the end
constexpr int kPartyCandles = 5;
constexpr float kAffectionBirthday = 0.03f;
// blowing on the microphone: loud, steady, not a voice
constexpr float kBlowAboveFloorDb = 18.0f;
constexpr float kBlowMinDbfs = -32.0f;
constexpr uint32_t kBlowMinMs = 300;
constexpr float kBlowMaxVoicing = 0.45f;          // periodicity of a voice / a hum is higher
constexpr uint32_t kBlowRefractoryMs = 1500;

// ------------------------------------------------------------ Haptics ------
constexpr uint8_t kHapticKickDuty = 255;
constexpr uint8_t kHapticKickBelowDuty = 230;
constexpr uint32_t kHapticKickMs = 30;

// ------------------------------------------------------------ Power -------
constexpr uint8_t kCameraFpsActive = 15;
constexpr uint8_t kCameraFpsDrowsy = 4;
constexpr uint8_t kCameraFpsNap = 1;               // چرت خستگی: دوربین آهسته تا با دیدن کسی بیدار شود
constexpr uint8_t kCameraFpsLowPower = 5;   // update 51: 8 → 5 (nobody around for 10 min)
constexpr uint32_t kSleepWakeIntervalMs = 2000;

}  // namespace cfg
}  // namespace robot
