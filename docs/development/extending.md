# Extending RAYX

What to touch to add a behavior, a curvature, an area, a source or a ray attribute, in the order in which the compiler asks for it. Paths are below
`Intern/rayx-lib/src/rayx/detail/`. Read [the three models](model-layers.md) first.

After adding a `.cpp` file, [run CMake again](building.md#good-to-know). Otherwise the library still links, and your program fails with
an undefined reference.

## A behavior { #a-behavior }

The example is a gray filter that lets a ray pass with a given probability.

1. **`Model/model_api.h`**: the struct, with a comment per field: what it is, unit, valid range. Add it to `Behavior`.

    ```cpp
    /// lets each ray pass with probability `transmission`, and absorbs the others
    struct GrayFilterBehavior {
        double transmission;  ///< in [0, 1]
    };
    ```

2. **`Model/model_ir.h`**: the same struct without the comments. Add it to `Behavior`.
3. **`Model/model_api_to_ir.cpp`**: a `toIr` overload above the one for `Behavior`, and the new number of alternatives in that
   function's `static_assert`. A [material](../guide/materials.md) becomes an index with `ctx.registerMaterial`.

    ```cpp
    model_ir::GrayFilterBehavior toIr(Context&, const model_api::GrayFilterBehavior& behavior) {
        const auto& [transmission] = behavior;
        return model_ir::GrayFilterBehavior{.transmission = transmission};
    }
    ```

4. **`Tracer/model_core.h`**: `using GrayFilterBehavior = model_ir::GrayFilterBehavior;`. Add it to `Behavior`.
5. **`Tracer/model_ir_to_core.h`**: nothing, unless the struct holds a `std::vector`. Then it needs a struct of its
   own in `model_core.h` and a `toCore` overload above the one for `Behavior`, as `MirrorBehavior` has.
6. **`Tracer/Kernel/Elements/Collision.h`**: the number in the `static_assert` of `deflects`. Add the behavior there if rays go straight on, as
   behind this filter.
7. **`Tracer/TraceBeam.cpp`**: how the ideal ray goes on, a lambda next to those of the other behaviors:
   `[](const model_ir::GrayFilterBehavior&) { return Leaving{}; }`.
8. **`Tracer/Kernel/Elements/Behave.h`**: the physics, and a branch in both versions of `behave`: the template for one behavior, and the one for
   the variant, with the number in its `static_assert`.

    ```cpp
    ALPAKA_FN_ACC inline void behaveGrayFilter(Ray& __restrict ray, const model_core::GrayFilterBehavior& __restrict filter) {
        ray.order = 0;
        if (ray.rng.nextDouble() >= filter.transmission) terminateRay(ray.event_type, EventType::Absorbed);
    }
    ```

The [wavefront](wavefront.md) then has a kernel of its own for the behavior.

The ray arrives in the element's frame, already moved to the hit. A function that needs the normal takes `col` and reads `col.normal`: a unit
vector on the side the ray comes from, slope error included. The function sets

- `ray.direction`, a unit vector
- `ray.electric_field`, transverse to the new direction, see below
- `ray.order`, the diffraction order, 0 if there is none

A behavior without a law for the polarization has to choose one:

- **`rotateFieldWithDirection(field, before, after)`** keeps the handedness of circular light. This fits gratings and slits, and mirrors at
  grazing angles: gold keeps it almost completely up to 0.2 rad.
- **`2 (n·E) n - E`**, with `n = col.normal`, is an ideal conductor. It reverses the handedness at every angle. Real mirrors do so only above
  45°, towards normal incidence.

One ray stays one ray. To split a beam, send each ray one way at random. In sequential tracing the rays that go the other way then miss
the next element and end, so trace non-sequentially.

| You forgot | The compiler says |
|---|---|
| the `toIr` overload | `use of deleted function 'toIr(Context&, const T&) [with T = ...GrayFilterBehavior]'` |
| `model_core::Behavior` | `use of deleted function 'toCore(Ctx&, const T&)'` |
| `deflects` | `static assertion failed: deflects knows every Behavior alternative` |
| `TraceBeam.cpp` | `no matching function for call to '__invoke(rayx::detail::overload<...Scene::behind...` |
| a branch in `behave` | `static assertion failed: behave handles every Behavior alternative` |
| the branch for the variant, but you raised the number | **nothing.** The `Pipeline_Wavefront` tests print `invalid behavior type!` for each ray |

**Tests.** Add an element with it to `mixedBeamline` in `tests/invariant/RayState.cpp`. This checks directions, fields, energies and
intensities. Extend the list `names` there. Add a case to `Pipeline_NonSequentialEquivalence`, and the behavior to
`Pipeline_Wavefront.EveryBehavior`. Compare with a closed form in `tests/analytic/`: here, that the passed
fraction equals `transmission` within `K_SIGMA` standard errors.

**Also**: a page and a row in the table of [Elements](../elements/index.md#behaviors), the changelog, and `translateElement` in `Io/Rml/RmlElements.cpp` if
RAY-UI has such an element.

## A curvature

Each shape has one struct per way to give it, see [Curvatures](../elements/curvatures.md#one-shape-several-structs). A tuple in
`Model/model_api.h` lists those of one shape, for example `SphereTypes`. The variant `Curvature` and the concept `SphereCurvature` come
from these lists.

**Another way to give a shape there is**, for example a sphere by its curvature $1 / R$:

1. **`Model/model_api.h`**: the struct, added to the list, here `SphereTypes`.
2. **`Model/model_api_convert.h`, `.cpp`**: a `toMain` overload that turns it into the shape's main struct, the one the others return, too.
3. In the same files, a `fromMain` overload that gives the new struct. If the shape leaves something open, it takes that as an argument.
4. **`Model/model_api_to_ir.cpp`**: the number of api curvatures in the `static_assert` of `toIr(Context&, const model_api::Curvature&)`.

The lowering itself stays as it is: it starts from the main struct. **Tests**: there and back in `tests/component/Curvatures.cpp`, and a line in
`Analytic_Curvatures.RepresentationsOfAShapeTraceTheSame`.

**A new shape of second order.** The example is a parabola across the beam, $x^2 = 2 R y$. No kernel code is needed:

1. **`Model/model_api.h`**: the struct, added to `Curvature`.
2. **`Model/model_api_to_ir.cpp`**: a `toIr` overload that returns a quadric, and the number of api curvatures in the `static_assert` of
   `toIr(Context&, const model_api::Curvature&)`.

    ```cpp
    model_ir::Curvature toIr(Context& ctx, const model_api::SagittalParabolaCurvature& curv) {
        const auto& [radius] = curv;
        auto quadric         = model_api::QuadricCurvature{};
        quadric.front        = model_api::QuadricFront::Negative;
        quadric.a11          = 1;
        quadric.a24          = -radius;
        return toIr(ctx, quadric);
    }
    ```

For $a_{24} < 0$ the front is `Negative`, see [Quadric](../elements/curvatures.md#quadric).

**With its own intersection**, for any other surface:

1. **The models**, as for a behavior: the struct in `model_api.h` and `model_ir.h`, `toIr` with both numbers in the `static_assert`, a `using`
   in `model_core.h`.
2. **`Tracer/Kernel/Elements/Collision.h`**: an overload of `getCollision` that finds the hit, and a branch in the `findCollision` for the
   variant, with the number in its `static_assert`. The [wavefront](wavefront.md) then has a kernel of its own for the curvature.

    ```cpp
    ALPAKA_FN_ACC inline OptCollisionPoint getCollision(
        const glm::dvec3& __restrict rayPosition,
        const glm::dvec3& __restrict rayDirection,
        const model_core::SagittalParabolaCurvature& __restrict curvature,
        const model_core::Area&) {
    ```

| Your function | Its caller |
|---|---|
| works in the element's frame | brings the ray there |
| returns the hit and the unit normal, of either sign | takes +y for the front, turns the normal against the ray, adds the slope error |
| returns `std::nullopt` for a miss and for a hit behind the ray | ends the ray, or tries the next element |
| picks one hit if there are several | checks the area. A second hit inside the area is not tried |

An iteration needs a limit on its steps. Return `std::nullopt` when it is reached.

**Tests.** `Invariant_Mirror`: the hits lie on the surface, and the rays reflect about its normal. `Analytic_Curvatures`: the focus is where
theory says. `Pipeline_NonSequentialEquivalence`: both modes agree. `Pipeline_Wavefront.EveryCurvature`: add it. Document it in
[Curvatures](../elements/curvatures.md).

## An area

The example is a ring between two circles.

1. **`Model/model_api.h`, `Model/model_ir.h`**: the struct, added to `Area`.
2. **`Model/model_api_to_ir.cpp`**: a `toIr` overload above the one for `Area`, and the number in its `static_assert`.
3. **`Tracer/model_core.h`**: only a `using` for the struct. `Area` itself is the one of `model_ir`.
4. **`Tracer/Kernel/Elements/AreaFns.h`**: branches in `inArea` and `areaBoundingBox`, and the number in the `static_assert` at the top.

    ```cpp
    if (const auto* ring = std::get_if<model_core::RingArea>(&area)) {
        const double d2 = 4.0 * (x * x + z * z);
        return ring->innerDiameter * ring->innerDiameter <= d2 && d2 <= ring->outerDiameter * ring->outerDiameter;
    }
    ```

The `static_assert` in `AreaFns.h` fails until you have looked at it. It cannot tell whether you extended both functions.

To allow the area as a [slit](../elements/slits-and-detectors.md#slits)'s opening, add it to `DiffractiveArea` as well. Then
`behaveSlit` needs a law of diffraction for it.

**Tests.** `Invariant_Area` in `tests/invariant/Geometry.cpp` checks that hits lie inside, and that rays outside miss. Document it in
[Areas](../elements/areas.md).

## A source

The example is a parallel beam from a rectangle.

1. **`Model/model_api.h`**: the struct, with `numRays` like the others. Where the source stands is not part of it. Add it to `SourceTypes`.
2. **`Model/model_ir.h`**: the same, and `globalTransform`. `numRays` must exist here, `toCore` reads it.
3. **`Model/model_api_to_ir.cpp`**: a `toIr` overload above the one for `Object`, and the number in that function's `static_assert`.
4. **`Tracer/model_core.h`**: a struct with only what a ray needs, without `globalTransform` and `numRays`. Add it to `Source`.
5. **`Tracer/model_ir_to_core.h`**: a `toCore` overload. Compute here what is the same for all rays.
6. **`Tracer/Kernel/Sources/ParallelSource.h`**: `genRay`, which makes one ray in the source's frame.

    ```cpp
    ALPAKA_FN_ACC inline Ray genRay(const int rayPathIndex, const int objectId, const model_core::ParallelSource& __restrict source,
                                    Rng& __restrict rng) {
        const auto x     = rng.nextDouble(-0.5, 0.5) * source.width;
        const auto y     = rng.nextDouble(-0.5, 0.5) * source.height;
        const auto frame = frameFromAngles(0.0, 0.0);  // phi, psi. The ray's axes as columns, frame[2] is its direction
        const auto field = localToGlobalElectricField(LocalElectricField(source.polarization[0], source.polarization[1]), frame);
        return Ray{glm::dvec3(x, y, 0.0), frame[2], source.photonEnergy, 0.0, field, std::move(rng),
                   rayPathIndex, SOURCE_PATH_EVENT_ID, 0, objectId, objectId, EventType::Emitted};
    }
    ```

7. **`Tracer/Kernel/Sources/Source.h`**: a branch in `genRay`, and the number in its `static_assert`.

The compiler reports the same mistakes as for a behavior: a missing `toIr` or `toCore` calls a deleted function, a missing branch
fails the `static_assert`.

**Tests.** The distributions of position, angle and energy in `tests/analytic/Sources.cpp`, and the source in `Pipeline_Batching`.
RAY-UI's counterpart belongs in `translateSource` in `Io/Rml/RmlSources.cpp`. Document it in [Sources](../sources/index.md).

## A ray attribute

The example is the grazing angle at a hit.

1. **`Rays.h`**: a line at the end of `RAYX_RAY_ATTRS`, with a `\` behind the line before it. It generates the column, the mask, the names, the device buffers, and the csv and
   hdf5 columns. The text at the end describes it, in the [reference](../rayxLib/structrayx_1_1Rays.md) and in `rayAttrDocs`.

    ```cpp
    X(grazing_angle, GRAZING_ANGLE, grazingAngle, GrazingAngle, double, "the angle between the arriving ray and the surface [rad]")
    ```

2. **`Tracer/Kernel/Ray.h`**: a member at the end of `Ray`, and its line in `mapRayAttr`.
3. **`Tracer/Kernel/Sources/*.h`**: the value at the emission, at the end of each `return Ray{...}`.
4. **`Tracer/Kernel/Elements/Bounce.h`**: add it to `SEQUENTIAL_STATE_ATTRS`, and set it in `applyHit`, or in the `behave*` functions if it
   depends on the behavior.

    ```cpp
    ray.grazing_angle = glm::asin(glm::abs(glm::dot(ray.direction, col.normal)));  // before behave turns the ray
    ```

    If the new value needs the one before, load it in `shadeElement`: a sequential kernel reads only the attributes it uses.

5. **`Tracer/Kernel/Elements/Trace.h`**: the same in `traceSequential` and `traceNonSequential`, the
   [megakernel](wavefront.md#megakernel) that the tests compare with. The normal there is `col->point.normal`.
6. **`Io/CsvWriter.cpp`, `Io/H5Writer.cpp`**: only for a type that no attribute has yet.

| You forgot | The compiler says |
|---|---|
| the line in `mapRayAttr` | `static assertion failed: missing mapping of ray attribute to Ray member` |
| a source | warning: `missing initializer for member 'Ray::grazing_angle'`, the value is then 0 |
| `SEQUENTIAL_STATE_ATTRS` | `static assertion failed: a new ray attribute belongs into SEQUENTIAL_STATE_ATTRS` |
| setting it | **nothing.** The attribute keeps the value from the emission. If only the megakernel lacks it, the `Pipeline_Wavefront` tests fail |

Each attribute costs memory in every ray, even if it is [not recorded](pipeline.md#memory). The mask has 32 bits, 18 are used.

**Tests.** Fill the column in `makeAllAttributes` in `tests/component/RayIo.cpp`, which checks the csv and hdf5 round trip. Check its
values in `tests/invariant/`.

## Before you finish

- Build with `-DRAYX_WERROR=ON`: several of the hints above are only warnings.
- Kernel code must also compile with nvcc, see the [rules for kernel code](pipeline.md#kernel-rules).
- Trace it once in both modes and look at the numbers.
