import std/[unittest, strutils]

import retrace_cli/commands
import retrace_cli/version

suite "RETRACE CLI":

  test "No arguments displays help":
    let response = runCli(newSeq[string]())

    check response.exitCode == 0
    check response.output.contains("Usage:")

  test "Help command succeeds":
    let response = runCli(["--help"])

    check response.exitCode == 0
    check response.output.contains("Commands:")

  test "Version command returns the CLI version":
    let response = runCli(["--version"])

    check response.exitCode == 0
    check response.output == "RETRACE CLI v" & CliVersion

  test "Short version option succeeds":
    let response = runCli(["-v"])

    check response.exitCode == 0
    check response.output == "RETRACE CLI v" & CliVersion

  test "Unknown command returns an error":
    let response = runCli(["unknown"])

    check response.exitCode == 1
    check response.output.contains("Unknown command:")

  test "Unexpected extra arguments return an error":
    let response = runCli(["--version", "extra"])

    check response.exitCode == 1
