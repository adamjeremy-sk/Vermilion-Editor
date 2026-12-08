# Development
Vermilion is written with AI assistance under a documented process, and the process itself is kept in the repository, so anyone can read how each change was specified, made and verified.

- **Adam**, the owner, makes every decision, builds and tests every change and makes every commit, while the coding agent never commits or pushes anything.
- **An orchestrator**, Claude working in a claude.ai Project, plans each piece of work with Adam, writes a self-contained prompt for every step, audits every result against the actual repository with fresh commands, and maintains the documentation.
- **A local coding agent**, Qwen3.8-27B served by llama.cpp and driven through OpenCode, makes the code changes one step per session under the rules in [AGENTS.md](../../AGENTS.md), writing the implementations from written specifications while the orchestrator dictates the headers and the tests.

Work moves in gates, each a row of the [roadmap](../roadmap.md) on a branch of its own, and in steps inside each gate. Every step ends with raw evidence (the diff, the build and a full test run) and a verdict of pass, pass with notes, or fail, and the next step waits until every note is fixed. Every gate that adds code adds its tests, and the agent planned for v0.3.0 will offer the same discipline to Vermilion's users through `/gate` and `/audit`.

The orchestrator's rules are in [AI_ONBOARDING.md](../AI_ONBOARDING.md), and [gate-details](../gate-details.md) records what each gate decided, with the options that were considered. Contributors who write code with an AI follow the same protocol, which [Contributing with AI](../contributing-with-ai.md) describes for them. The readability rule that the user documents follow is kept in [docs/readability/](../readability/fi.md), together with the skill that checks them for wording typical of AI-written text.
