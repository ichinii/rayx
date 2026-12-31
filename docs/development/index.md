# Development

For everybody who changes RAYX itself. To use it in a program, see [Installation](../installation.md).

## Your first week

1. **[Build](building.md)** with `-DRAYX_BUILD_TESTS=ON` and run the [tests](testing.md). See them pass before you change anything.
2. **Write a small program** against the library, as in [Your first beamline](../getting-started.md). Know what a
   [beamline, a trace and an event](../guide/index.md) are before you read the code behind them.
3. **Read the [architecture](architecture.md)**: what is where, and the rules that hold everywhere. Then
   [the three models](model-layers.md) and [the tracing pipeline](pipeline.md).
4. **Follow one ray in the [debugger](debugging.md)** through a mirror.
5. **Make a first change.** [Adding a behavior](extending.md#a-behavior) touches every layer once and is a good exercise, even if
   you throw the result away.

| You want to | Read |
|---|---|
| add a behavior, curvature, area, source or ray attribute | [Extending RAYX](extending.md) |
| make a trace faster, or know why it is fast | [Why it is fast](performance.md), then [the wavefront](wavefront.md) |
| know why the code is written the way it is | [Style guide](style-guide.md) |
| fix a known bug | [`bugs.md`](https://github.com/ichinii/rayx/blob/statically_typed_api_doc/bugs.md) in the repository |
| look up a type | [Reference](../reference/index.md) |
| write or fix a page like this one | [Writing documentation](documentation.md) |
| publish a version | [Releases](releases.md) |

## Pull requests

Work on a branch and open the pull request against `master`. Its history is linear: rebase, and squash commits that say nothing on
their own.

- [ ] formatted with `format.sh`, see the [style guide](style-guide.md#formatting)
- [ ] tests for what is new, in the [layer](testing.md#which-layer) they belong to; every test passes
- [ ] an entry under `## Unreleased` in `CHANGELOG.md`, if users of RAYX notice the change
- [ ] header comments and the pages in `docs/` are up to date
- [ ] no new `TODO`s: open an issue instead

The [CI](testing.md#continuous-integration) checks the build, the tests and the documentation. It also asks for a changelog entry.
That check does not block a merge: leave it red if users do not notice the change.

The Python bindings and the web app have [repositories of their own](../index.md#what-belongs-to-rayx).
