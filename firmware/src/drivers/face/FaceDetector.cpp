// The detectors follow Espressif's human_face_detect component (esp-dl v3.3.11, MIT License,
// Copyright (c) 2021 Espressif Systems (Shanghai) Co., Ltd.), adapted to load the models from
// arrays in flash instead of Kconfig/partitions.
#include "drivers/face/FaceDetector.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include <list>

#include "dl_detect_base.hpp"
#include "dl_detect_espdet_postprocessor.hpp"
#include "dl_detect_mnp_postprocessor.hpp"
#include "dl_detect_msr_postprocessor.hpp"
#include "drivers/face/FaceModels.h"

namespace drv {

const char* faceModelName(FaceModel m) { return m == FaceModel::Espdet ? "espdet" : "msr"; }

namespace {

constexpr float kMarkScore = 0.2f;  // MNP's bar when it only adds the 5 points to a known face

bool loaded(dl::Model* m) { return m && !m->get_inputs().empty() && !m->get_outputs().empty(); }

// ESPDet-Pico: one stage, 224x224 input (letterboxed), RGB order.
class Espdet : public dl::detect::DetectImpl {
 public:
  bool ok = false;
  void setScore(float s) { m_postprocessor->set_score_thr(s); }
  Espdet(float scoreThr, float nmsThr) {
    m_model = new dl::Model(reinterpret_cast<const char*>(kFaceEspdetModel), fbs::MODEL_LOCATION_IN_FLASH_RODATA);
    ok = loaded(m_model);
    if (!ok) return;
    m_model->minimize();
    m_image_preprocessor = new dl::image::ImagePreprocessor(m_model, {0, 0, 0}, {255, 255, 255});
    m_image_preprocessor->enable_letterbox({114, 114, 114});
    m_postprocessor = new dl::detect::ESPDetPostProcessor(m_model, m_image_preprocessor, scoreThr, nmsThr, 10,
                                                          {{8, 8, 4, 4}, {16, 16, 8, 8}, {32, 32, 16, 16}});
  }
};

// MSR stage 1: proposes candidate face boxes over the whole image (BGR order).
class Msr : public dl::detect::DetectImpl {
 public:
  bool ok = false;
  void setScore(float s) { m_postprocessor->set_score_thr(s); }
  Msr(float scoreThr, float nmsThr) {
    m_model = new dl::Model(reinterpret_cast<const char*>(kFaceMsrModel), fbs::MODEL_LOCATION_IN_FLASH_RODATA);
    ok = loaded(m_model);
    if (!ok) return;
    m_model->minimize();
    m_image_preprocessor = new dl::image::ImagePreprocessor(m_model, {0, 0, 0}, {1, 1, 1}, true);
    m_postprocessor = new dl::detect::MSRPostprocessor(
        m_model, m_image_preprocessor, scoreThr, nmsThr, 10,
        {{8, 8, 9, 9, {{16, 16}, {32, 32}}}, {16, 16, 9, 9, {{64, 64}, {128, 128}}}});
  }
};

// MNP stage 2: looks closer at each candidate and keeps the real faces.
class Mnp {
 public:
  bool ok = false;
  void setScore(float s) { post_->set_score_thr(s); }
  Mnp(float scoreThr, float nmsThr) {
    model_ = new dl::Model(reinterpret_cast<const char*>(kFaceMnpModel), fbs::MODEL_LOCATION_IN_FLASH_RODATA);
    ok = loaded(model_);
    if (!ok) return;
    model_->minimize();
    pre_ = new dl::image::ImagePreprocessor(model_, {0, 0, 0}, {1, 1, 1}, true);
    post_ = new dl::detect::MNPPostprocessor(model_, pre_, scoreThr, nmsThr, 10, {{1, 1, 0, 0, {{48, 48}}}});
  }
  ~Mnp() {
    delete post_;
    delete pre_;
    delete model_;
  }
  std::list<dl::detect::result_t>& run(const dl::image::img_t& img, std::list<dl::detect::result_t>& candidates) {
    post_->clear_result();
    for (auto& c : candidates) {
      const int cx = (c.box[0] + c.box[2]) >> 1;
      const int cy = (c.box[1] + c.box[3]) >> 1;
      const int side = DL_MAX(c.box[2] - c.box[0], c.box[3] - c.box[1]);
      c.box[0] = cx - (side >> 1);
      c.box[1] = cy - (side >> 1);
      c.box[2] = c.box[0] + side;
      c.box[3] = c.box[1] + side;
      c.limit_box(img.width, img.height);
      pre_->preprocess(img, c.box);
      model_->run();
      post_->postprocess();
    }
    post_->nms();
    return post_->get_result(img.width, img.height);
  }

 private:
  dl::Model* model_ = nullptr;
  dl::image::ImagePreprocessor* pre_ = nullptr;
  dl::detect::MNPPostprocessor* post_ = nullptr;
};

struct Impl {
  Espdet* espdet = nullptr;
  Msr* msr = nullptr;  // update 52.1: loaded only when FACEMODEL=MSR asks for it
  Mnp* mnp = nullptr;
};

}  // namespace

bool FaceDetector::begin() {
  if (impl_) return espdetOk_ || msrOk_;
  Impl* impl = new Impl();
  impl_ = impl;
  // Update 52.1: ESPDet + MNP (MNP adds the 5 points ESPDet doesn't give). MSR — the other
  // detector — only if FACEMODEL=MSR asks for it: both at once took too much memory.
  auto internal = [] { return static_cast<int>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)); };
  int before = internal();
  impl->espdet = new Espdet(0.5f, 0.7f);  // Espressif's defaults
  espdetOk_ = impl->espdet->ok;
  espdetKb_ = (before - internal()) / 1024;  // (update 53.1: what each one takes)
  before = internal();
  impl->mnp = new Mnp(0.5f, 0.5f);
  mnpOk_ = impl->mnp->ok;
  mnpKb_ = (before - internal()) / 1024;
  if (!espdetOk_) loadMsr();  // ESPDet didn't load: the other one, after all
  if (model_ == FaceModel::MsrMnp && !msrOk_) model_ = FaceModel::Espdet;
  return espdetOk_ || msrOk_;
}

bool FaceDetector::loadMsr() {
  Impl* impl = static_cast<Impl*>(impl_);
  if (!impl) return false;
  if (!impl->msr) impl->msr = new Msr(0.5f, 0.5f);
  msrOk_ = impl->msr->ok && mnpOk_;
  return msrOk_;
}

void FaceDetector::end() {
  Impl* impl = static_cast<Impl*>(impl_);
  if (!impl) return;
  delete impl->espdet;
  delete impl->msr;
  delete impl->mnp;
  delete impl;
  impl_ = nullptr;
  espdetOk_ = msrOk_ = mnpOk_ = false;
  espdetKb_ = mnpKb_ = -1;
}

void FaceDetector::setModel(FaceModel m) {
  if (m == FaceModel::MsrMnp && impl_ && !msrOk_) loadMsr();
  model_ = m;
  if (!has(model_)) model_ = m == FaceModel::Espdet ? FaceModel::MsrMnp : FaceModel::Espdet;
}

void FaceDetector::setThresholds(float stage1, float stage2) {
  Impl* impl = static_cast<Impl*>(impl_);
  if (!impl) return;
  if (espdetOk_) impl->espdet->setScore(stage1);
  if (msrOk_) impl->msr->setScore(stage1);
  if (mnpOk_) impl->mnp->setScore(stage2);
  stage2_ = stage2;
}

bool FaceDetector::detectWith(FaceModel m, const uint8_t* px, int width, int height, bool rgb888, FaceBox& out) {
  diag_ = FaceDiag();
  if (!impl_ || !has(m) || !px || width <= 0 || height <= 0) return false;
  const uint32_t t0 = millis();
  Impl* impl = static_cast<Impl*>(impl_);
  dl::image::img_t img;
  img.data = const_cast<uint8_t*>(px);
  img.width = static_cast<uint16_t>(width);
  img.height = static_cast<uint16_t>(height);
  img.pix_type = rgb888 ? dl::image::DL_IMAGE_PIX_TYPE_RGB888
                        : (littleEndian_ ? dl::image::DL_IMAGE_PIX_TYPE_RGB565LE : dl::image::DL_IMAGE_PIX_TYPE_RGB565BE);

  std::list<dl::detect::result_t>* faces = nullptr;
  if (m == FaceModel::Espdet) {
    faces = &impl->espdet->run(img);
    diag_.candidates = static_cast<int>(faces->size());
    for (const auto& f : *faces) diag_.bestCandidate = f.score > diag_.bestCandidate ? f.score : diag_.bestCandidate;
  } else {
    std::list<dl::detect::result_t>& candidates = impl->msr->run(img);
    diag_.candidates = static_cast<int>(candidates.size());
    for (const auto& c : candidates) diag_.bestCandidate = c.score > diag_.bestCandidate ? c.score : diag_.bestCandidate;
    faces = &impl->mnp->run(img, candidates);
  }
  const dl::detect::result_t* best = nullptr;
  for (const auto& f : *faces)
    if (!best || f.score > best->score) best = &f;
  diag_.faces = static_cast<int>(faces->size());
  diag_.bestFace = best ? best->score : 0.0f;
  diag_.ms = millis() - t0;
  if (!best) return false;
  // The box may reach past the picture when the face is cut off at an edge: count what is visible.
  const float x0 = best->box[0] < 0 ? 0.0f : static_cast<float>(best->box[0]);
  const float x1 = best->box[2] > width ? static_cast<float>(width) : static_cast<float>(best->box[2]);
  const float y0 = best->box[1] < 0 ? 0.0f : static_cast<float>(best->box[1]);
  const float y1 = best->box[3] > height ? static_cast<float>(height) : static_cast<float>(best->box[3]);
  out.cx = (x0 + x1) * 0.5f / width * 2.0f - 1.0f;
  out.cy = (y0 + y1) * 0.5f / height * 2.0f - 1.0f;
  out.size = x1 > x0 ? (x1 - x0) / width : 0.0f;
  out.score = best->score;
  out.marks = false;
  // The 5 points: MSR+MNP already has them; for ESPDet, MNP looks once more at its box
  // (~6-10 ms), with a low bar — the face is already known to be there.
  const dl::detect::result_t* marked = best->keypoint.size() >= 10 ? best : nullptr;
  if (!marked && mnpOk_) {
    std::list<dl::detect::result_t> one;
    one.push_back(*best);
    impl->mnp->setScore(kMarkScore);
    std::list<dl::detect::result_t>& r = impl->mnp->run(img, one);
    impl->mnp->setScore(stage2_);
    for (const auto& f : r)
      if (f.keypoint.size() >= 10 && (!marked || f.score > marked->score)) marked = &f;
  }
  if (marked) {
    out.marks = true;
    out.markScore = marked->score;
    for (int i = 0; i < 5; ++i) {
      out.mx[i] = marked->keypoint[2 * i] / static_cast<float>(width) * 2.0f - 1.0f;
      out.my[i] = marked->keypoint[2 * i + 1] / static_cast<float>(height) * 2.0f - 1.0f;
    }
  }
  return true;
}

}  // namespace drv
