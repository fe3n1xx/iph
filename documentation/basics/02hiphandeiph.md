<div align="center">
  <img src="../../vscode-iph/icons/iph.png" alt="IPH Logo" width="140" />
  <h1>IPH Programming Language - Documentation</h1>
</div>

[Back](01idrunfc.md) | [Next](03vars.md)

# Headers and Extensions

Headers and Extensions are a way of splitting your code into multiple files, this can be useful for: <br>
- Large projects
- Multi-file codespaces
- Building IPH features

## Headers (.h.iph/.h.ip)

Headers are a way of adding code between files - you add them with #i in the i section of code ([See idrunfc](../basics/01idrunfc.md)) <br>
Variables, Functions and Types in headers must be prefixed by `#global` for them to be sahred
There are 3 types of headers in IPH: <br>
- Compile-flag headers (.biiph), You cannot edit these as these are used for compilation.
- Built-In headers (include/iph/), These are built in headers such as `json.h.iph` which are installed locally and are built by IPH.
- Custom headers (.h.iph/.h.ip), You can create these headers yourself. <br>
<br>
Headers include only the #d and #f sections and can only be used to: <br>
<br>
- Define Variables
- Create Functions
- Create Custom types (oop) <br>

## Extensions (.e.iph/.e.ip)

Extensions are a way of running subprocesses - you add them with #i (with as) in the i section of code ([See idrunfc](01idrunfc.md)) <br>
When you include a subprocess you need to add the as flag to the #i statement, example:
```
#i <subprocess.e.iph> as sub
```
They contain the same i,d,run,f,c order and are the same as regular IPH (.iph/.ip) files <br>
To run an IPH subprocess use the rs(); function, for example:
```
rs(sub);
```