import std/os
import retrace_cli/commands

when isMainModule:
  let response = runCli(commandLineParams())

  if response.exitCode == 0:
    echo response.output
  else:
    stderr.writeLine(response.output)

  quit(response.exitCode)
