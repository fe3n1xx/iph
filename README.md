<div align="center">
  <img src="vscode-iph/icons/iph.png" alt="IPH Logo" width="140" />
  <h1>IPH Programming Language</h1>
</div>

# iphc Compiler
The iphc compiler is the official compiler for compiling iph code. <br>
It works by translating iph code to C, then compiling that C code with gcc <br>
<br>
Usage: <br>
`iphc <input.iph> [-o <output.cx>] [--emit-c] [--quiet]` <br>

# Documentation
[Read the official IPH Documentation](documentation/README.md)

# VSCode extension
The iph vscode extension isn't currently available on the extension store, you can see the source for the vscode extension in the vscode-iph/ directory <br>
[Install via VSIX](vscode-iph/iph-language-1.0.0.vsix)

# Installing the iphc compiler
Install git before installing the iphc compiler. <br><br>
Installing iphc on Unix (Linux/MacOS/BSD)
```
git clone https://github.com/fe3n1xx/iph.git && cd iph/install && chmod +x install.sh && ./install.sh
```
Installing iphc on Windows (via PowerShell)
```
git clone https://github.com/fe3n1xx/iph.git; cd iph\compiler; .\install.ps1
```
