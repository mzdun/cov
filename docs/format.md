# The placeholders are

## Placeholders that expand to a single literal character

|Placeholder|Meaning|
|-|-|
|`%n`| newline |
|`%%`| a raw % |
|`%x00`| print a byte from a hex code |

## Placeholders that affect formatting of later placeholders

|Placeholder|Meaning|
|-|-|
|`%Cred`|switch color to red|
|`%Cgreen`|switch color to green|
|`%Cblue`|switch color to blue|
|`%Creset`|reset color|
|`%C(…​)`|color specification|
|`%w([<w>[,<i1>[,<i2>]]])`|switch line wrapping, like the -w option of git-shortlog[1].|

### Known colors

If there is an ✔ beside a color, it means this color could be prefixed with either `bold`, `bg`, `faint`, giving for example `%C(red)`, `%C(bold green)`, `%C(bg yellow)` or `%C(faint blue)`. Color named `rating` maps to `green` for passing, `yellow` for incomplete or `red` for failing rating, with prefixes preserved.

|color|allows prefixes|
|:--:|:--:|
|reset|✖|
|normal|✔|
|red|✔|
|green|✔|
|yellow|✔|
|blue|✔|
|magenta|✔|
|cyan|✔|
|rating|✔|

## Placeholders that expand to information extracted from various objects

### Object hashes

A hash can be selected either by a digit or by a letter. The digit is a position of the hash inside of the object, the letter is a meaning of the hash. Prefer letters in scripts: they will not change, if an object gets a new hash.

With `%H`, the hash is printed in full; with `%h`, it is abbreviated. For example, `%HR` is a full hash of the object and `%hR` is the same hash, abbreviated. A hash which is not available in current context, or which is missing from the object, expands to an empty text.

|Placeholder|Meaning|Available in|
|-|-|-|
|`%HR`, `%hR`|the object itself, same as `%H1`|report, build, git, file list, file|
|`%HP`, `%hP`|parent report|report|
|`%HG`, `%hG`|git commit|report, build, git|
|`%Hg`, `%hg`|object with the information on git commit|report, build|
|`%HF`, `%hF`|file list|build; report, if it has exactly one build|
|`%Hh`, `%hh`|what was visited, without the number of visits|build|
|`%HC`, `%hC`|contents|file|
|`%HL`, `%hL`|line coverage|file|
|`%Hf`, `%hf`|function coverage|file|
|`%HB`, `%hB`|branch coverage|file|

The digits go from 1 to 9:

|Placeholder|Report|Build|Git|File list|File|
|-|-|-|-|-|-|
|`%H1`, `%h1`|report (`R`)|build (`R`)|git (`R`)|file list (`R`)|file coverage (`R`)|
|`%H2`, `%h2`|parent (`P`)|git (`g`)|commit (`G`)||contents (`C`)|
|`%H3`, `%h3`|git (`g`)|visits (`F`)|||lines (`L`)|
|`%H4`, `%h4`||hits (`h`)|||functions (`f`)|
|`%H5`, `%h5`|||||branches (`B`)|
|`%H6` to `%H9`, `%h6` to `%h9`||||||

Objects written in the [old format](objects-v1.md) do not have some of the hashes, which are always empty then: `%Hg`, `%Hh` and the hash of the file coverage (`%HR` and `%H1` inside a file). A build in the old format does not know its git commit, so its `%HG` is only available, if the build is shown as a part of a report, that is inside `%{B[`.

What `%Hh` and `%hh` expand to is not a hash of any object, it can be only compared with another one. It starts with `#!.*/`, so it is not mistaken for a hash; `%hh` abbreviates only the digits after this prefix.

### Labels

A label is a name of the hash with the same digit. It depends only on the type of the object, so it is there even if the hash itself is missing.

|Placeholder|Meaning|
|-|-|
|`%Ln`, `%L1`|type of the object: `report`, `build`, `git`, `files` or `coverage`|
|`%L2` to `%L9`|name of the hash from `%H2` to `%H9` (e.g. `parent` or `contents`)|

### Git commit information

Below, "person" is either author or committer.

|Placeholder|Meaning|
|-|-|
|`%an`, `%cn`|person name|
|`%ae`, `%ce`|person email|
|`%al`, `%cl`|person email local-part (the part before the @ sign)|
|`%ad`, `%cd`|author or commit date (as if with strftime' `%c`)|
|`%ar`, `%cr`|author or commit date, relative|
|`%at`, `%ct`|author or commit date, UNIX timestamp|
|`%ai`, `%ci`|author or commit date, ISO 8601-like format|
|`%aI`, `%cI`|author or commit date, strict ISO 8601 format|
|`%as`, `%cs`|author or commit date, short format (YYYY-MM-DD)|
|`%s`|subject|
|`%f`|sanitized subject line, suitable for a filename|
|`%b`|body|
|`%B`|raw body (unwrapped subject and body)|

Names, emails and the message are always shown in UTF-8. They are converted from the encoding named by the commit, if there is one. Bytes, which cannot be converted, are shown as U+FFFD (the replacement character); if the encoding is not known, the text is treated as if it was already in UTF-8.

Reports in the old format have only the commit date, so it is also shown as the author date.

### Coverage summaries

|Placeholder|Meaning|
|-|-|
|`%pL`|code lines total|
|`%pPL`|lines percentage|
|`%pVL`|lines visited|
|`%pTL`|lines total|
|`%prL`|lines rating, either `pass`, `incomplete` or `fail`, depending on how report coverage compares to preset ratings (defaults 90% for passing and 75% for incomplete)|
|`%pPL`|functions percentage|
|`%pVL`|functions visited|
|`%pTL`|functions total|
|`%prL`|functions rating (defaults ?% for passing and ?% for incomplete)|
|`%pPB`|branches percentage|
|`%pVB`|branches visited|
|`%pTB`|branches total|
|`%prB`|branches rating (defaults ?% for passing and ?% for incomplete)|

### Report details

|Placeholder|Meaning|
|-|-|
|`%rD`|reported branch|
|`%rd`|report date (as if with strftime' `%c`)|
|`%rr`|report date, relative|
|`%rt`|report date, UNIX timestamp|
|`%ri`|report date, ISO 8601-like format|
|`%rI`|report date, strict ISO 8601 format|
|`%rs`|report date, short format (YYYY-MM-DD)|
|`%d`|ref names|
|`%D`|ref names without the " (", ")" wrapping|
|`%md`|ref names, each group colored separately|
|`%mD`|ref names without the " (", ")" wrapping, each group colored separately|


### Build details

In context of a build, not only `%HR` changes meaning to "hash of current build", but also these refer to that build, instead of the whole report:

|Placeholder|Meaning|
|-|-|
|`%rd`|build date (as if with strftime' `%c`)|
|`%rr`|build date, relative|
|`%rt`|build date, UNIX timestamp|
|`%ri`|build date, ISO 8601-like format|
|`%rI`|build date, strict ISO 8601 format|
|`%rs`|build date, short format (YYYY-MM-DD)|
|`%d`|build properties|
|`%D`|build properties without the " (", ")" wrapping|
|`%md`|build properties, each group colored separately|
|`%mD`|build properties without the " (", ")" wrapping, each group colored separately|

The build date is the time the coverage was collected.

## Summary of information available in each context

|Placeholder|Type|REPORT|BUILD|GIT|FILES|FILE|
|-----------|----|------|-----|---|-----|----|
|NAME|TEXT|report|build|git|files|coverage|
|HASH 1|HASH|report (self)|build (self)|git (self)|file list (self)|file coverage (self)|
|HASH 2|HASH|parent|git|commit||contents|
|HASH 3|HASH|git|visits|||lines|
|HASH 4|HASH||hits|||functions|
|HASH 5|HASH|||||branches|
|COMMIT|HASH|commit|commit|commit|||
|FILE LIST|HASH|file list, with one build|file list||||
|ADDED|TIME|added|added||||
|SUMMARY|COVERAGE|summary|summary|||summary|
|REFs|LIST|refs|props||||
|BRANCH|TEXT|branch||branch||
|GIT INFO||git info||git info||

## Changing context

There is possibility of moving away from current context. This will change meaning of some of the placeholders, primarily hashes, but also ref placeholders become property placeholders, when context changes to a build.

Each context change starts with `%{<name>[` and ends with `%]}`. The `<name>` is a name of new context and may be empty. For example `%hR:%{B[ %hR%]}` in context of a report would print a short hash of the report, then  a space-separated short hash of each attached build.

```text
7ea9628cf: 94b3a3180 e9274a33f
```

|Name|Context|Loops over|
|---|-------|----------|
|_empty_|_none_||
|`B`, `build`|report|builds|

## Optional output

Optional output uses context change to loop over zero or one element, when the name starts with a question mark (`?`). For example `%{?prop[build %hR - %mD%n%]}` in context of a build would output anything only, if there are any properties attached to a build.

```text
build c5d8aeaa6 - javac, debug=true, qnx
```

|Name|Context|Query|
|---|-------|----------|
|`?`, `?prop`|build|are there any properties attached to the build|
|`?pTL`|_any_|is total number of relevant lines non-zero|
|`?pTF`|_any_|is total number of reported functions non-zero|
|`?pTB`|_any_|is total number of reported branches non-zero|
|`?H1` to `?H9`|_any_|is the hash with this digit available|
|`?HR`, `?HP`, `?HG`, ...|_any_|is the hash with this letter available|
|`?pT`|_any_|does the object support any stats|
|`?rd`|_any_|does the object support the date of putting into repo|
|`?git`|_any_|does the object support commit information|
