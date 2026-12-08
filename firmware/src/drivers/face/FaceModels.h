// Embedded face detection models (see FaceModels.cpp / FaceModelEspdet.cpp for origin and license).
#pragma once
#include <cstddef>
#include <cstdint>

extern const uint8_t kFaceMsrModel[];   // MSR+MNP stage 1: candidate faces
extern const size_t kFaceMsrModelSize;
extern const uint8_t kFaceMnpModel[];   // MSR+MNP stage 2: refine each candidate
extern const size_t kFaceMnpModelSize;
extern const uint8_t kFaceEspdetModel[];  // ESPDet-Pico 224: one stage (update 18)
extern const size_t kFaceEspdetModelSize;
extern const uint8_t kFaceReferenceJpg[];  // Espressif's test picture: exactly one face (FACETEST)
extern const size_t kFaceReferenceJpgSize;
