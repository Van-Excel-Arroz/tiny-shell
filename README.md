# tiny-shell

A lightweight Unix shell written in C as a learning project to explore how shells work and become more familiar with systems programming, process management, and memory handling.

## Features

- External command execution
- Built-in commands (cd, exit, history)
- Multiple command pipelines (|)
- Input and output redirection (<, >, >>)
- Background execution (&)
- Single and double quotation parsing
- Command history using a circular buffer
- Command history expansion (!!, !n)
- Basic signal handling (Ctrl+C)

## Building and Running

Requires a Unix-like operating system and a C compiler.

```
gcc -Wall -Wextra shell.c -o tiny-shell
./tiny-shell
```
