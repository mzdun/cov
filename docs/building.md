# Working with code

## Prerequisites

To configure the project:

- [Python 3.14](https://www.python.org/) to run all the tools and scripts, including `./flow`, which needs it on the `PATH` as `python`.
- [Conan 2.36](https://conan.io/) to get all the dependencies.
- [CMake 4.3](https://cmake.org/) to configure the build and to pack the binaries.

To build the project:

- On Windows, Visual Studio 2026.
- On Linux, GCC 15 and [Ninja 1.13](https://ninja-build.org/).

## Flow

Easiest way to get the binaries is to use flows. They are provided by [Project Flow](https://pypi.org/project/proj-flow/) and are also used by the GitHub workflow. The first call to `./flow` installs everything it needs in `.venv`, including the packages from `.flow/requirements.txt`, such as Conan.

```sh
./flow <command> <config-to-build>
```

### Commands

There are few specialized flows: **config**, **build**, **report** and **verify**, plus one general one, named simply **run**. Each performs a predefined set of steps, defined in `.flow/config.yml`, while `./flow run` performs all of them, or only the ones named after `-s`.

|Step|Meaning|`config`|`build`|`report`|`verify`|
|-|-|:-:|:-:|:-:|:-:|
|**Download**|Downloads **json-runner** and the latest released **cov** to `./build/downloads`.|✓||||
|**Conan**|Recreates `./build/conan` and puts Conan package references there.|✓||||
|**CMake**|Recreates `./build/${build_type}` and runs the `cmake` there.|✓||||
|**Icons**|Recreates the icons, see [below](#recreating-the-icons).|||||
|**Build**|Builds the project.||✓|✓|✓|
|**Test**|Runs `ctest`. In builds with coverage, it is observed by `cov collect`.|||✓|✓|
|**Coveralls**|In builds with coverage, writes a report for Coveralls to `./build/artifacts/coverage`.||||✓|
|**Report**|Puts the latest coverage into local instance of **cov**.|||✓|✓|
|**Sign**|On Windows, signs installable binaries.||||✓|
|**Pack**|Creates archives and installers.||||✓|
|**SignPackages**|On Windows, signs the MSI package.||||✓|
|**Store**|Copies the packages, test results and coverage to `./build/artifacts`.||||✓|
|**BinInst**|Extracts the ZIP/TAR.GZ to `./build/.local/`. Adding `./build/.local/bin` to $PATH should help with running latest build from the get-go.||||✓|
|**DevInst**|Extracts the development ZIP/TAR.GZ to `./build/.user/`.||||✓|

Add `--dry-run` to see the steps and the commands, without running them.

### Config

Config is taken from the `matrix` in `.flow/matrix.yml`. Currently, it is:

```yaml
matrix:
  compiler: [gcc, clang, msvc]
  build_type: [Release, Debug]
  sanitizer: [true, false]
  os: [ubuntu, windows]
```

Each key can be limited with `-D`, as in `-D build_type=Debug`. A key, which is not set, uses all of its values. This includes `os`, so calling any flow command without a config tries to build for all the systems.

To select only the usual builds, use one of the shortcuts, with `<os>` being the current system and `<comp>` being `gcc` on Linux, `msvc` on Windows, or whatever `DEV_CXX` environment variable contains:

|Shortcut|Expansion|
|--------|---------|
|`--dbg`|`-D` `os=<os>` `compiler=<comp>` `build_type=Debug` `sanitizer=OFF`|
|`--rel`|`-D` `os=<os>` `compiler=<comp>` `build_type=Release` `sanitizer=OFF`|
|`--both`|`-D` `os=<os>` `compiler=<comp>` `build_type=Debug` `build_type=Release` `sanitizer=OFF`|
|`--sane`|`-D` `os=<os>` `compiler=<comp>` `build_type=Debug` `sanitizer=ON`; not available on Windows|

To run `verify` over `./build/release` directory:

```sh
./flow verify --rel
```

To use Clang in Debug mode on Linux:

```sh
DEV_CXX=clang ./flow verify --dbg
```

## Building the code

### Configuration

```sh
./flow config --rel
```

### Compilation

```sh
./flow build --rel
```

### Packing archives/installers

Running either of below commands should leave the artifacts in `./build/artifacts/packages` directory.

```sh
./flow verify --rel
./flow run --rel -s Pack,Store
```

### Installing

The **BinInst** step only unpacks the package inside of `./build`. To install the code, CMake's `--install` should do the trick:

```sh
sudo cmake --install ./build/release [--prefix <install-dir>]
```

### Recreating the icons

The icons are part of the repository, so this is needed only after changing the code drawing them, in `.flow/extensions/cov_flow/icons`. It needs [ImageMagick](https://imagemagick.org/).

```sh
./flow icons
```

### Refreshing the certificate

The Windows binaries are signed with a self-signed certificate, valid for a year. This creates a new one in `signature.key`, which is used by local builds and must never be committed. It works on both Windows and Linux and needs OpenSSL 3; on Windows, the one from Git is used.

```sh
./flow refresh-cert --force
gh secret set SIGN_TOKEN < signature.key
```

The second command passes it to the GitHub workflow. In PowerShell, use `Get-Content signature.key | gh secret set SIGN_TOKEN` instead.
