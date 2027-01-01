#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Supply effective masses at the contact point, including any native weighting.
float RncContactSpeed(float massA, float speedA, float massB, float speedB);
enum { RNC_CONTACT_SUM, RNC_CONTACT_MEAN };
float RncContactRebound(float center, float speed, float elasticity, int form);
void RncContactFriction(float center, float massA, float speedA, float massB, float speedB,
                        float limit, int limitSecond, float* impulseA, float* impulseB);

float RncContactSlipSquared(float lateral, float forward);
enum { RNC_TRACTION_LOSS_FIRST, RNC_TRACTION_NORMALIZE_FIRST };
void RncContactTraction(float* lateral, float* forward, float adhesion,
                        float loss, float magnitude, int order);

#ifdef __cplusplus
}
#endif
