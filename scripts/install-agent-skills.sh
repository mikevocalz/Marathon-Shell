#!/usr/bin/env bash
set -euo pipefail

# Installs the upstream agent skills listed in .agents/skills/README.md into
# .agents/skills/ of this checkout. The directories are gitignored: the skills
# are installed from the reviewed upstream commit, not vendored. Nothing is
# added to the application's dependencies.

cd "$(dirname "${BASH_SOURCE[0]}")/.."

# install_skills <owner/repo#commit> <skill>...
install_skills() {
    local source=$1 skill
    shift

    # A directory left by an earlier run would hide a skill that is missing
    # at the pinned commit.
    for skill in "$@"; do
        rm -rf ".agents/skills/$skill"
    done

    # --agent and --yes: without them the CLI stops at a prompt, or fails with
    # SKILLS_PROMPT_REQUIRES_TTY when stdin is not a terminal.
    # --agent universal --project: write to ./.agents/skills only, never to
    # the user's home directory.
    npx --yes skills@1.12.2 add "$source" --skill "$@" \
        --agent universal --project --yes --no-lockfile --no-telemetry

    # The CLI exits 0 and installs the rest when one of several named skills
    # does not exist upstream.
    for skill in "$@"; do
        if [[ ! -f .agents/skills/$skill/SKILL.md ]]; then
            echo "install-agent-skills: $source has no skill named '$skill'" >&2
            exit 1
        fi
    done
}

install_skills margelo/react-native-skills#d774c5108c38ecf33dd9ecef5c55ee699ce268d0 \
    build-nitro-modules cpp api-design kotlin swift

install_skills callstackincubator/agent-skills#59e9d17446a248b21d86f078fcd0bd2d36db1ca4 \
    react-native-best-practices
