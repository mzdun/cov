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

- **Microsoft.CodeCoverage.Console**, installed with Visual Studio 2026. It instruments the programs, so they need to be linked with `/PROFILE`, and it is much faster, when the tests start many processes. It is used only if `.covcollect` has both the path to the tool and the list of programs to instrument, without `.exe`:

  ```ini
  [msvc]
      coverage-tool = C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/Extensions/Microsoft/CodeCoverage.Console/Microsoft.CodeCoverage.Console.exe
      exec = bin/my-app
      exec = bin/test/*
  ```

  The programs are changed in place and restored after the observed command ends. If that was interrupted, the next `--clean` or `--observe` restores them. While they are instrumented, they need `static_covrun64.dll` next to them or on the `PATH`; the tool takes care of the programs listed in `exec`, but not of their copies.

  The tool sends usage data to Microsoft by default. `cov collect` turns that off, by starting it with `DOTNET_COVERAGE_TELEMETRY_OPTOUT` set to `1`.
- **OpenCppCoverage**, used in any other case. It needs no changes in the build. It is looked for in `msvc.occ-dir`, by default `C:/Program Files/OpenCppCoverage`, and on the `PATH`.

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
cov export --html
```
