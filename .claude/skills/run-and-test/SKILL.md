---
name: run-and-test
description: Start RR3-client against a running RR3-server and test the finished task the way a player would, screens, sign-in, races and saves. Use as the last check of every task and whenever the client must be run.
---

# Run and test

## Rules

- Never run a test game on a player's real profile. Every run uses a test profile in a temporary
  folder.
- Before starting the game, check that nobody is playing on this PC. If someone is, wait.
- The server side is a local RR3-server started with its own `run-and-test` skill.

## Test the task

1. Start the client with the test profile, pointed at the local RR3-server.
2. Walk each Gherkin scenario of the task the way a player would, and take a screenshot of each
   screen the scenario names.
3. Read the session's log for errors.

## Report

The commands run, and for each scenario: pass, or fail with the screenshot and the log lines.
