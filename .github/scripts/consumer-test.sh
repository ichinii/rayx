#!/usr/bin/env bash
# builds and runs the first program of docs/getting-started.md the way a project using rayx does: its
# CMakeLists.txt and main.cpp are taken from the page as they are, only the source of rayx is pointed at this checkout.
# so this checks the ways of including rayx that the docs offer, that rayx finds its data, and the page itself.
#   consumer-test.sh <mode> <rayx checkout> <empty work directory>
#   fetchcontent:          FetchContent from the checkout's HEAD, rayx as a shared library
#   subdirectory-static:   add_subdirectory(rayx), like a git submodule, rayx linked statically with rayx_copy_data
set -euo pipefail

mode=$1
rayx=$(realpath "$2")
work=$3
page=$rayx/docs/getting-started.md

mkdir -p "$work"
cd "$work"

# the first code block of a language on the page, which is indented there, inside the tab of a language
block() { awk -v lang="$1" '{ sub(/^    /, "") } $0 == "```" lang { inside = 1; next } inside && $0 == "```" { exit } inside { print }' "$page"; }
block cmake > CMakeLists.txt
block cpp > main.cpp
grep -q 'FetchContent_MakeAvailable(rayx)' CMakeLists.txt || { echo "the page has no FetchContent snippet"; exit 1; }
grep -q 'int main' main.cpp || { echo "the page has no program"; exit 1; }

case $mode in
fetchcontent)
    sed -i "s|GIT_REPOSITORY .*|GIT_REPOSITORY file://$rayx|; s|GIT_TAG .*|GIT_TAG $(git -C "$rayx" rev-parse HEAD))|" \
        CMakeLists.txt
    ;;
subdirectory-static)
    ln -s "$rayx" rayx
    sed -i '/^include(FetchContent)$/,/^FetchContent_MakeAvailable(rayx)$/c\set(RAYX_STATIC_LIB ON)\nadd_subdirectory(rayx)' \
        CMakeLists.txt
    echo 'rayx_copy_data(my_beamline)' >> CMakeLists.txt
    ;;
*)
    echo "unknown mode $mode"
    exit 1
    ;;
esac

echo "---- CMakeLists.txt"
cat CMakeLists.txt
echo "----"

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build

# run it from elsewhere: rayx has to find its data next to the library or the executable, not in the working directory
mkdir -p run
cd run
output=$(../build/my_beamline)
echo "$output"
expected="30000 events, 59.1 % of the light reaches the detector"
[[ $output == "$expected" ]] || { echo "expected: $expected"; exit 1; }
