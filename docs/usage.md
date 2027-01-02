# Using cov in a project

There are three phases to

```plain
cov collect
cov report
cov show / export / serve
```

## Steps

1. Prepare `collect` config
   1. Decide, which parts of project needs reporting
   1. Inform `cov collect`, which compiler is used and where to find performance counters
   1. Automate with CMake or another build system
1. Prepare binaries to be observed
1. Clear any old performance counters
1. Observe inspected behavior
1. Collect data from performance counters
1. Report collected data
1. Present results

## Prepare collect config

### Decide, which parts of project needs reporting

`collect.include`, `collect.exclude`

`clang.exec`

### Inform `cov collect`, which compiler is used and where to find performance counters

`collect.compiler`

`collect.src-dir`, `collect.bin-dir`

### Automate with CMake

## Prepare binaries to be observed

### GCC

### Clang

### MSVC

`cov collect --observe` can use one of two tools. Both need the debug information.

- **Microsoft.CodeCoverage.Console**, installed with Visual Studio 2026. It instruments the programs, so they need to be linked with `/PROFILE`, and it is much faster, when the tests start many processes. It is used only if `.covcollect` has both the path to the tool and the list of programs to instrument. `.exe` is added to the names, which do not end with `.exe`, `.dll` or one of `msvc.known-extension`:

  ```ini
  [msvc]
      coverage-tool = C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/Extensions/Microsoft/CodeCoverage.Console/Microsoft.CodeCoverage.Console.exe
      exec = bin/my-app
      exec = bin/test/*
      exec = bin/my-module/*.pyd
      known-extension = pyd
  ```

  The programs are changed in place and restored after the observed command ends. If that was interrupted, the next `--clean` or `--observe` restores them. While they are instrumented, they need `static_covrun64.dll` next to them or on the `PATH`; the tool takes care of the programs listed in `exec`, but not of their copies.

  Plugins, which are DLLs with another extension, e.g. Python modules (`pyd`) or Apache modules (`so`), can be observed as well, while the program loading them needs no changes. Each extension needs its own `known-extension`; they are added to `exe` and `dll`, which are always known. CMake builds plugins as `MODULE` libraries, so `/PROFILE` must be added also to `CMAKE_MODULE_LINKER_FLAGS`, which `cov_setup_coverage()` leaves alone.

  The report has also the coverage of functions. As with the lines, the count is the number of programs, which visited the function, not the number of calls. A function starts at its first line with code.

  Functions with external linkage are looked up in the PDB of their program, so they have the mangled name and the parameters. Lambdas and anything in an anonymous namespace have no public symbol there; they are reported by the name alone, so their overloads differ only by the position. The same happens to all functions of a program, which is missing its PDB or was built again after it was observed, so create the report before the next build.

  The results are kept in two files next to each other: `cobertura.xml` with the lines and `cobertura.functions.xml` with the functions and their addresses. Without the second one, the functions are taken from `cobertura.xml`, without the parameters.

  The tool sends usage data to Microsoft by default. `cov collect` turns that off, by starting it with `DOTNET_COVERAGE_TELEMETRY_OPTOUT` set to `1`.
- **OpenCppCoverage**, used in any other case. It needs no changes in the build. It is looked for in `msvc.occ-dir`, by default `C:/Program Files/OpenCppCoverage`, and on the `PATH`. It reports only the lines, without the functions.

The tools do not agree on what is a line of code, so expect the coverage to change a little after switching.

## Clear any old performance counters

```plain
cov collect --preset debug --clear
```

## Observe inspected behavior

```plain
cov collect --preset debug --observe <tested-program>
```

```plain
cov collect --preset debug --observe ctest --preset debug
```

## Collect data from performance counters

```plain
cov collect --preset debug
```

The report names the current branch and commit. In a GitHub workflow, where the checkout is often detached, they are taken from the workflow instead:

- the branch is the one the workflow was started for; for a pull request, this is its source branch
- for a pull request, the commit is its last commit and not the temporary merge into the base branch. If that commit is not in the local repository, it is fetched from `origin`.

This is used only if the current commit is the one the workflow was started for, so any other repository on the same runner is not affected.

## Report collected data

```plain
cov report -f strip-excludes -p...
```

## Present results

```plain
cov show
```

```plain
cov show HEAD:src/package
```

```plain
cov show HEAD:src/package/entry.cc
```

```plain
cov export --html <dir>
```

```plain
cov export --json <file>
```

With `--json`, each build of the report goes to a separate file, in the same format `cov report` reads. The `<file>` has the list of them, with their properties and digests. For `out/report.json`, the builds are in `out/report-001.json`, `out/report-002.json` and so on. Files left from a previous export, which had more builds, are not removed.
