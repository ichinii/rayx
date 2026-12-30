#include "rayx/detail/Tracer/Kernel/Elements/Cubic.h"

namespace rayx::detail::kernel {

ALPAKA_FN_ACC
glm::dvec3 rotateIntoCubic(const glm::dvec3& __restrict v, const double psi) {
    const double c = glm::cos(psi);
    const double s = glm::sin(psi);
    return glm::dvec3(v.x, v.y * c - v.z * s, v.z * c + v.y * s);
}

}  // namespace rayx::detail::kernel
