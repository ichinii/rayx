/**
 *  @file
 *  @brief The one formula behind every ellipse, parabola and hyperbola given by its arms.
 */

#pragma once

#include "rayx/detail/Model/model_api.h"

namespace rayx::detail {

/**
 *  The surface whose points P all have the same path from the source S over P to the image I: |P - S| + |P - I| = p + q, where a
 *  virtual arm counts negative. That is an ellipsoid if both arms are real, a hyperboloid if one is virtual, and a paraboloid if one
 *  is infinite.
 *
 *  With S = p (0, sin(theta), -cos(theta)) and I = q (0, sin(theta), cos(theta)), taking the squares leaves
 *      x^2 + y^2 + z^2 - (z cos(theta) + y k sin(theta))^2 - 4 f sin(theta) y = 0.
 *
 *  @param focalLength f = 1 / (1 / p + 1 / q) [mm]; > 0 is concave
 *  @param asymmetry k = (q - p) / (q + p), 1 for a parallel exit and -1 for a parallel entrance
 *  @param grazingAngle theta [rad]
 *  @param a11 scales the curvature across the beam: 1 for a surface of revolution, 0 for a cylinder. The sagittal radius at the
 *      origin is 2 f sin(theta) / a11
 */
model_api::QuadricCurvature conicQuadric(double focalLength, double asymmetry, double grazingAngle, double a11);

}  // namespace rayx::detail
