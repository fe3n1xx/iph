<div align="center">
  <img src="../../vscode-iph/icons/iph.png" alt="IPH Logo" width="140" />
  <h1>IPH Programming Language - Documentation</h1>
</div>

[Back](02hiphandeiph.md) | [Next](04types.md)

# Variables
Variables are initially defined in the d section. <br>
To define a variable in the d section use this syntax:
```
#d variableName typeDelimiter;
```
For example, to create a string variable called emptyString, you'd do this:
```
#d emptyString "";
```
For more information about types and delimiters, see [the Types article](04types.md)

## Array-Based variables (ABV)
All variables in IPH are array based, this means that there is multiple parts of a variable that can change <br>
The built-in array entries are:
```
.address - The memory address of the variable
.ptr - Pointer to the variable in memory
.type - The variable type
.value - The variable value
.name - The variable name
```
You can delete variables with .deleteVariable(); <br>
You can also add a new sub-entry into an ABV with .addVariableArray(name, type);
This means that, for example, you can change the name of a variable
```
preDefinedVariable.value = #2#;
preDefinedVariable.name = "renamedVariable";
renamedVariable.addVariableArray(newArray, str);
renamedVariable.deleteVariable();
```
> NOTE: On custom types, instead of .name you use .vName