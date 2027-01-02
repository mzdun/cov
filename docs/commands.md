# Cov

Coverage visualization system living in your git repository.

## Revision names

Names in Cov are largely simplified, compared to Git. They can be:

- `<oid>`, long or short; it has up to 40 digits if the Git repository uses SHA-1 and up to 64 if it uses SHA-256
- `<refname>`
- `<rev>^0`, `<rev>^1` or `<rev>^`, meaning either the report itself, or it's parent.
- `<rev>~[<n>]`, where `<rev>~3` means `<rev>^^^`.

If a command allows a range, either `..<rev>`, `<rev>..` or `<rev>..<rev>` (but not `..`) is allowed. In case of missing edge, `HEAD` is used.

A reference may lead to another one, any number of times. If they lead back to themselves, the commands which need a report end with an error and change nothing. When it is `HEAD`, which cannot be followed, use `cov checkout` to point it to another branch.

## Commands

- **Setup and Config**: config, module, ~~help~~ \
  `cov config [-h] [<file-options>]`
  - `<name> [<value>]`
  - `--add <name> <value>`
  - `--get <name>`
  - `--get-all <name>`
  - `--unset <name>`
  - `--unset-all <name>`
  - `-l | --list`

  The **cov config** is basically **git config**, but working on cov-specific config files.

  `cov module [-h]`
  - `[<git-commit>]`
  - `--add <name> <dir>`
  - `--remove <name> <dir>`
  - `--remove-all <name>`

  Modules are used by **git show** to organize source files into groups. Calling **cov module** without any argument will show the modules configured in current Git work directory; calling it with name of a commit will show the modules associated with this reference.

  **Add** adds a new directory to a named module, **remove** removes a directory (and if this was the last one in a module, module is also removed); finally, **remove-all** removes all directories of a module, with the module itself.

- **Creating a Repository**: init \
  `cov init [-h] [--git-dir <dir>] [--force] [directory]`

    Calling **cov init** without any arguments will lookup current Git common directory and attempt to initialize Cov repo inside the `.git/.covdata`. Adding either **--git-dir \<directory>** or **directory** will help locating the Git common directory, unless they are _both_ added and the **directory** is not child of Git's working directory.

    In that case, the Cov repo is still pointing to that Git, but it is created outside of it. E.g. each of:

    ```sh
    cov -C git/project/subdir init
    cov init --git-dir git/project/subdir
    cov init git/project/subdir
    cov init --git-dir git/project/subdir git/project
    ```

    will create Cov repository inside `git/project/.git/.covdata`, while

    ```sh
    cov init --git-dir git/project/subdir coverage/project
    ```

    will create Cov repository inside `coverage/project`, pointing back to `git/project/.git`. It also leaves a link to the new repository in `git/project/.git/.covdata`, so the other commands can find it, when they are called from `git/project`. The link is a text file with `covdata: <path>`, where the path is relative to `git/project/.git`.

    If there already is a repository or a link in `git/project/.git/.covdata`, nothing is created, unless **--force** is used. It replaces a link, but not the repository the link leads to; a repository placed directly in `.covdata` is removed, together with its reports.

    When both are given, but the **directory** is inside of Git's working directory, **cov init** warns that the directory is ignored.

- **Basic Snapshotting**: report, reset \
  `cov report [-h]`
  - `<report-file> [-f <filter>] [-p <property>=<value> ...] [--amend] [--add]`
  - `--remove <build>`
  - `--remove -p <property>=<value> ...`

  This command adds a new report to the report list. It it like **git add** and **git commit** rolled into one and just like **commit**, it normally adds the report on top of exiting history, unless there is an **--amend** parameter. In this case, it tries to replace current tip of the history with updated report.

  The _report file_ format is a JSON described by the [report-schema.json](../data/schemas/report-schema.json), but it can be filtered from other formats by **-f \<filter\>** argument. Currently, the **cov report** has filters for Cobertura and Coveralls.

  A report which repeats the current one is not added. To be a repetition, it must come from the same commit and branch, have the same build properties and the same files, with the same lines and functions visited. The number of visits may differ. With **--amend**, the new report is compared with the parent of the current one, and the current one stays in place, if there are no changes.

  A report can have more than one build, each with its own set of properties. With **--add**, the new build is added to the current report, instead of starting a new one; both must be based on the same Git commit and branch, and the files they share must have the same contents, except for the line endings. A file can be a part of only some of the builds. A build with the same properties is replaced, unless it covers exactly the same code: then there is nothing to change. Together with **--amend**, the new build is compared with the parent report instead of the current one. If the parent is based on the same Git commit and already has a build with the same properties, covering exactly the same code, the current report is left as it is, even if its own build is different; to replace that build anyway, take it out with **--remove** first and then use **--add** alone. Otherwise, the new build replaces the one from the current report.

  With **--remove**, builds are removed from the current report. The command prints properties of the removed builds. Removing every build is an error.

  - `--remove -p <property>=<value> ...` removes all the builds having every one of the properties. Finding nothing to remove is not an error.
  - `--remove <build>` removes only the build with this id, as shown by **cov log** and **cov show**. The id can be shortened to at least 4 digits, if no other build in the report starts with them. It is an error, if there is no such build in the current report.

  The id is needed, when the properties of one build are a subset of the properties of another. For a report with these two builds:

  - `os=linux`
  - `os=linux`, `compiler=gcc`

  `cov report --remove -p os=linux` removes too much: both builds have this property, so both of them match, and there is no set of properties which matches only the first one. The second one can be removed with `-p compiler=gcc`, but the first one only with its id.

  Both **--add** and **--remove** replace the current report with an updated one, which has the same parent.

  `cov reset [-h] <report>`

  The **cov reset** commands moves the `HEAD` of current branch to some other revision.

- **Branches and Tags**: branch, tag, checkout \
  `cov branch [-h] [--color <when>]`
  - `[--force] <name> [<start-point>]`
  - `--list [<pattern>...]`
  - `--delete <name>`
  - `--show-current`

  `cov tag [-h]`
  - `[--force] <name> [<start-point>]`
  - `--list [<pattern>...]`
  - `--delete <name>`

  `cov checkout [--detach|-b|--orphan] <name> [<start-point>]`

  Again, **cov branch**, **cov tag** and **cov checkout** are simplified versions of **git branch**, **git tag** and **git checkout**, respectively, but instead of Git data, they work on Cov data.

- **Inspection and Comparison**: log, show, serve  _(soon)_\
  `cov log [-h] [<options>] [<revision-range>|<revision>]`

  Lists all reports reachable from **\<revision>**. Alternatively, lists all reports reachable from right side to **\<revision-range>**, but not reachable from left side.

  `cov show [-h] [<options>] [<revision-range>|<revision>][:<path>] [-m <module>] [-p <property>=<value>...]`\
  `cov show [-h] [<options>] [<revision-range>|<revision>] [-m <module>] [-p <property>=<value>...] [--] <path>`

  Shows changes reported in **\<revision>**. Alternatively, shows difference in coverage since left side of **\<revision-range>** until report on right side of the range. When the revision (or revision range) has a path attached to it, the report is either limited to a given directory, or coverage of a file is presented (depending on what the path points to).

  For instance, to show changes between cov tags **v0.16.0** and **v0.17.0**:

  ```sh
  cov show v0.16.0..v0.17.0
  ```

  To limit the report to only files under **lib/** and also only those grouped inside module **SUPPORT**:

  ```sh
  cov show v0.16.0..v0.17.0:lib/ --module SUPPORT
  ```

  To show coverage of **src/main.cpp** from latest report:

  ```sh
  cov show HEAD:src/main.cpp
  ```

  This is the entire file with its counters. To see only the lines which are not covered, or whose coverage changed, limit the report to that file with `--`. It can be left out, if there is a revision before the path. These show the same things:

  ```sh
  cov show HEAD -- src/main.cpp
  cov show HEAD src/main.cpp
  cov show -- src/main.cpp
  ```

  In case of a directory, `:` and `--` mean the same.

  As in the tables, the file is compared with the left side of the **\<revision-range>** or, in case of a single **\<revision>**, with the parent of that report. The line with `change`, missing if nothing changed, sums up the lines whose coverage is different and each of them has its older count in front of the current one. Lines added since the older report have `new` there:

  ```plain
  change 66.67% -> 70.00%, gained 2, lost 1, new uncovered 1

    9 |  8x ->  0x | -    foo();
   10 |         6x | +    foo();
  ...
   17 | new ->  0x | -    if (false) foo();
  ```

  The lines are matched by the contents of the file, so code which only moved up or down is not a change, and files are followed through renames.

  If a report has more builds, **--prop** selects only some of them, at both ends of the range. A build needs to have all of the properties; the same property given more than once lists the values to choose from. For instance, to see what either of the Debug builds for Linux and macOS has reached:

  ```sh
  cov show --prop build_type=Debug --prop os=linux --prop os=macos HEAD
  ```

  Properties are written the same as for **cov report**, so a file with arguments for that command can be used to see the build it has just added:

  ```sh
  cov report @report_answers.txt coverage.json
  cov show @report_answers.txt
  ```

  It is an error, if there are no such builds in the report. If only the older report does not have them, there is nothing to compare with and no changes are shown.

  With `--format raw`, the report or the coverage of a file is described by its object, exactly as it is stored in the database, as with **cov cat-file**; the tables and the source code below are not changed. The object of a report always has all of the builds, also with **--prop**. In case of a **\<revision-range>**, this is always the object from the right side of the range. Where there is no single object written as a text, that is for a file merged from many different builds and for everything in the [old format](objects-v1.md), the description is put together from what is known about the report or the file.

  ```sh
  cov show --format raw v0.16.0..v0.17.0 -- src/main.cpp
  ```

  `cov cat-file [-h]`
  - `<type> <object>`
  - `(-t | -s | -e) <object>`

  Writes out the contents of an object exactly as they are stored in the database, as described in [objects.md](objects.md), or prints its type (**-t**) or size in bytes (**-s**). With **-e**, nothing is printed: the command exits with zero, if the object is there and can be read. The object is either a revision of a report, or an id of any object, including the blobs with the contents of the files; the id can be abbreviated.

  As in Git, `<object>:<path>` is the object of a file, which is the **coverage** here, and the **\<type>** can be also something the object leads to. For instance, to see the coverage of **src/main.cpp** and then its source, as it was when the report was made:

  ```sh
  cov cat-file coverage HEAD:src/main.cpp
  cov cat-file blob HEAD:src/main.cpp
  ```

  A report with many builds has many lists of files. This is an error only if the builds lead to different objects; use the id of one of the builds then.

  Objects in the [old format](objects-v1.md) have types named after their magic values, for instance `rprt`, and their contents start with that value. Coverage of a file is not a separate object there, but its lines, functions and the blob are.
