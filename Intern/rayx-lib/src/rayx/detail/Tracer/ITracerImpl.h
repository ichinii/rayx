#pragma once

#include <vector>

#include "rayx/detail/Model/model_ir.h"
#include "rayx/detail/Rays.h"

namespace rayx {
// defined in Tracer/Tracer.h, which includes this header
struct TraceParams;
}  // namespace rayx

namespace rayx::detail {

class ITracerImpl {
  public:
    virtual ~ITracerImpl() = default;

    /// `objectRecordMask`: per object, whether its events are recorded: TraceParams::recordedObjects by index
    virtual rayx::Rays trace(const model_ir::Beamline& beamline, const rayx::TraceParams& traceParams, const std::vector<bool>& objectRecordMask) = 0;
};

}  // namespace rayx::detail
