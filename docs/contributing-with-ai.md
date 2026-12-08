<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk) -->
# Contributing with AI

Vermilion Editor is developed by one person working with two AI roles, and a contribution written with an AI that generates code from instructions, in a chat or as an agent, follows the same protocol. Autocomplete that suggests a line at a time counts as your own typing and needs only a mention in the pull request. The rules on disclosure and sign-off are in [CONTRIBUTING.md](../CONTRIBUTING.md#ai-help), and section 2 of [AI_ONBOARDING.md](AI_ONBOARDING.md) holds the project's own, more detailed version of this protocol.

## Three roles

- **You**, the human, decide what every step covers, build the project, run the whole test suite, and commit and sign off each step yourself.
- **An orchestrator**, an AI in a chat session, agrees the plan with you, writes one self-contained prompt for every step, and audits the coder's work against the repository with commands of its own.
- **A coder**, an AI agent that modifies the files, carries out exactly one step per session under the rules of [AGENTS.md](../AGENTS.md) and then stops.

The orchestrator and the coder run in separate sessions, and the orchestrator never audits code it wrote itself. Any agents will do, local or hosted, and the two roles may use different models.

## One step at a time

A step is one prompt, one audit and one commit, kept small enough that the coder completes it without losing track, and since the coder remembers nothing between sessions, every prompt is self-contained and opens with these two lines:

```
FIRST: read AGENTS.md in the project root before doing anything else. Its rules are binding for this entire task and override anything below if they conflict. If you cannot read it, say so and STOP.
Last verified: <the branch and the hash of the last clean commit, or the uncommitted files a fix expects>
```

Four sections follow them: `CONTEXT (BINDING)` with the facts the coder must know, `STRICT RAILS` with the boundaries it must respect, `STEPS` with the exact edits, and `EVIDENCE` with the commands whose raw output proves the result. Before any edit the coder runs a read-only proof of the branch, the log, the status and the searches its edits rely on; afterwards it writes long output, such as the build and the test run, to `evidence/<gate>/` as rule 18 of AGENTS.md specifies, delivers its report, and ends with the words `STOPPING AND WAITING FOR VERIFICATION`.

## The audit

The orchestrator reads the report and the evidence files, verifies them against the repository with its own commands, and ends with one of three verdicts:

- **PASS**: the prompt for the next step follows immediately.
- **PASS WITH NOTES**: a short fix prompt corrects every note before the step is committed, so nothing is carried forward as known debt.
- **FAIL**: a corrective prompt repeats the same step.

You then build the project, run the whole test suite yourself, and commit the step together with its fixes using `git commit -s`, since one commit per step keeps every step's files matched to exactly one commit's diff.

## AGENTS.md and your coder

AGENTS.md binds your coder exactly as it binds the project's own: it reads the file first, carries out one step per turn, makes the smallest change that does the job, adds tests, pastes raw evidence and never commits or pushes. Wherever the file names Adam as the person who builds, commits and pushes, that responsibility is yours, and its section on tooling describes the project's own configuration, whose limits apply to your coder whatever program runs it.

## The files of a contribution

Each step leaves a fixed set of files: the prompt as it was sent, the coder's report, the evidence files of the build, the test run and the proof commands, the orchestrator's verdict with its notes, and every fix prompt, while a feature also adds its plan, written from the design agreed in its issue. Attach them to the pull request as one `.zip` file and never commit them: the maintainer's audit verifies that each step's files agree with its commit, and continuous integration and their own build repeat everything independently.

## Copyright and AI

A copyright line covers your own significant work, never text an AI produced alone, since the US Copyright Office's report [Copyright and Artificial Intelligence, Part 2: Copyrightability](https://www.copyright.gov/ai/) (January 2025) concluded that prompts alone do not make a person the author of an AI's output, although the law of other countries differs. Only you sign off, because the line certifies that you have reviewed every line and answer for it.
