# Writing documentation

This site is built from the Markdown files in `docs/` with [Material for MkDocs](https://squidfunk.github.io/mkdocs-material/). The
[reference](../reference/index.md) comes from the comments in the headers.

## Preview

Needs [uv](https://docs.astral.sh/uv/) and `doxygen`.

```bash
uv sync --locked --group docs
uv run mkdocs serve --livereload                        # http://127.0.0.1:8000
ENABLE_MKDOXY=false uv run mkdocs serve --livereload    # faster, without the reference
uv run mkdocs build --strict                            # as the CI does: a dead link is an error
```

## Where things are

| Path | What |
|---|---|
| `mkdocs.yml` | plugins, theme, extensions |
| `docs/.nav.yml` | the navigation. A new page must be listed there |
| `docs/guide/`, `sources/`, `elements/` | for users: understand, look up |
| `docs/development/` | for developers |
| `docs/res/<folder>/` | the figures of the pages in `docs/<folder>/` |
| `Scripts/figures/` | the scripts that draw them |
| `Scripts/mkdocs_hooks.py` | corrects the generated pages of the reference |

## How to write

1. **Code first, then text.** Read the implementation and the tests, and trace something small. Only write what you have verified. If the
   code surprises you, it may be a bug: file it.
2. **Short.** Plain words, short sentences, the point first. The first lines say what the page is about.
3. **Once.** Each fact has one home. Other pages link there.
4. **Pictures** where they explain faster than words, but not a table and a picture of the same thing.
5. **Link** a term to the page that explains it at its first use, with a relative path.
6. **One kind of text per page**: learning (Your first beamline), doing (Recipes), looking up (Sources, Elements), understanding (User
   guide, Architecture).
7. **Limitations** stand where the reader runs into them. A known bug is a `!!! warning` there, an entry in `bugs.md`, and a
   row in [Limitations](../limitations.md) if it changes results. Whoever fixes the bug removes all three.

A page about a type has: one line on what it is, a figure, a table of the fields with units, an example, limitations, and a link to the
reference. [Dipole source](../sources/dipole-source.md) is a good model.

### Examples

In Python first, then C++, in tabs. A choice of language holds for all pages. Pages for developers show C++ only. Compile and run each
C++ example. Lines have about 90 characters at most, comments a line of their own.

Show openly only what the page is about. The rest of a program goes into a collapsed `??? example "The whole program"`. Place objects with
the function `place` from [Placing objects](../guide/placement.md), not with a matrix written by hand.

The Python api is not released yet, so its examples begin with `# preview, not released yet`.

````md
=== "Python"

    ```python
    # preview, not released yet
    area = rayx.RectArea(width=50.0, height=200.0)
    ```

=== "C++"

    ```cpp
    const auto area = rayx::RectArea{.width = 50.0, .height = 200.0};
    ```
````

### Figures

Each figure is drawn by a script in `Scripts/figures/`, named like its page or folder. After a change of the code, draw them again with a
Release [build](building.md) of RAYX. Once RAYX is built, it takes about a minute:

```bash
uv run --with numpy Scripts/figures/all.py                  # all figures
uv run --with numpy Scripts/figures/all.py mirrors guide    # only those of two scripts
```

It brings RAYX up to date, traces the data, draws, and lists the files that changed. Look at these and commit them with the change. If a
figure changed and you do not know why, you may have found a bug.

A script draws with `figlib.py`, whose first lines show how. It writes one SVG for light and one for dark mode to `docs/res/`. If it plots a
trace, a C++ program of the same name beside it makes the data, which `all.py` compiles and runs.

```python
from figlib import *

f = F('elements/mirror', 480, 220, 'a ray is reflected by a mirror')
f.line(20, 180, 460, 180)
f.line(60, 40, 240, 180, 'a', arrow=True)
f.text(60, 30, 'ray', 'a')
f.save()
```

In the page:

```md
![what one sees](../res/elements/mirror-light.svg#only-light)
![what one sees](../res/elements/mirror-dark.svg#only-dark)
/// caption
Traced with 1 keV
///
```

- 480 px wide, text of at least 13 px. Look at both versions, and at the page on a phone.
- Draw x to the right, y up and z towards the viewer. The beam travels along z. In a side view, name the axes. Write +x and -x in the
  text, because "left" depends on where one stands.
- A plot shows data of a real trace or formula, and its caption says which.

### Units

Always with the number. [Units](../guide/index.md#units) lists them.

## Markup

The source of this page shows how each is written. More in the
[reference of Material](https://squidfunk.github.io/mkdocs-material/reference/).

=== "Math"

    `$n \lambda = 2 d \sin \theta$` gives $n \lambda = 2 d \sin \theta$. Use `$$` for a line of its own.

=== "Diagram"

    ````md
    ```mermaid
    graph LR
      A[Source] --> B{Hit?}
    ```
    ````

    ```mermaid
    graph LR
      A[Source] --> B{Hit?}
    ```

=== "Admonition"

    ```md
    !!! warning "Title"
        Indented by four spaces. `???` instead of `!!!` starts collapsed.
    ```

    !!! warning "Title"
        Indented by four spaces. `???` instead of `!!!` starts collapsed.

=== "Anchor"

    `## Random numbers { #random-numbers }` keeps links alive when the heading changes.

=== "Link to the reference"

    ```md
    [`Tracer`](../rayxLib/classrayx_1_1Tracer.md)
    ```

    The file names are those of [MkDoxy](https://mkdoxy.kubaandrysek.cz/): `::` becomes `_1_1`, `_` becomes `__`. Look them up in
    `.mkdoxy/` after a build.

A part of the reference can also be included in a page, with this [tag](https://mkdoxy.kubaandrysek.cz/snippets/):

=== "Tag"
    ```yaml
    ::: doxy.rayxLib.class.method
    name: rayx::Tracer
    method: Rays trace(const model_api::Beamline & beamline, const TraceParams & traceParams)
    ``` 
=== "Result"
::: doxy.rayxLib.Class.Method
name: rayx::Tracer
method: Rays trace(const model_api::Beamline & beamline, const TraceParams & traceParams)
indent_level: 4 

If the name or signature is wrong, the page shows an error with the names it knows.

## Publishing

Nobody uploads anything by hand. The CI builds the site with [mike](https://github.com/jimporter/mike), which keeps several versions side
by side on the branch `gh-pages`.

| Event | Workflow | Version |
|---|---|---|
| push to `master` | `deployDevDocs.yml` | `dev` |
| a [release](releases.md) | `release.yml` | its major version, and `latest` |
| pull request | `testMkdocsBuild.yml` | none, only builds with `--strict` |
