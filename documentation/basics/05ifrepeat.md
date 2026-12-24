<div align="center">
  <img src="../../vscode-iph/icons/iph.png" alt="IPH Logo" width="140" />
  <h1>IPH Programming Language - Documentation</h1>
</div>

[Back](04types.md) | [Next](../builtin-headers/while.md)

# If and Repeat Statements

Conditionals (`#if`) and repetition (`#repeat`) let you control execution flow in IPH.

## Conditionals (`#if`)
Use `#if (...)` to run a block of code when a condition evaluates to true:<br>
```
#d isReady <<True>>;

#if (isReady == <<True>>) {
    out("Ready\n");
}
```

## Repetition (`#repeat`)
Use `#repeat <count> { ... }` to repeat a block of code a set number of times:<br>
```
#repeat #5# {
    out("Repeating\n");
}
```
For while-style conditional repetition using `WHILE_MAX` and `shouldRun(...)`, see [while.h.iph](../builtin-headers/while.md).