# Workflow

**Last updated:** 2026-12-22.

How work on this engine runs: how much planning a task needs, the stages a feature goes through,
the plan file, and the rules for code, design and checks.

## Contents

- [Sizing a task](#sizing-a-task)
- [The stages](#the-stages)
- [Each stage](#each-stage)
- [Status words](#status-words)
- [The plan file](#the-plan-file)
- [Coding rules](#coding-rules)
- [Design judgement](#design-judgement)
- [Checks](#checks)

## Sizing a task

A task outside an initiative does not always need a plan. Before coding, compare the task with both
columns:

| signal | build it now | plan it first |
|---|---|---|
| **Reach and undo** | Adds or changes one system, component or scene. One `git revert` removes it. | Changes who owns some data, a shared interface such as `Scene` or `System`, or a STATE.md rule. Other code starts to depend on it. |
| **Server and client** | Changes only what one program draws or reads locally. | Changes a network message, a replicated component, a file format, or which side runs the logic. |
| **Resumability** | Someone could continue tomorrow from the request and the git diff alone. | Someone would need notes to continue: open choices, half-moved code, or steps in a fixed order. |
| **Ambiguity** | An existing system already shows the pattern to copy. | Nobody can explain one part yet, or the edge cases are unclear, such as a late join or a lost packet. |

Then count the signals that match "plan it first":

| signals | size | what to do |
|---|---|---|
| none | **small** | build it, run the checks, commit |
| one, but not resumability | **medium** | decide in a short talk, put "chose X over Y, because Z" in the commit message, then build |
| two or more, or resumability | **initiative** | follow the stages below, from the design |

## The stages

| # | stage | what happens | where it lives |
|---|---|---|---|
| 1 | outline | an idea and its reason, one row | ROADMAP.md |
| 2 | prototype | optional: a throwaway build to test feel, before design commits to anything | its own branch |
| 3 | design | the problem, a table of epics, then each epic's tasks and decisions | PLAN.md |
| 4 | build | the code, with its tests | the code |
| 5 | commit | the diff is checked against the docs | git |
| 6 | archive | each epic's section becomes a dev-note, and STATE.md is updated | `dev-notes/` |

## Each stage

**Outline.** A row in ROADMAP.md: what it builds and why, written as `templates/ROADMAP.md` says.
Nothing is designed yet. When a row starts, it leaves ROADMAP.md: its notes move to PLAN.md, and
anything the initiative will not do becomes its own row.

**Prototype.** Only when a decision could be built and then dropped, such as how a feature feels. It
lives on its own branch, in its own worktree, so the main build stays clean. What it teaches goes
into `findings.md` at the root of that branch, and the design starts from it.

**Design.** The problem first, then the epics, then each epic's tasks. Decisions are written only
for tasks that hold a real choice. [The plan file](#the-plan-file) has the layout.

**Build.** The code comes with its tests.

**Commit.** Compare the changed files with the `## Files` section of each doc in `tools/`. Each doc
that covers a changed file gets checked for an update. A `## Files` line that names a class instead
of a path matches by meaning.

**Archive.** When every epic of the initiative is done, each epic's section becomes a dev-note, one
per feature. STATE.md is updated, and PLAN.md starts again from `templates/PLAN.md`.

- A new dev-note starts with a "> **Legacy doc.**" line under its title. Dev-notes are never edited
  afterwards, not even their links. Only `dev-notes/README.md`, the index, changes.
- A dev-note has no open items. Each open item becomes a ROADMAP.md row, a line in a living doc, or
  is dropped.

**Hygiene.** A record stays only until what it records is settled. After an initiative is done,
check which dev-notes and archives are settled, and delete them. Name each deleted file in the
commit message. Run `git ls-files <path>` before deleting: an untracked file has no copy in git.

## Status words

- **ROADMAP.md rows** have no status: every row there is to-do.
- **PLAN.md epics:** what the epic is ready for, written only when PLAN.md is edited: outline when
  the initiative is planned, designed when the design talk ends, or done with the commit hash.

## The plan file

PLAN.md holds one **initiative**: one goal, reached through several epics.

- **Epic.** A numbered piece of the initiative, E1, E2, with a "done when" line. Each epic ends in a
  commit.
- **Task.** A numbered piece of an epic: E4.1 is task 1 of epic 4. A task says what to do.
- **Decision.** A note under a task, only when the task holds a real choice: an option we reject, and
  picking wrong costs rework in other code. It reads "chose X over Y, because Z". A task with no real
  choice gets no decision.

The top of PLAN.md is the glance: the initiative in a few sentences, the epics table, and the stage
legend. Each epic's section then has:

1. **The problem**, in a few sentences.
2. **A task table**: each task's number and title, one line each.
3. **One heading per task** (`### E4.1. Title`), with what to do and its decisions under it.
4. **What was built**: the files and type names where each task landed, and each change from the
   task, with its reason.
5. **What was checked**: the tests added and the runs, with their results.

An epic that came from a prototype names the prototype's branch.

**What to keep.** Keep a line only when the code and the git log cannot tell a reader the same thing:

- why a choice was made, when the reason is not obvious;
- a rejected option that someone would likely propose again, with the reason it lost. A rejected
  option with no reason gets cut;
- a measured number, with the command that produced it.

Cut what a function does, bugs already fixed, and history told as a story. Keep a fixed bug only when
it explains a rule that looks strange, such as `Protobuf_USE_STATIC_LIBS` in the networking plan's
E3.3.

## Coding rules

**Comments**

1. Never use `//`. Use `/** */` above declarations, so Rider shows them on hover, and `/* */` above a
   line inside a function body.
2. Section banners are `/* ===== Section ===== */`.
3. No trailing comments at the end of a line. The one exception is `// NOLINT(check-name)`, because
   Rider only honours it in that form.
4. One or two lines per comment. A comment does not teach, justify a design or repeat the code. It
   explains a *why* only when the why is not obvious, in one sentence.
5. Each `/** */` makes sense on its own, because Rider's tooltip shows only that comment. Name the
   subject every time; never write "the same as above".
6. Plain, everyday words: fastest, slowest, adds, biggest.

**Names**

7. Name a class or function for what it is, not for what it is used for: `TemporaryCommandBuffers`,
   not `OneTimeCommands`.
8. One job per class.
9. An ECS name ends in what kind of thing it is, as Unreal Mass names its fragments and tags. A
   system ends in `System` (`FireGunsSystem`), a component with data in `Component`
   (`HealthComponent`), and an empty component in `Tag` (`BossTag`). The name in front still
   follows rule 7. The suffix lets a search for one kind find all of it.
   - **A system name is Verb + Object + `System`:** `MovePlayersSystem`, `DrawCollidersSystem`. A
     verb alone (`ShootSystem`) or a noun alone (`LifespanSystem`) says too little. Two systems that
     do the same job use the same verb, such as `ClientSendInputSystem` and `ServerSendSnapshotSystem`.
   - **A netcode system starts with its side:** `Client` or `Server`, as in
     `ClientApplySnapshotSystem`. The prefix shows the side wherever the class is named, including
     scene setup and profiler stats. A system that runs on both sides takes no prefix. No system
     names a network library, such as GNS.
   - **Netcode systems live in `game/systems/netcode/client/` and `game/systems/netcode/server/`**,
     under both `include/` and `src/`.
   - The name string a system passes to `System(...)` is its class name without `System`.

**Constants**

10. A constant goes in its `.cpp`'s anonymous namespace, and in the class only when header code or
    another file reads it. Changing a header constant rebuilds every file that includes the header.

**Hot loops**

11. `[[unlikely]]` goes only on a rare branch whose body is an out-of-line call (an error, a log, a
    debug hook) inside a per-chunk or per-row loop, and `EcsBench` confirms it. On `ForEachChunk`'s
    breakpoint check it won back a 45% slowdown; on `Archetype::AddRow`'s new-chunk branch it gained
    nothing beyond noise.

**Doc sections**

Rider's hover shows some Doxygen tags as their own sections and prints others as raw text. These
rules use only the ones it shows, as tested on 2026-12-05.

12. `@par` holds a usage rule that causes a bug when someone ignores it, such as `@par Client Only`.
    Rider puts it at the top of the hover in large text. Grouping words never go in `@par`.
13. `@remarks` holds tags: words that group things, such as
    `@remarks @c DOCS::SnapshotInterpolation @c DOCS::Netcode`. A tag ends at the next `@c`.
    Ignoring a tag breaks nothing.
    - **The tag dictionary** is `include/core/IDEDocs.h`. Each tag is an empty struct in namespace
      `DOCS`, with an `@par` title and a one-paragraph description. Rider colours `@c DOCS::Name`
      only when the struct exists, so a typo shows at once, and the hover links to the description.
      No file includes the header, and it compiles to nothing.
    - **A tag names a feature that spans modules,** such as snapshot interpolation, which lives in
      `net` and `game`. Where a folder or namespace already says it, add no tag.    - **The list stays short:** about 10 tags. When choosing a tag for new code is hard, the
      borders are fuzzy, and the list should shrink.
14. The other sections:
    - extra context goes in a plain paragraph, after an empty `*` line;
    - something the reader must not miss goes in `@attention`;
    - a trap that causes a bug goes in `@warning`;
    - a code name inside a sentence goes in `@c`.
15. Never use `@brief`: with it, Rider drops every plain line of the comment. Never use `@note`:
    Rider merges it into the Remarks row with the tags.

```cpp
/**
 * @par Client Only
 * Tracks the highest server tick the client has received in a snapshot.
 * @warning Reset this max on server change
 * @remarks @c DOCS::Resource @c DOCS::Netcode
 */
```

## Design judgement

1. **Engine value.** Judge a feature by what it buys in a shipped game, what it costs, and whether this
   engine's scale shows any of it. Say plainly when a feature gives control but no speed at this scale.
2. **No caller, no code.** Name the code that will read a struct, field or function before designing
   it.
3. **Measure before claiming.** Any number with a unit comes with the command that produced it.
   Anything else is labelled a guess.
4. **Sources.** When a call leans on what another engine does, check its primary docs first, or say
   it is from memory.

## Checks

- **A task is checked** by building, running, closing the window and reading the error stream: no
  `[WARNING]`, no `[ERROR]`, and 0 leaked blocks. `scripts\run-tests.bat` passes in all four
  configurations.
- **The include rules are checked** with `scripts\check-includes.ps1`, which exits 0 when every
  `#include` follows STATE.md rule 2. The git hook `.githooks/pre-commit` runs it on every commit
  and blocks the commit when an include breaks a rule. tools/build-and-test.md, "Checking the
  include rules", has the details.
- **The dev-notes are checked** with `scripts\check-legacy-docs.ps1`. The same hook runs it and blocks
  a commit that changes, deletes, renames or moves a finished dev-note, or adds one without its
  "Legacy doc" line. The index, `dev-notes/README.md`, may change.
- **The doc tags are checked** with `scripts\check-doc-tags.ps1`. The git hook
  `.githooks/pre-commit` runs it on every commit, after the include check. Turn the hook on once
  per clone with `git config core.hooksPath .githooks`. The script warns about an `@remarks` tag that is not in
  the tag dictionary, with the entries it looks like, about a dictionary entry no comment uses,
  and about an `@par` title used only once. It prints the dictionary with each tag's count and
  description. It never blocks a commit, so read its warnings in the commit log.
- **The game is checked by running it** with `scripts\run-game.ps1`, which starts it, presses keys,
  clicks, takes screenshots, closes it and prints those checks. tools/build-and-test.md, "Running
  the game from a script", has the steps.
- **Timings** move about 8% from run to run, and the first run of a fresh build is about 25% slower.
  Compare the mean of three runs, and drop the cold one. Counters (migrations, bytes, allocations)
  are exact on one run.
