#include <gtest/gtest.h>

#include <random>
#include <string>
#include <variant>
#include <vector>

#include "rayx/detail/Tracer/Kernel/Elements/AreaFns.h"

using rayx::detail::kernel::inArea;
using rayx::detail::kernel::passesArea;
namespace model_core = rayx::detail::model_core;

/**
 *  The search skips elements by passesArea, so it must hold for every ray that hits one: also for rays along an axis, where it divides by 0,
 *  and with one that starts in the middle of the area. It would be useless if it held for all others, too.
 */
TEST(Component_Areas, EveryRayThatHitsPassesTheArea) {
    std::mt19937 rng(1);
    const auto uniform = [&](const double min, const double max) { return std::uniform_real_distribution<double>(min, max)(rng); };

    const std::vector<model_core::Area> areas = {model_core::UnlimitedArea{}, model_core::RectArea{40, 60}, model_core::EllipseArea{40, 60},
                                                 model_core::TrapezoidArea{20, 40, 60}, model_core::TrapezoidArea{40, 20, 60}};
    for (const auto& area : areas) {
        SCOPED_TRACE("area " + std::to_string(area.index()));
        int hits = 0, skipped = 0;
        for (int i = 0; i < 100000; ++i) {
            auto position  = glm::dvec3(uniform(-60, 60), uniform(-60, 60), uniform(-60, 60));
            auto direction = glm::dvec3(uniform(-1, 1), uniform(-1, 1), uniform(-1, 1));
            if (i % 4 == 1) direction.x = 0;
            if (i % 4 == 2) direction.z = -0.0;
            if (i % 8 == 3) direction.x = direction.z = 0;
            if (i % 5 == 0) position.x = 0;
            if (i % 5 == 1) position.z = 0;
            if (i % 5 == 2) position.x = 20;  // on the edge
            direction = glm::normalize(direction);

            const double distance = -position.y / direction.y;
            const auto hitpoint   = position + distance * direction;
            const bool isHit      = distance > 0 && inArea(area, hitpoint.x, hitpoint.z);
            const bool passes     = passesArea(area, position, direction);
            if (isHit) { ASSERT_TRUE(passes) << "ray " << i; }
            hits += isHit;
            skipped += !passes;
        }
        EXPECT_GT(hits, 5000);
        if (!std::holds_alternative<model_core::UnlimitedArea>(area)) { EXPECT_GT(skipped, 20000); }
    }
}
