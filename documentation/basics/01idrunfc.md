<div align="center">
  <img src="../../vscode-iph/icons/iph.png" alt="IPH Logo" width="140" />
  <h1>IPH Programming Language - Documentation</h1>
</div>

[Back](../README.md) | [Next](02hiphandeiph.md)

# The IDRUNFC Order
In IPH, every program is written and ran in the same order:
```
I - Include/Import - Files like headers or extensions being added
D - Define - Initial definition of variables
RUN - Run - Include runtime arguments
F - Functions/Types - Define functions and types
C - Code - Your code
```
To put your code into one of these sections, use `#start` and `#stop` <br>
NOTE: Contents must be indented - example:
```
#start i
    #i <oop.biiph>
#end i
```
If you don't need to use one of these, you can use `#skip` <br>
Example:
```
#skip i
#skip d
run()iph
#skip f
#start c
    out("Hello, World!");
#end c
```