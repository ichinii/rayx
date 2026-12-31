#include "rayx/detail/Tracer/Tracer.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "rayx/detail/Io/Error.h"
#include "rayx/detail/Io/Logging.h"
#include "rayx/detail/Model/model_api_to_ir.h"
#include "rayx/detail/Tracer/Backends.h"
#include "rayx/detail/Tracer/TracerImpl.h"

namespace {

using rayx::detail::Device;
using rayx::detail::ITracerImpl;

/**
 *  opens `device` on its own backend. a DeviceConfig only ever lists devices of backends that this
 *  build has, so every type that arrives here is covered by the backend table.
 */
std::shared_ptr<ITracerImpl> createTracerImpl(const Device& device) {
    switch (device.type) {
#define X(TYPE, TAG) \
    case TYPE:       \
        return std::make_shared<rayx::detail::TracerImpl<TAG>>(device.platformIndex);
        RAYX_DETAIL_FOR_EACH_COMPILED_BACKEND(X)
#undef X
        // a DeviceConfig never lists a device of a backend this build does not have, so reaching
        // this means the config and the backend table disagree
        default:
            throw rayx::InternalError() << "no backend to trace on a " << device.type << " device";
    }
}

}  // unnamed namespace

namespace rayx {

Tracer::Tracer(const DeviceConfig& deviceConfig) {
    const auto& device = deviceConfig.selectedDevice();

    RAYX_VERB << "creating tracer on device " << deviceConfig.selectedDeviceIndex() << " - " << device;

    m_impl = createTracerImpl(device);
}

Rays Tracer::trace(const model_api::Beamline& beamline, const TraceParams& traceParams) {
    const auto ir = detail::toIr(beamline);

    std::vector<std::string> names;
    for (const auto& child : beamline.objects) names.push_back(child.name);

    auto objectRecordMask = std::vector<bool>(names.size(), !traceParams.recordedObjects);
    if (traceParams.recordedObjects)
        for (const auto& name : *traceParams.recordedObjects) objectRecordMask[&beamline[name] - beamline.objects.data()] = true;

    auto rays        = m_impl->trace(ir, traceParams, objectRecordMask);
    rays.objectNames = std::move(names);
    return rays;
}

}  // namespace rayx
