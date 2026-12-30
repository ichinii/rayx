"""Makes a release of rayx, step by step: python Scripts/release.py [version] [--remote origin] [--branch master]

A release is a tag vX.Y.Z on the release branch. Pushing it runs .github/workflows/release.yml, which creates the
GitHub release, its notes taken from the version's section of CHANGELOG.md, and publishes the version's docs as latest.

The script checks before it changes anything: the branch, a clean working tree that equals the remote's, a version
above the last one, entries under "## Unreleased". It then turns "## Unreleased" into the version's section, sets the
version in CMakeLists.txt and flake.nix, commits, tags, and pushes commit and tag together, each step after a question.
"""

import argparse
import datetime
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

CHANGELOG = Path("CHANGELOG.md")
CMAKELISTS = Path("CMakeLists.txt")
FLAKE = Path("flake.nix")
RELEASE_FILES = [str(path) for path in (CHANGELOG, CMAKELISTS, FLAKE)]
UNRELEASED = "## Unreleased"
CMAKE_VERSION = re.compile(r"^project\(RAYX VERSION (\d+\.\d+\.\d+)\)$", re.MULTILINE)
FLAKE_VERSION = re.compile(r'^( *)version = "\d+\.\d+\.\d+";$', re.MULTILINE)
VERSION = re.compile(r"^v(\d+)\.(\d+)\.(\d+)$")


class Abort(Exception):
    pass


def git(*args, check=True):
    result = subprocess.run(["git", *args], text=True, capture_output=True)
    if check and result.returncode != 0:
        raise Abort(f"git {' '.join(args)} failed:\n{result.stderr.strip()}")
    return result.stdout.strip()


def ask(question):
    return input(f"{question} [y/N] ").strip().lower() in ("y", "yes", "j", "ja")


def step(title):
    print(f"\n== {title}")


def parse(version):
    match = VERSION.match(version)
    return tuple(map(int, match.groups())) if match else None


def unreleased_section(text):
    """the lines of the section "## Unreleased", up to the next "## " """
    lines = text.splitlines()
    if UNRELEASED not in lines:
        raise Abort(f"{CHANGELOG} has no line '{UNRELEASED}'")
    start = lines.index(UNRELEASED) + 1
    end = next((i for i in range(start, len(lines)) if lines[i].startswith("## ")), len(lines))
    return "\n".join(lines[start:end]).strip()


def check_repository(remote, branch):
    step("repository")
    branch_now = git("rev-parse", "--abbrev-ref", "HEAD")
    if branch_now != branch:
        raise Abort(f"on branch '{branch_now}', a release is made from '{branch}'")
    if git("status", "--porcelain"):
        raise Abort("the working tree has changes, commit or stash them first")
    print(f"fetching {remote} ({git('remote', 'get-url', remote)})")
    git("fetch", "--tags", remote, branch)
    head, remote_head = git("rev-parse", "HEAD"), git("rev-parse", f"{remote}/{branch}")
    if head != remote_head:
        raise Abort(f"'{branch}' differs from '{remote}/{branch}': pull or push first, the release is the remote's state")
    print(f"ok: '{branch}' is clean and equals '{remote}/{branch}'")


def last_version():
    tags = [t for t in git("tag", "--list", "v*").splitlines() if parse(t)]
    return max(tags, key=parse) if tags else None


def choose_version(last, given):
    step("version")
    print(f"last release: {last or 'none'}")
    if given:
        version = given
    else:
        major, minor, patch = parse(last) if last else (0, 0, 0)
        options = {"patch": f"v{major}.{minor}.{patch + 1}", "minor": f"v{major}.{minor + 1}.0", "major": f"v{major + 1}.0.0"}
        print("  " + ", ".join(f"{name}: {v}" for name, v in options.items()))
        answer = input("new version (patch, minor, major or vX.Y.Z): ").strip()
        version = options.get(answer, answer)
    if not version.startswith("v"):
        version = "v" + version  # the release workflow runs for tags v*, a tag without the v releases nothing
    if not parse(version):
        raise Abort(f"'{version}' is no version vMAJOR.MINOR.PATCH")
    if last and parse(version) <= parse(last):
        raise Abort(f"{version} is not above the last release {last}")
    if git("tag", "--list", version):
        raise Abort(f"the tag {version} exists already")
    print(f"ok: {version}")
    return version


def check_changelog(last):
    step("changelog")
    section = unreleased_section(CHANGELOG.read_text())
    if not section:
        raise Abort(f"'{UNRELEASED}' in {CHANGELOG} is empty: describe what changed for users of rayx")
    print(f"'{UNRELEASED}' in {CHANGELOG}:\n")
    print(section)
    since = f"{last}..HEAD" if last else "HEAD"
    print(f"\nthe commits since {last or 'the beginning'}, look for a change the changelog misses:\n")
    print(git("log", "--first-parent", "--format=  %h %s", since) or "  none")
    if not ask("\nis every change that users notice in the changelog?"):
        raise Abort("complete the changelog in a pull request first")


def check_ci():
    step("CI")
    if not shutil.which("gh"):
        print("gh is not installed, check the CI of this commit on GitHub yourself")
        if not ask("is the CI of this commit green?"):
            raise Abort("wait for a green CI")
        return
    result = subprocess.run(["gh", "run", "list", "--commit", git("rev-parse", "HEAD"), "--json", "name,status,conclusion",
                             "-q", '.[] | "\\(.name) \\(.status) \\(.conclusion)"'], text=True, capture_output=True)
    runs = result.stdout.strip().splitlines() if result.returncode == 0 else []
    for run in runs:
        print(f"  {run}")
    if not runs or any(not run.endswith(" completed success") for run in runs):
        print("not every workflow of this commit is green" if runs else "no workflow runs found for this commit")
        if not ask("release anyway?"):
            raise Abort("wait for a green CI")
    else:
        print("ok: every workflow of this commit is green")


def update_files(version):
    step("files")
    changelog = CHANGELOG.read_text()
    today = datetime.date.today().isoformat()
    CHANGELOG.write_text(changelog.replace(f"\n{UNRELEASED}\n", f"\n{UNRELEASED}\n\n## {version} - {today}\n", 1))

    cmake = CMAKELISTS.read_text()
    if len(CMAKE_VERSION.findall(cmake)) != 1:
        raise Abort(f"{CMAKELISTS} has not exactly one line 'project(RAYX VERSION X.Y.Z)'")
    CMAKELISTS.write_text(CMAKE_VERSION.sub(f"project(RAYX VERSION {version[1:]})", cmake))

    flake = FLAKE.read_text()
    if len(FLAKE_VERSION.findall(flake)) != 1:
        raise Abort(f"{FLAKE} has not exactly one line 'version = \"X.Y.Z\";'")
    FLAKE.write_text(FLAKE_VERSION.sub(rf'\g<1>version = "{version[1:]}";', flake))

    print(git("--no-pager", "diff", "--stat"))
    print(git("--no-pager", "diff", "--", str(CMAKELISTS), str(FLAKE)))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version", nargs="?", help="vX.Y.Z, asked for if not given")
    parser.add_argument("--remote", default="origin", help="the remote of the release, default origin")
    parser.add_argument("--branch", default="master", help="the release branch, default master")
    args = parser.parse_args()

    # paths are relative to the repository's root
    root = subprocess.run(["git", "rev-parse", "--show-toplevel"], text=True, capture_output=True).stdout.strip()
    if not root:
        raise Abort("not inside the rayx repository")
    os.chdir(root)

    check_repository(args.remote, args.branch)
    last = last_version()
    version = choose_version(last, args.version)
    check_changelog(last)
    check_ci()

    # the files are changed from here on: any failure or no restores them, the working tree was clean
    changed = True
    try:
        update_files(version)
        if not ask(f"commit these changes and tag them as {version}?"):
            raise Abort("nothing committed")
        git("commit", "--quiet", "-m", f"release {version}", "--", *RELEASE_FILES)
        git("tag", "-a", version, "-m", f"rayx {version}")
        changed = False
    except BaseException:
        if changed:
            git("checkout", "--", *RELEASE_FILES)
            print(f"restored {', '.join(RELEASE_FILES)}")
        raise

    step("push")
    push = ["git", "push", "--atomic", args.remote, args.branch, version]
    print(f"committed and tagged {version}. pushing both runs the release workflow: the GitHub release and the docs")
    if ask(f"push now: {' '.join(push)}?"):
        subprocess.run(push, check=True)
        print(f"\nreleased {version}. follow the release workflow: gh run list --workflow release.yml")
    else:
        print(f"not pushed. to release later: {' '.join(push)}")
        print(f"to undo instead: git tag -d {version} && git reset --hard HEAD~1")


if __name__ == "__main__":
    try:
        main()
    except Abort as error:
        print(f"\naborted: {error}", file=sys.stderr)
        sys.exit(1)
    except KeyboardInterrupt:
        print("\naborted", file=sys.stderr)
        sys.exit(1)
