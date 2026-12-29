## Agent skills

### Issue tracker

Issues and specs live in this repository's GitHub Issues; use the `gh` CLI. See `docs/agents/issue-tracker.md`.

### Triage labels

Use the default canonical triage labels: `needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, and `wontfix`. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: read the root `GLOSSARY.md` and relevant ADRs in `docs/adr/`. See `docs/agents/domain.md`.

## Commits

- Prefer Conventional Commit-style subjects, such as `fix: handle schedule rollover` or `docs: clarify setup`; scopes are optional.
- When a commit addresses an issue, put its reference on the final line of the commit message, for example `Refs #123`. Do not add the copilot trailer.

## Code conventions

- Use ponytail skill when writing code