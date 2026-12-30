# AGENTS.md

Guidance for coding agents (and humans) working on **cov**.

> Code coverage presented locally

The project is managed with help by [Project Flow](https://pypi.org/project/proj-flow/), version 0.41.4 or newer. Building, testing and packaging go through the `flow` wrapper, which runs proj-flow steps one after another. Use the wrapper; do not call CMake or Conan directly unless you are debugging a single step.

## Tools

| Tool | Role |
| ------ | ------ |
| Python 3 | runs `.flow/flow.py`, which installs `proj-flow` into `.venv/` on first use |
| proj-flow | task runner: `./flow <command>` |
| CMake 4.2+ | build system; presets live in `CMakePresets.json` |
| Conan 2 | C++ dependencies from `conanfile.txt` (GoogleTest, {fmt} and others); libgit2 comes from the submodule in `external/libgit2`, and mbits-diags, lngs, semver and utfconv from the ones in `external/semver-workaround` |
| Ninja / MSBuild | generator on Linux / Windows (see `build_generator` in `.flow/matrix.yml`) |
| GCC, Clang, MSVC | compilers; C++23 with extensions off |
| clang-format | code style, configured in `.clang-format` |
| cpplint | C++ lint in CI, configured in `CPPLINT.cfg` |
| json-runner | runs the command line tests of `cov`; the `Download` step gets it, together with the latest released `cov` |

## Common commands

On Windows use `flow` (or `flow.cmd`) instead of `./flow`.

```sh
./flow list --all          # commands, aliases, run steps and matrix keys
./flow config --dbg        # Conan install + tool download + CMake configure, Debug; needed before the first build
./flow build --dbg         # build Debug
./flow report --dbg        # build, run tests and create a local cov report, Debug
./flow report --both       # same, for Debug and Release; Release has no coverage to report
./flow report --sane       # Debug with AddressSanitizer and UBSan, not available on Windows
./flow verify --rel        # build, test, sign, pack, store and unpack the packages, Release; with --dbg, also the coverage reports
DEV_CXX=clang ./flow run -s Conan,Download,CMake,Build,Test --dbg # Debug with Clang, Linux only
./flow run --dry-run --dbg # print what would run, do nothing
```

- `config`, `build`, `icons`, `report` and `verify` are aliases defined in `entry` of `.flow/config.yml`; each runs a fixed list of steps.
- `-D key=value` filters the build matrix in `.flow/matrix.yml` (keys: `compiler`, `build_type`, `sanitizer`, `os`). `sanitizer` is `on` or `off`. `--dbg`, `--rel`, `--both` and `--sane` are shortcuts for common `-D` sets; they use the default compiler of the system, or the one from `DEV_CXX`.
- The sanitizer builds share `build/debug` with the plain Debug build. After switching between them, run `config` again (e.g. `./flow run -s Conan,CMake,Build --dbg`): `build` alone keeps the previous configuration.
- `-E cutdown_os=on` limits the tests to a subset supported by CI runners. It sets a CMake option, so it needs to be there for the `CMake` step.
- `--official` limits the matrix to the release builds, by excluding everything listed in `.flow/official.yml`.
- Debug builds measure code coverage, except for the ones with Clang (`coverage` in `.flow/matrix.yml`). `COV_COVERAGE` adds the coverage flags for GCC; with MSVC, the tests run under Microsoft.CodeCoverage.Console from Visual Studio 2026 (preferred), or under OpenCppCoverage, if CMake did not find the first one. The `Test` step runs CTest through `cov collect --observe` instead of running it directly.
- The `Report` step adds the coverage to the local `cov` repository. The `Coveralls` step, which is a part of `verify`, but not of `report`, writes `build/artifacts/coverage/coveralls_<build_type>-with-<compiler>-on-<os>.json`, with `-and-sanitizer` at the end for the sanitizer builds.
- Both steps use the `strip-excludes` filter from `extras/filters`. It leaves out the lines with `GCOV_EXCL_*` markers and the lines which are empty or have only a single `}`, if they were never reached, e.g. because only an exception could get there. Anything else that no test is meant to reach needs a marker.
- With `NO_COVERAGE` set in the environment (to any value), flow drops the coverage from every build. Switching it on or off needs a new `config`.

Build trees go to `build/debug` and `build/release`. Test reports (JUnit XML) are written under `build/<config>/test-results/`.

## Layout

- `.flow/`
  - `flow.py` bootstraps the project: requires proj-flow 0.41.4 or newer and installs it into `.venv/`
  - `config.yml` lists extensions, run aliases (`entry`), compiler names, CMake variables and shortcuts
  - `matrix.yml` is the build matrix: compiler x build_type x sanitizer x os; `postproc` in `config.yml` trims it further for CI, e.g. there are no Clang and no sanitizer builds on Ubuntu 24.04
  - `official.yml` filters the matrix down to release builds (`--official`)
  - `cmake/` holds CMake modules; `common.cmake` has `add_cov_library()`, `add_cov_tool()`, `add_cov_ext()`, `add_cov_test()` and `add_win32_icon()`, as well as `add_to_coverage()`, which lists the directories measured and is already called for libraries and extensions; `cov_coverage.cmake` sets the coverage flags and is a copy made by `./flow cov setup`, so do not edit it here
  - `packages/` holds the CPack setup (TGZ/DEB on Linux, ZIP/WiX on Windows)
  - `extensions/cov_flow/` holds project-local proj-flow extensions (Python), most of them ported from pre-flow helper scripts: the Icons, BinInst, DevInst and Store steps and the `refresh-cert` command
- `flow`, `flow.cmd` are wrappers calling `.flow/flow.py`
- `CMakeLists.txt` is the top-level project; its options use the `COV_` prefix (all-capitals)
- `CMakePresets.json` has debug/release presets, with Ninja, Makefile and Visual Studio variants
- `conanfile.txt` lists Conan requirements
- `libs/`, the libraries and the `cov` executable; each directory is added in `libs/CMakeLists.txt`, except for `cli`, which the top-level `CMakeLists.txt` adds after `extras`
  - `cov-api` (repository, reports and libgit2 wrappers), `cov-core` and `cov-rt` (code shared by the commands), `app` (strings, tool startup, platform code), `c++filt`, `hilite` (syntax highlighting), `helpers` (`testing-lib`, used by the tests)
  - `cli/` is the `cov` executable: `src/cov/` has `main`, `src/builtins/` the built-in commands, `filters/` the Python report filters and `tests/` the command line tests
  - most of the libraries have
    - `include/` public headers
    - `src/` sources and private headers
    - `tests/` GoogleTest sources of `<library>-test`
- `extras/`, non-essential addons to `cov`, provided by this project as a set of core extensions (`cov collect`, `cov export`) and filters (`strip-excludes`), with their own libraries in `extras/libs/`
- `external/` holds third-party submodules
- `.covcollect.in`, `.covmodules` configure the local `cov` tool runs; the first one is filled in by CMake as `build/<config>/.covcollect`
- `data/icons/` and `data/assets/` icons, generated by `./flow icons`, and the installer artwork; `data/html/` styles, scripts and images of the HTML reports; `data/strings/` and `data/translations/` messages; `data/schemas/` JSON schemas
- `docs/` user documentation; `docs/building.md` describes the flow steps in detail
- `.github/workflows/` `build.yml` (matrix build) and `linter.yml`; `.github/linters/` configs used by super-linter
- `.github/ISSUE_TEMPLATE/` bug report and feature request forms; `CONTRIBUTING.md`, `CODE_OF_CONDUCT.md`
- `COMMITS.md` commit message rules

## Working with the code

- Every C++ file starts with the copyright and MIT license comment; headers use `#pragma once`. Format C++ with clang-format (CI uses version 19): tabs for indentation, lines up to 120 columns.
- Sources are listed by name in the `CMakeLists.txt` of their target, so add new files there. The GoogleTest sources are found with `file(GLOB)`: a new file in `tests/` needs only a new `config`. The exception is `extras/tests`, where they are listed by name.
- A new built-in command needs `libs/cli/src/builtins/builtin_<name>.cc` and an entry in `BUILTINS` of `libs/cli/CMakeLists.txt`.
- Command line behavior is tested with the JSON files in `libs/cli/tests/main-set/<set>/`; each has the arguments, the expected exit code and both outputs. A new set must be added to `TEST_SET` in `libs/cli/CMakeLists.txt`. `messages-pl/` checks the Polish messages, in the builds without coverage only.
- Messages shown to the user belong to `data/strings/*.lngs`, not to the code. The headers and sources in `strings/` are generated from them in the build directory. A new `.lngs` file needs an entry in `STRINGS` of the top-level `CMakeLists.txt`; the translations are the `.po` files in `data/translations/`.
- Code with separate Windows and POSIX versions must be kept working on both, and with GCC, Clang and MSVC.
- New behavior and bug fixes come with tests. Before handing the change over, run `./flow report --dbg` and check, that the new lines are covered.
- When commands, options, formats or build steps change, update `docs/`, too.

## Project Flow

- The minimum proj-flow version is set in `PROJ_FLOW_VERSION` of `.flow/flow.py`. Additional Python packages needed by local extensions go to `.flow/requirements.txt`.
- Steps come from the extensions listed in `extensions` of `.flow/config.yml`. A local extension under `.flow/extensions/` becomes active once its module is added there (for example `cov_flow` for the Icons step, which needs ImageMagick).
- `./flow <command> --help` documents every command and its arguments.

## Continuous integration

`build.yml` asks `./flow github matrix` for the list of builds and runs `./flow run` on each of them. To change the builds, change `.flow/matrix.yml` or `postproc` in `.flow/config.yml`, not the workflow.

Each Debug build with coverage uploads its part of the coverage to Coveralls as a parallel job, and the `./flow coveralls-finalize` job closes the Coveralls build and comments the summary on the PR. Sending anything to Coveralls needs the `COVERALLS_REPO_TOKEN` secret; without it, there is still the PR comment and the reports are kept as the `Coverage` artifact.

Releases are cut by hand: a maintainer runs `./flow github release`, which reads the commits since the last tag, bumps the version, also in the schemas and in the bug report form, updates the changelog, pushes the commit with a `v*` tag and drafts a GitHub release. The tag starts `build.yml`, which attaches the packages and publishes the release. Do not bump versions or edit the changelog by hand.

## Commits

Commit nothing unless asked to.

Do not add attribution of any kind: no `Co-Authored-By:`, `Generated with …` or similar trailers or footers in commit messages, PR descriptions, issues or comments, and no tool names or links in their place. Commits are authored by the person running the agent.

Follow [COMMITS.md](COMMITS.md): commit messages use Conventional Commits, and the commit history is the source of version bumps and the changelog. Keep one logical change per commit.
