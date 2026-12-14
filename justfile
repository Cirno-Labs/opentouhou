CWD := `pwd`
HOST_USER_UID := `id -u`
HOST_USER_GID := `id -g`

import "tools/docker/docker.just"

mod replay

# List the recipes.
[group('misc')]
default:
    @just --list

# Build the games in the media image and othpatch in the othpatch image.
[group('build')]
_build platform image target: (_docker_build platform image) (_docker_run platform image "build" "--target" target)

# Build every game and othpatch for Linux (debug or release).
[group('build')]
build-linux target="debug": (_build "linux" "media" target) (_build "linux" "othpatch" target)

# Build every game and othpatch for Windows (debug or release).
[group('build')]
build-win target="debug": (_build "win" "media" target) (_build "win" "othpatch" target)

# Build every game for the web (debug or release), as <game>.js and .wasm.
[group('build')]
build-web target="debug": (_build "web" "media" target)

# Build the games for the web, then serve them on localhost (rate: Mbit/s, 0 for no limit).
[group('build')]
serve-web target="debug" port="8006" rate="0": (build-web target)
    tools/web/serve build/web/{{target}} --port {{port}} --rate {{rate}}

# The othpatch of the commit is built too, for the packages to carry when
# its version has no release.
[doc("Package every game for Linux into build/packages/ (debug or release).")]
[group('build')]
package-linux target="debug": (_build "linux" "othpatch" target) (_build "linux" "media" target) (_docker_run "linux" "media" "package" "--target" target)

# Package every game for Windows into build/packages/ (debug or release).
[group('build')]
package-win target="debug": (_build "win" "othpatch" target) (_build "win" "media" target) (_docker_run "win" "media" "package" "--target" target)

# Package every game with a web page into build/packages/ (debug or release).
[group('build')]
package-web target="debug": (_build "web" "media" target) (_docker_run "web" "media" "package" "--target" target)

# Write othpatch for Linux into build/packages/ (debug or release).
[group('build')]
package-othpatch-linux target="debug": (_build "linux" "othpatch" target) (_docker_run "linux" "othpatch" "package-othpatch" "--target" target)

# Write othpatch for Windows into build/packages/ (debug or release).
[group('build')]
package-othpatch-win target="debug": (_build "win" "othpatch" target) (_docker_run "win" "othpatch" "package-othpatch" "--target" target)

# Build the macOS dependencies into build/mac-deps (on a Mac).
[group('build')]
deps-mac:
    tools/mac/build deps

# Build every game and othpatch for macOS, arm64 and x86-64 (debug or release).
[group('build')]
build-mac target="debug":
    tools/mac/build build --target {{target}}

# Package every game for macOS into build/packages/ (debug or release).
[group('build')]
package-mac target="debug":
    tools/mac/build package --target {{target}}

# Write the universal othpatch for macOS into build/packages/ (debug or release).
[group('build')]
package-othpatch-mac target="debug":
    tools/mac/build package-othpatch --target {{target}}

# Run the unit tests on macOS.
[group('test')]
test-mac:
    tools/mac/build test

# Build one Linux game (debug) and run it, such as `just run th06 --data DIR`.
[group('build')]
[no-cd]
[positional-arguments]
run game *args: (_docker_build "linux" "media") (_docker_run "linux" "media" "build" "--target" "debug" "--only" ("o" + game))
    #!/usr/bin/env bash
    shift
    exec {{quote(justfile_directory())}}/build/linux/debug/o{{game}} "$@"

# Run the unit tests inside the Linux images (all, games or othpatch).
[group('test')]
test programs="all": (_test programs "")

# Do what test does, but run only the tests whose inputs changed since
# they last passed (see tools/run_tests --cached).
[group('test')]
test-changed programs="all": (_test programs "cached")

_test programs cached:
    #!/usr/bin/env bash
    set -euo pipefail
    # The cached path keys each test by the image too, which holds the
    # compiler and the system libraries.
    flags() {
        if [ -n {{quote(cached)}} ]; then
            echo "--cached --key=image:$(tools/docker/image tag linux "$1")"
        fi
    }
    case "{{programs}}" in
        all) ;;
        games | othpatch)
            image={{ if programs == "games" { "media" } else { "othpatch" } }}
            just _docker_build linux "$image"
            exec just _docker_run linux "$image" test $(flags "$image") ;;
        *) echo "Unknown programs {{programs}}: all, games or othpatch" >&2; exit 1 ;;
    esac
    # Runs both images at once. The media image runs the suites that
    # every build has, and the output of othpatch follows that of media.
    # The durations are checked once both are done: the check runs the
    # slow tests again, and a busy machine would slow them down.
    just _docker_build linux media
    just _docker_build linux othpatch
    log=$(mktemp)
    trap 'rm -f "$log"' EXIT
    just _docker_run linux othpatch test $(flags othpatch) --no-check-times --no-suite core --no-suite tools > "$log" 2>&1 &
    othpatch=$!
    media=0
    just _docker_run linux media test $(flags media) --no-check-times || media=1
    othpatch_status=0
    wait "$othpatch" || othpatch_status=1
    cat "$log"
    if [ "$media" = 0 ]; then
        just _docker_run linux media check-times || media=1
    fi
    if [ "$othpatch_status" = 0 ]; then
        just _docker_run linux othpatch check-times || othpatch_status=1
    fi
    exit $((media | othpatch_status))

# Build the Windows unit tests in the Windows images (all, games or othpatch).
[group('test')]
build-win-tests programs="all":
    #!/usr/bin/env bash
    set -euo pipefail
    case "{{programs}}" in
        all) just _build win media debug && just _build win othpatch debug ;;
        games) just _build win media debug ;;
        othpatch) just _build win othpatch debug ;;
        *) echo "Unknown programs {{programs}}: all, games or othpatch" >&2; exit 1 ;;
    esac

# Run the Windows unit tests under wine, when it is installed (all, games or othpatch).
[group('test')]
test-win programs="all": (_test-win programs "")

# Do what test-win does, but run only the tests whose inputs changed since
# they last passed (see tools/run_tests --cached).
[group('test')]
test-win-changed programs="all": (_test-win programs "cached")

_test-win programs cached:
    #!/usr/bin/env bash
    set -euo pipefail
    if ! command -v wine > /dev/null; then
        echo "wine is not installed, so the Windows unit tests do not run here" >&2
        exit 0
    fi
    just build-win-tests "{{programs}}"
    dirs=()
    case "{{programs}}" in
        all) dirs=(build/win/debug build/win/othpatch/debug) ;;
        games) dirs=(build/win/debug) ;;
        othpatch) dirs=(build/win/othpatch/debug) ;;
    esac
    # A test that starts wine while wine sets up its prefix or stops its
    # server can hang at exit, and runs in other checkouts share ~/.wine: the
    # tests get a prefix of this checkout, set up first, and one server that
    # stays up until they end. Wine slows every test down, so the timeouts
    # triple.
    export WINEPREFIX="$PWD/build/win/wineprefix"
    mkdir -p "$WINEPREFIX"
    wineserver -p
    trap 'wineserver -k' EXIT
    wineboot -i > /dev/null 2>&1
    # The cached path keys each test by the wine version too.
    flags=()
    if [ -n {{quote(cached)}} ]; then flags=(--cached "--key=wine:$(wine --version)"); fi
    tools/run_tests --wrapper wine --timeout-multiplier 3 --no-suite tools "${flags[@]}" "${dirs[@]}"

# Run the tests of the Python tools on this machine.
[group('test')]
test-tools:
    python3 -m unittest discover --start-directory tests/tools --pattern 'test_*.py'

# Run the checks on the whole tree.
[group('test')]
lint:
    prek -a

# Format the C code with clang-format and the Python tools with ruff.
[group('misc')]
format:
    #!/usr/bin/env sh
    # A hook that changes files fails, so a second run reports what is left.
    prek run --all-files clang-format ruff-format > /dev/null \
        || prek run --all-files clang-format ruff-format

# Print the version that a build of a program reports.
[group('misc')]
version program="th06":
    @tools/get_version {{program}}

# Print the unreleased changes of every program that has some.
[group('misc')]
changes:
    #!/usr/bin/env sh
    for changelog in docs/*/CHANGELOG.md; do
        program=$(basename "$(dirname "$changelog")")
        body=$(tools/output_changelog "$program" 2>/dev/null) || continue
        [ -n "$body" ] || continue
        printf '# %s\n\n%s\n\n' "$program" "$body"
    done

# Delete the build outputs.
[group('misc')]
clean:
    rm -rf build/

