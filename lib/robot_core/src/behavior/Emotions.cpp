#include "behavior/Emotions.h"

#include "config/Config.h"
#include "util/MathUtil.h"

namespace robot {

namespace {
constexpr int kJoy = static_cast<int>(Emotion::Joy);
constexpr int kLove = static_cast<int>(Emotion::Love);
constexpr int kHurt = static_cast<int>(Emotion::Hurt);
constexpr int kSad = static_cast<int>(Emotion::Sadness);
constexpr int kLonely = static_cast<int>(Emotion::Loneliness);
constexpr int kFear = static_cast<int>(Emotion::Fear);
constexpr int kExcite = static_cast<int>(Emotion::Excitement);

float toward(float v, float target, float dtMs, float halfLifeS) {
  return target + (v - target) * halfLifeFactor(dtMs, halfLifeS);
}
}  // namespace

const char* emotionName(Emotion e) {
  switch (e) {
    case Emotion::Joy: return "joy";
    case Emotion::Love: return "love";
    case Emotion::Hurt: return "hurt";
    case Emotion::Sadness: return "sad";
    case Emotion::Loneliness: return "lonely";
    case Emotion::Fear: return "fear";
    case Emotion::Excitement: return "excited";
    default: return "?";
  }
}

void Emotions::reset() {
  const float scar = scar_;
  *this = Emotions();
  scar_ = scar;
  v_[kHurt] = scar;
}

void Emotions::restore(float hurt, float scar) {
  scar_ = clampf(scar, 0.0f, cfg::kEmoScarMax);
  v_[kHurt] = clampf(hurt, scar_, 1.0f);
  peakHurt_ = v_[kHurt];
}

void Emotions::update(float dtMs, uint32_t now, float love, uint32_t quietMs, bool awake, bool night, bool personNear) {
  (void)now;
  if (dtMs <= 0.0f) return;
  v_[kLove] = clampf(love, 0.0f, 1.0f);
  v_[kJoy] = toward(v_[kJoy], 0.0f, dtMs, cfg::kEmoJoyHalfLifeS);
  v_[kExcite] = toward(v_[kExcite], 0.0f, dtMs, cfg::kEmoExciteHalfLifeS);
  v_[kFear] = toward(v_[kFear], 0.0f, dtMs, cfg::kEmoFearHalfLifeS);
  // The grudge fades slowly, down to the scar - never below it (and the scar itself even slower,
  // never quite to nothing once there was one).
  v_[kHurt] = toward(v_[kHurt], scar_, dtMs, cfg::kEmoHurtHalfLifeS);
  if (scar_ > 0.0f) scar_ = toward(scar_, cfg::kEmoScarFloor, dtMs, cfg::kEmoScarHalfLifeS);
  if (v_[kHurt] < scar_) v_[kHurt] = scar_;
  // A deep grudge that healed leaves a little scar (once per grudge).
  if (peakHurt_ >= cfg::kEmoSulk && !scarredThisGrudge_ && v_[kHurt] < cfg::kEmoHurtShow + scar_) {
    scar_ = clampf(scar_ + cfg::kEmoScarStep, 0.0f, cfg::kEmoScarMax);
    scarredThisGrudge_ = true;
    peakHurt_ = 0.0f;
  }
  // Loneliness: nobody kind for hours (awake, daytime); someone in front eases it a little.
  float lonelyTarget = 0.0f;
  if (awake && !night && quietMs > cfg::kLonelyAfterMs)
    lonelyTarget = clampf(static_cast<float>(quietMs - cfg::kLonelyAfterMs) / cfg::kEmoLonelyRampMs, 0.0f, 1.0f);
  if (personNear) lonelyTarget *= 0.6f;
  v_[kLonely] = toward(v_[kLonely], lonelyTarget, dtMs, lonelyTarget > v_[kLonely] ? cfg::kEmoLonelyRiseS : cfg::kEmoLonelyEaseS);
  // Sadness: fades by itself, but a long loneliness or an open grudge keeps some of it.
  const float sadFloor = 0.5f * v_[kLonely] > 0.4f * (v_[kHurt] - scar_) ? 0.5f * v_[kLonely] : 0.4f * (v_[kHurt] - scar_);
  v_[kSad] = toward(v_[kSad], sadFloor, dtMs, cfg::kEmoSadHalfLifeS);
}

void Emotions::petted(uint32_t now, float amount) {
  amount = clampf(amount, 0.0f, 1.0f);
  lastPetAt_ = now ? now : 1;
  anyPet_ = true;
  // Hurt: it lets itself be petted, a little softer - but the joy waits for a sorry.
  const float joyMul = sulking() ? 0.15f : (hurtShows() ? 0.4f : 1.0f);
  v_[kJoy] = clampf(v_[kJoy] + cfg::kEmoPetJoy * amount * joyMul, 0.0f, 1.0f);
  v_[kHurt] = clampf(v_[kHurt] - cfg::kEmoPetSoothe * amount, scar_, 1.0f);
  v_[kSad] = clampf(v_[kSad] - 0.25f * amount, 0.0f, 1.0f);
  v_[kFear] = clampf(v_[kFear] - 0.5f * amount, 0.0f, 1.0f);
  v_[kLonely] = clampf(v_[kLonely] - 0.5f * amount, 0.0f, 1.0f);
}

void Emotions::praised() {
  v_[kJoy] = clampf(v_[kJoy] + (hurtShows() ? 0.08f : 0.3f), 0.0f, 1.0f);
  v_[kSad] = clampf(v_[kSad] - 0.1f, 0.0f, 1.0f);
}

void Emotions::loved() {
  v_[kJoy] = clampf(v_[kJoy] + (hurtShows() ? 0.1f : 0.35f), 0.0f, 1.0f);
  v_[kSad] = clampf(v_[kSad] - 0.2f, 0.0f, 1.0f);
  v_[kLonely] = clampf(v_[kLonely] - 0.4f, 0.0f, 1.0f);
}

void Emotions::insulted(uint32_t now) {
  (void)now;
  // The closer you are, the more it hurts ("I didn't expect that from you").
  const float add = cfg::kEmoInsultHurt + cfg::kEmoInsultHurtLove * v_[kLove];
  v_[kHurt] = clampf(v_[kHurt] + add, 0.0f, 1.0f);
  if (v_[kHurt] > peakHurt_) peakHurt_ = v_[kHurt];
  if (v_[kHurt] >= cfg::kEmoSulk) scarredThisGrudge_ = false;
  v_[kJoy] *= 0.3f;
  v_[kExcite] *= 0.5f;
  v_[kSad] = clampf(v_[kSad] + 0.2f, 0.0f, 1.0f);
}

void Emotions::hit(uint32_t now, float strength) {
  (void)now;
  strength = clampf(strength, 0.0f, 1.0f);
  // Hit while happy: it didn't see it coming - more sad than scared ("why?!").
  const bool happy = v_[kJoy] >= cfg::kEmoJoyShow;
  v_[kSad] = clampf(v_[kSad] + (happy ? 0.35f : 0.1f) * strength, 0.0f, 1.0f);
  v_[kFear] = clampf(v_[kFear] + (happy ? 0.2f : 0.5f) * strength, 0.0f, 1.0f);
  v_[kHurt] = clampf(v_[kHurt] + cfg::kEmoHitHurt * strength, 0.0f, 1.0f);
  if (v_[kHurt] > peakHurt_) peakHurt_ = v_[kHurt];
  if (v_[kHurt] >= cfg::kEmoSulk) scarredThisGrudge_ = false;
  v_[kJoy] *= 1.0f - 0.6f * strength;
}

void Emotions::frightened(float strength) {
  v_[kFear] = clampf(v_[kFear] + clampf(strength, 0.0f, 1.0f), 0.0f, 1.0f);
  v_[kJoy] *= 0.7f;
}

void Emotions::thrilled(float amount) {
  v_[kExcite] = clampf(v_[kExcite] + amount, 0.0f, 1.0f);
  v_[kLonely] = clampf(v_[kLonely] - 0.5f * amount, 0.0f, 1.0f);
}

Emotions::Sorry Emotions::apologized(uint32_t now) {
  if (!hurtShows()) return Sorry::NothingToForgive;
  const bool pettedLately = anyPet_ && now - lastPetAt_ <= cfg::kEmoPetBeforeSorryMs;
  const float h = v_[kHurt];
  if (h < cfg::kEmoHurtSmall || (pettedLately && h < cfg::kEmoSulk)) {  // a small grudge, or petted first
    v_[kHurt] = scar_;
  } else if (h < cfg::kEmoSulk) {      // a real grudge: each sorry takes a part
    v_[kHurt] = clampf(h - cfg::kEmoSorryStep, scar_, 1.0f);
  } else if (pettedLately) {           // sulking, but petted first: a big step
    v_[kHurt] = clampf(h - cfg::kEmoSorryAfterPet, scar_, 1.0f);
  } else {                             // sulking: a sorry alone barely reaches it
    v_[kHurt] = clampf(h - cfg::kEmoSorrySulkStep, scar_, 1.0f);
  }
  if (hurtShows()) return Sorry::Softened;
  v_[kJoy] = clampf(v_[kJoy] + 0.3f, 0.0f, 1.0f);
  v_[kSad] = clampf(v_[kSad] - 0.3f, 0.0f, 1.0f);
  return Sorry::Forgiven;
}

void Emotions::forgiveAll() {
  v_[kHurt] = scar_;
  v_[kSad] = 0.0f;
  v_[kFear] = 0.0f;
  v_[kJoy] = 1.0f;
}

bool Emotions::hurtShows() const { return v_[kHurt] >= scar_ + cfg::kEmoHurtShow; }
bool Emotions::sulking() const { return v_[kHurt] >= cfg::kEmoSulk; }

Emotion Emotions::dominant() const {
  // How far each one is over the point where it shows on the face.
  const float over[kEmotionCount] = {
      v_[kJoy] - cfg::kEmoJoyShow,
      -1.0f,  // love: a background feeling, not a face of its own
      v_[kHurt] - scar_ - cfg::kEmoHurtShow,
      v_[kSad] - cfg::kEmoSadShow,
      v_[kLonely] - cfg::kEmoLonelyShow,
      v_[kFear] - cfg::kEmoFearShow,
      v_[kExcite] - cfg::kEmoExciteShow,
  };
  int best = -1;
  for (int i = 0; i < kEmotionCount; ++i)
    if (over[i] >= 0.0f && (best < 0 || over[i] > over[best])) best = i;
  return best < 0 ? Emotion::Count : static_cast<Emotion>(best);
}

float Emotions::valenceBias() const {
  return clampf(0.25f * v_[kJoy] - 0.45f * (v_[kHurt] - scar_) - 0.35f * v_[kSad] - 0.25f * v_[kLonely], -0.8f, 0.4f);
}

}  // namespace robot
