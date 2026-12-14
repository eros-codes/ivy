// =============================================================================
// Emotions.h — موتور احساسات (آپدیت ۵۴)
// هفت احساس، هر کدام یک عدد ۰..۱ که با اتفاق‌ها بالا می‌رود و با سرعت خودش پایین می‌آید:
//   شادی، علاقه (همان محبت بلندمدت)، دلخوری، ناراحتی، تنهایی، ترس، هیجان.
// یک اتفاق بسته به حال فعلی واکنش‌های متفاوت دارد (ضربه وقتی شاد است: «چرا؟!»)؛
// دلخوری درجه دارد (کم: یک sorry، زیاد: چند sorry یا نوازش + sorry)، هیچ‌وقت پرخاش نمی‌کند،
// و دلخوری‌های جدی یک رد کوچک می‌گذارند که خیلی آرام کم می‌شود ولی هیچ‌وقت صفر نمی‌شود.
// بدون سخت‌افزار: روی کامپیوتر تست می‌شود (tests/test_emotions.cpp).
// =============================================================================
#pragma once
#include <cstdint>

namespace robot {

enum class Emotion : uint8_t { Joy, Love, Hurt, Sadness, Loneliness, Fear, Excitement, Count };
constexpr int kEmotionCount = static_cast<int>(Emotion::Count);
const char* emotionName(Emotion e);  // short English name (log, EMO)

class Emotions {
 public:
  enum class Sorry : uint8_t { NothingToForgive, Softened, Forgiven };

  void reset();
  // dtMs since the last call. love = the long-term affection (0..1, kept by the engine).
  // quietMs = how long since the last kind attention (petting, kind words) - loneliness grows
  // from it; awake / night: it doesn't feel lonely asleep or at night.
  void update(float dtMs, uint32_t now, float love, uint32_t quietMs, bool awake, bool night, bool personNear);

  // ---- what happened (each one weighed against how it feels now)
  void petted(uint32_t now, float amount);  // amount 0..1: a short pat .. a long petting
  void praised();                           // well done, thank you
  void loved();                             // I love you, a kiss
  void insulted(uint32_t now);              // hurts more the closer they are (love)
  void hit(uint32_t now, float strength);   // 0.4 light, 1 strong
  void frightened(float strength);          // dropped, shaken hard, a bang
  void thrilled(float amount);              // someone shows up, music, play
  Sorry apologized(uint32_t now);
  void forgiveAll();                        // "we won!" - everything forgotten (the scar stays)

  // ---- how it feels
  float level(Emotion e) const { return v_[static_cast<int>(e)]; }
  float scar() const { return scar_; }
  // A grudge worth a sorry (above the old scar), and how deep it is.
  bool hurtShows() const;
  bool sulking() const;
  // The strongest feeling over its own threshold (Count = none stands out).
  Emotion dominant() const;
  // For the old mood layer: how good it feels overall (-1..1, added to its baseline).
  float valenceBias() const;

  // ---- kept across restarts
  void restore(float hurt, float scar);

 private:
  float v_[kEmotionCount] = {};
  float scar_ = 0.0f;
  float peakHurt_ = 0.0f;     // the deepest the current grudge got (a scar when it heals)
  uint32_t lastPetAt_ = 0;    // petting softens a sulk enough for a sorry to end it
  bool anyPet_ = false;
  bool scarredThisGrudge_ = false;
};

}  // namespace robot
