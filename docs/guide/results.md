# Results

A trace returns `Rays`: a table with one row per [event](index.md) and one column per attribute. An event is a ray leaving
its source or hitting an element.

## Columns

These are the names in Python and in files, in C++ `position_x` is `positionX`, a `std::vector`. All columns together take 144 bytes per
event.

| Column | Unit | Bytes | Meaning |
|---|---|---|---|
| `path_id` | | 4 | the ray: 0, 1, ... over all sources, in beamline order |
| `path_event_id` | | 4 | counts the recorded events of a ray from 0 |
| `position_x`, `_y`, `_z` | mm | 3 × 8 | where the event happened |
| `direction_x`, `_y`, `_z` | | 3 × 8 | unit vector, the direction the ray leaves with |
| `electric_field_x`, `_y`, `_z` | | 3 × 16 | complex amplitude the ray leaves with, at `Absorbed` the one it arrived with, see [Electric field and polarization](polarization.md) |
| `optical_path_length` | mm | 8 | distance travelled since the source |
| `energy` | eV | 8 | photon energy, the same for all events of a ray |
| `order` | | 4 | diffraction order at a grating or zone plate, otherwise 0 |
| `object_id` | | 4 | the object, as an index into the `objects` of the beamline |
| `source_id` | | 4 | the source the ray came from, likewise |
| `event_type` | | 4 | see [Event types](#event-types) |
| `rng_ctr` | | 8 | state of the ray's random numbers, for debugging |

Position, direction and field are in the coordinate system of the event's object. A detector is hit in its local xz plane:

![a detector with its local axes, x and z in its plane and y along the normal, and the hits of a beam](../res/guide/results-detector-light.svg#only-light)
![a detector with its local axes, x and z in its plane and y along the normal, and the hits of a beam](../res/guide/results-detector-dark.svg#only-dark)
/// caption
400 traced rays on a detector perpendicular to the beam
///

Global coordinates need the transform of the object, see [From local to global](poses.md#local-to-global).

### The events of one object

`id_by_name` holds the `object_id` of each object. Select the rows with it:

=== "Python"

    ```python
    # preview, not released yet
    at = rays.object_id == rays.id_by_name["detector"]
    print(rays.position_x[at].mean())
    ```

=== "C++"

    <!-- no-check -->

    ```cpp
    const int id = rays.idByName.at("detector");
    for (int i = 0; i < rays.size(); ++i)
        if (rays.objectId[i] == id) std::cout << rays.positionX[i] << "\n";
    ```

If you need the events of a few objects only, [record only those](tracing.md#what-is-recorded): it saves memory and time.

### Order of the rows

Rows are not grouped by ray. Within a [batch](tracing.md#batches), all emissions come first, then the first hits of all rays, then the
second, and so on. Among these, the hits on one element stand together. One batch follows the other. This order can change with any version, so
select rows by the columns, never by their position.

## Event types

| `event_type` | In files | When | Ends the path |
|---|---|---|---|
| `Emitted` | 1 | the ray leaves its source | |
| `HitElement` | 2 | the ray hits an element and goes on | |
| `Absorbed` | 4 | a [slit](../elements/slits-and-detectors.md#slits) stops the ray, by its blade or beamstop, or the ray hits an element [from behind](../elements/index.md#front-and-back) | yes |
| `BeyondHorizon` | 5 | the diffraction order does not exist for this ray at a [grating](../elements/gratings.md), [zone plate](../elements/zone-plates.md) or [asymmetrically cut crystal](../elements/crystals.md#asymmetric-cut) | yes |
| `TooManyEvents` | 6 | the ray reached [`maxEvents`](tracing.md#non-sequential) and would hit more | yes |

`Uninitialized` (0) and `FatalError` (3) are reserved; a trace does not produce them. The numbers are those of hdf5 files, csv
files hold the names.

Select the rays that arrive at an object and go on by its `object_id` and `event_type == rayx.EventType.HitElement`.

### How a path ends

| What happens | Sequential | Non-sequential |
|---|---|---|
| the ray misses an element | ends, no event | goes on to the next element ahead |
| nothing is ahead | ends, no event | ends, no event |
| `Absorbed` or `BeyondHorizon` | ends with this event | ends with this event |
| `TooManyEvents` | does not occur | ends with this event |
| a mirror, foil or crystal absorbs part of the light | goes on with a weaker field | goes on with a weaker field |

So the last event of a ray can also be `Emitted` or `HitElement`: the ray then left the beamline after this event. The direction and field of
`Absorbed` and `BeyondHorizon` are those of the arriving ray, its intensity is not 0. Leave these events out when you sum
the light behind an element. For the size of the beam in front of a slit, include `Absorbed`: a stopped ray is recorded
where it hit the blade.

## Intensity

The intensity of a ray is $I = |E_x|^2 + |E_y|^2 + |E_z|^2$, a weight without a unit: only ratios mean something. The transmission of
a beamline up to an element compares it with the emitted intensity $I_0$ of the same ray, averaged over all $N$ emitted rays:

$$
T = \frac{1}{N} \sum_{\text{arriving rays}} \frac{I}{I_0}
$$

[Transmission](recipes.md#transmission) has the code. A [dipole's](../sources/dipole-source.md) rays all start with $I_0 = 1$, other sources' with that
of their `polarization`. To count a dipole's photons instead of its power, see its [spectrum](../sources/dipole-source.md#spectrum).

## csv

`write_csv(path, rays)` writes one column per recorded attribute, `read_csv(path)` reads such a file. A complex attribute takes
two columns, `electric_field_x (real)` and `electric_field_x (imag)`. The cells are padded with spaces; pandas needs
`pd.read_csv(path, skipinitialspace=True)`.

## hdf5

Available if RAYX is [built with HDF5](../installation.md). `write_h5(path, rays, mask)` writes, `read_h5_rays`
reads. The layout is kept stable, so files stay readable in later versions:

| Dataset | Content |
|---|---|
| `rayx/events/<column>` | one per written attribute; complex values as a compound `{r, i}`, the event type as an enum |
| `rayx/num_events` | the number of events |
| `rayx/object_names` | the names of the objects, indexed by `object_id` |

To read a column without RAYX:

```python
import h5py

with h5py.File("rays.h5") as file:
    position_x = file["rayx/events/position_x"][:]
```

The mask defaults to all attributes and may only name recorded ones: pass `rays.attr_mask()` if you left some out. Empty
`Rays` are not written, only warned about. [Save and load](recipes.md#save-and-load) has an example.

Reference: [`Rays`](../rayxLib/structrayx_1_1Rays.md)
