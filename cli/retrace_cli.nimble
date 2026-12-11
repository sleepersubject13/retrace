import std/tables

version = "0.1.0"
author = "Jim Kelly"
description = "Session inspection and portability tools for RETRACE"
license = "MIT"

srcDir = "src"
binDir = "bin"

namedBin["retrace_cli"] = "retrace-cli"

requires "nim >= 2.0.0"

task test, "Run RETRACE CLI tests":
  exec "nim c -r --path:src --out:bin/tcli tests/tcli.nim"
