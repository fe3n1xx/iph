## IPH Language

# Syntax
Iph code must be ran in this order: <br>
- Include (#i) - Add headers(.h.iph)/extensions(.e.iph) to your code <br>
- Definitions (#d) - Initially define variables - All variables are fixed types <br>
- Run (run()iph) - Add runtime arguments <br>
- Functions/Types (#f) - Define functions and types <br>
- Code (#c) - The code that runs <br>
To skip a specific part, use #skip <br>
e.g. You have code that doesn't use custom functions or types:
```
#skip f
```
All code within a part has to be indented within the #start and #end calls
```
#start d
    /*Create number variable called num1*/
    #d num1 ##
#end d
```

# Types
There are 4 built types in iph:
```
"Hello" - String - Contains text
#213# - Integer - Contains integers
/3.14159/ - Float - Contains decimal numbers
</home/nm> - FilePath - Contains filepaths
<<True>> - Boolean - Contains True/False Statements
```
You can translate between these by using each of these functions:
```
str(#12#); - Change to String
int("4"); - Change to Integer
flt(#71#); - Change to Float
fp("/home/nm"); - Change to FilePath
bool("True"); - Change to Boolean
```
To create custom types use #ct in the #f part: <br>
You must include ```#i <oop.biiphf>``` to include object oriented programming
```
#start f
    #t (start: $, end: $, fName: name) {
        name | "",
        age | ##
    };
#end f
```
Which you can then reference by doing something like this:
```
#start c
    pre_defined_variable_1 = $"Jeffery", #58#$;
    pre_defined_variable_2 = pre_defined_variable_1.name;
    out(pre_defined_variable_2);
    /*Outputs Jeffery*/
    /*Add 1 to age*/
    pre_defined_variable_1.age = cl(pre_defined_variable_1.age + 1);
    out(pre_defined_variable_1.age);
    /*Outputs 59*/
#end c
```
You can even change the name of the type fName and start/end markers with tch

# Defining Variables and Functions
Variables (indented in #d part):
```
#d <variable name> <value>;
```
e.g.
```
#d variable ""; /*Creates and empty string variable*/
```
Functions (indented in #f part):
```
#f <function name>(<variable>, <type>) { <code> };
```
e.g.
```
#start f
    #f print(toPrint, "") {
        out(toPrint);
    };
#end f

#start c
    print("Hello, World!");
    /*Hello, World!*/
#end c
```


# Headers and Extensions
Headers (.h.iph/.h.ip) and Extensions (.e.iph/.e.ip) <br>
Headers are used for global variables and functions
They contain the d and f parts, but you add the call #global before #d or #f
e.g.
```
#start d
    #global #d variable1 "Hi";
    #global #d variable2 #5#;
#end d

#start f
    #global #f print(toPrint, "") {
        out(toPrint);
    };
    #global #t (start: $, end: $) {
        name | "",
        age | ##
    };
#end f
```
Extensions are for running subprocesses, they are coded the same as regular (.ip/.iph) files <br>
To run an Extension as a subprocess, use the rs(); function <br>
e.g. <br>
main.e.iph:
```
#skip i
#skip d
run()iph
#skip f
#start c
    out("Hello, World!");
#end c
```
main.iph
```
#start i
    #i <main.e.iph> as main
#end i
#skip d
run()iph
#skip f
#start c
    rs(main);
#end c
```