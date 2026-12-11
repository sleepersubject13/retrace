import ./version

type
  CliResult* = object
    exitCode*: int
    output*: string

const HelpText = """RETRACE CLI

Usage:
  retrace-cli [command]

Commands:
  --help       Display this help message
  --version    Display the CLI version
"""

proc runCli*(args: openArray[string]): CliResult =
  if args.len == 0:
    return CliResult(
      exitCode: 0,
      output: HelpText
    )

  if args.len != 1:
    return CliResult(
      exitCode: 1,
      output: "Expected exactly one command."
    )

  case args[0]
  of "--help", "-h":
    return CliResult(
      exitCode: 0,
      output: HelpText
    )
  of "--version", "-v":
    return CliResult(
      exitCode: 0,
      output: "RETRACE CLI v" & CliVersion
    )
  else:
    return CliResult(
      exitCode: 1,
      output: "Unknown command: " & args[0]
    )