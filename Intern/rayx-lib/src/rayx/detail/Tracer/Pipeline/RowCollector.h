/**
 *  @file
 *  @brief Copying one row of events, the events all rays of a batch have at one object, from the device to the result.
 *
 *  Owns its buffers like every stage, see RayGenerator.h.
 */

#pragma once

#include <algorithm>
#include <alpaka/alpaka.hpp>
#include <complex>
#include <cstdint>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "rayx/detail/Rays.h"
#include "rayx/detail/Tracer/Kernel/RaysView.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"

namespace rayx::detail {

/// the events of one row, in the slots of their rays. The attributes that are the same for the whole row, or follow from
/// the slot, are not read from the device
struct EventRow {
    RaysView state;
    const bool* isHit;  ///< which slots hold an event; nullptr: all
    int numSlots;

    int firstPathId;  ///< of slot 0; the others follow
    int pathEventId;
    int objectId;
    int sourceId;
};

/// the slots [begin, end)
struct SlotRange {
    int begin;
    int end;
};

/// appends rows of events to a rayx::Rays, leaving out the slots without an event
template <typename Acc>
class RowCollector {
  public:
    RowCollector(TraceQueue<Acc> q, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc)
        : q(std::move(q)), devHost(std::move(devHost)), devAcc(std::move(devAcc)) {}

    /// appends the attributes in `attrMask` of every event of `row` to `events`, ordered by path id. Returns the number of events
    int collect(const EventRow& row, const RayAttrMask attrMask, rayx::Rays& events) {
        const auto numEvents = findEvents(row);
        if (numEvents == 0) return 0;

        const auto isDense = numEvents == row.numSlots;

#define X(snake, upper_snake, camel, pascal, type) \
    if (containsAnyOf(attrMask, RayAttrMask::pascal)) appendColumn<RayAttr::pascal>(row, row.state.camel, numEvents, isDense, events.camel);
        RAYX_RAY_ATTRS(X)
#undef X

        return numEvents;
    }

    /// appends the attributes in `attrMask` of the events in `slots`, which hold one each, to `events`. The state need not
    /// hold the source id
    void collect(const RaysView& state, const SlotRange& slots, const int sourceId, const RayAttrMask attrMask, rayx::Rays& events) {
        const auto numEvents = slots.end - slots.begin;

        const auto append = [&]<RayAttr A, typename T>(std::integral_constant<RayAttr, A>, const T* const d_column, std::vector<T>& dst) {
            const auto offset = dst.size();
            if constexpr (A == RayAttr::SourceId) {
                dst.resize(offset + numEvents, sourceId);
            } else {
                dst.resize(offset + numEvents);
                copyToHost(dst.data() + offset, d_column + slots.begin, numEvents);
            }
        };

#define X(snake, upper_snake, camel, pascal, type)    \
    if (containsAnyOf(attrMask, RayAttrMask::pascal)) \
        append(std::integral_constant<RayAttr, RayAttr::pascal>{}, static_cast<const type*>(state.camel), events.camel);
        RAYX_RAY_ATTRS(X)
#undef X
    }

  private:
    /// counts the events of `row`; when there are gaps between them, h_slots lists the slots that hold one
    int findEvents(const EventRow& row) {
        if (!row.isHit) return row.numSlots;

        allocOptBufHost(devHost, h_isHit, row.numSlots);
        alpaka::memcpy(q, *h_isHit, alpaka::createView(devAcc, row.isHit, row.numSlots), row.numSlots);
        alpaka::wait(q);

        const auto* const isHit = alpaka::getPtrNative(*h_isHit);
        const auto numEvents    = static_cast<int>(std::count(isHit, isHit + row.numSlots, true));
        if (numEvents == row.numSlots) return numEvents;

        h_slots.clear();
        h_slots.reserve(static_cast<size_t>(numEvents));
        for (int i = 0; i < row.numSlots; ++i)
            if (isHit[i]) h_slots.push_back(i);
        return numEvents;
    }

    template <RayAttr A, typename T>
    void appendColumn(const EventRow& row, const T* const d_column, const int numEvents, const bool isDense, std::vector<T>& dst) {
        const auto offset = dst.size();

        if constexpr (A == RayAttr::PathEventId) {
            dst.resize(offset + numEvents, row.pathEventId);
        } else if constexpr (A == RayAttr::ObjectId) {
            dst.resize(offset + numEvents, row.objectId);
        } else if constexpr (A == RayAttr::SourceId) {
            dst.resize(offset + numEvents, row.sourceId);
        } else if constexpr (A == RayAttr::PathId) {
            dst.resize(offset + numEvents);
            for (int k = 0; k < numEvents; ++k) dst[offset + k] = row.firstPathId + (isDense ? k : h_slots[k]);
        } else if (isDense) {
            dst.resize(offset + numEvents);
            copyToHost(dst.data() + offset, d_column, numEvents);
        } else {
            auto& h_column = std::get<std::vector<T>>(h_columns);
            h_column.resize(row.numSlots);
            copyToHost(h_column.data(), d_column, row.numSlots);
            dst.resize(offset + numEvents);
            for (int k = 0; k < numEvents; ++k) dst[offset + k] = h_column[h_slots[k]];
        }
    }

    template <typename T>
    void copyToHost(T* const dst, const T* const src, const int n) {
        alpaka::memcpy(q, alpaka::createView(devHost, dst, n), alpaka::createView(devAcc, src, n));
        alpaka::wait(q);
    }

    TraceQueue<Acc> q;
    alpaka::DevCpu devHost;
    alpaka::Dev<Acc> devAcc;

    OptBufHost<bool> h_isHit;
    std::vector<int> h_slots;
    /// a column with its gaps, one buffer per type that ray attributes have
    std::tuple<std::vector<double>, std::vector<std::complex<double>>, std::vector<int32_t>, std::vector<rayx::EventType>, std::vector<rayx::RngCtr>>
        h_columns;
};

}  // namespace rayx::detail
