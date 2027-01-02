# Contributing to cov

Bug reports, feature requests and pull requests are all welcome. By taking part in the project, you agree to follow the [Code of Conduct](CODE_OF_CONDUCT.md).

## Project status

Cov is on its way to v1.0.0. The work left before that release is listed, in order, in the [Next steps](docs/roadmap.md#next-steps) section of the roadmap. Changes which bring the release closer take priority; larger ideas may have to wait until after it.

Until v1.0.0, commands, file formats and library APIs may still change between minor versions.

## Reporting issues

Search the [existing issues](https://github.com/mzdun/cov/issues) first, then use one of the [forms](https://github.com/mzdun/cov/issues/new/choose):

- **Bug report**: the most helpful part is a short list of commands which reproduces the problem.
- **Feature request**: describe the problem you are trying to solve, not only the solution.

## Proposing changes

Small fixes can go straight to a pull request. For anything larger, such as a new command, a new option or a change to a file format, open an issue first, so the design can be agreed on before you write the code. If you want to pick up an item from the roadmap, say so in its issue.

### Setting up

Cov uses submodules, so clone it with:

```sh
git clone --recurse-submodules https://github.com/mzdun/cov.git
```

The required tools and all the build steps are described in [Working with code](docs/building.md). In short:

```sh
# once, before the first build
./flow config --dbg
# also once, creates the local coverage repository
./build/downloads/bin/cov init

# before you change anything, and again every time the released version changes:
# report the coverage of the unmodified code and tag it as the baseline
./flow report --dbg
./build/downloads/bin/cov tag v0.32.0

# after your changes: build, run the tests, show the coverage since the baseline
./flow report --dbg
```

### Before you open a pull request

- `./flow report --dbg` passes, and new behavior and bug fixes are covered by tests.
- C++ code is formatted with clang-format, using the configuration from the repository.
- Code specific to one platform has its counterpart: cov supports both Windows and Linux, and is built with GCC, Clang and MSVC.
- Changes to commands, options or formats are reflected in [docs/](docs/).
- Messages shown to the user are in `data/strings/`, not in the code.
- Each commit is one logical change, described according to the [commit rules](COMMITS.md).
- The version and `CHANGELOG.md` are left alone. Both are updated from the commit messages during a release.

## License

Cov is available under the [MIT license](LICENSE). Contributions are accepted under the same terms.
