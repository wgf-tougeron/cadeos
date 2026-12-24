#pragma once

/// Cadeos's command line without a window (help, the agents' commands: --agent-guide, --list, --read, --call).
/// True (and the exit code) when one of them was given: Cadeos then quits without opening its window.
bool runCommandLine(int argc, char** argv, int& exitCode);
