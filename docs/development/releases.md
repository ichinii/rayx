# Releases

A release is a tag `vX.Y.Z` on `master`, and nothing more: RAYX is used from source, so there are no binaries. Pushing the tag starts the
rest.

```mermaid
graph TD
  A["changelog entries<br>in every pull request"] --> S["python Scripts/release.py"]
  S -->|commit and tag| T["release.yml"]
  T --> G["GitHub release<br>notes from CHANGELOG.md"]
  T --> D["documentation<br>of the version, as latest"]
```

## Making one

On an up to date `master` without local changes:

```bash
python Scripts/release.py          # asks for the version
python Scripts/release.py v1.2.0
```

The script asks before it commits and before it pushes. Until then nothing leaves your machine.

1. It checks that the branch is `master`, clean, and equal to the remote.
2. It checks the version, which must be above the last tag.
3. It shows the section `## Unreleased` and the commits since the last release. Look for a change that is missing. An empty section
   stops the release.
4. It checks the CI of the commit, if [`gh`](https://cli.github.com/) is installed.
5. It turns `## Unreleased` into the section of the version, sets the version in `CMakeLists.txt`, commits and tags.
6. After your yes, it pushes commit and tag together.

`version` in `flake.nix` is not changed by the script. Update it in a pull request before.

If you say no to the push, the script prints the command to push later, and the one to undo the release.

## Version numbers

`major.minor.patch`. The documentation keeps one version per major number: `v1.2.3` replaces the pages of `v1.2.2` and shows as
`v1.2.3`. `v2.0.0` gets pages of its own next to `v1`, and becomes `latest`.

| Tag | GitHub release | Documentation |
|---|---|---|
| `v1.2.0` | yes | becomes `v1` and `latest` |
| `v1.2.0-rc1`, pushed by hand | marked as pre-release, notes from `## Unreleased` | unchanged |
| none, a push to `master` | no | `dev` |

The script makes no pre-releases, as it accepts only `vX.Y.Z`.

## The changelog

`CHANGELOG.md` is for users. Say what they notice and what they must change, not how it was done. The GitHub release adds the list of
merged pull requests by itself.
