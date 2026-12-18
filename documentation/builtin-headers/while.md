<div align="center">
  <img src="../../vscode-iph/icons/iph.png" alt="IPH Logo" width="140" />
  <h1>IPH Programming Language - Documentation</h1>
</div>

> **NOTE:** #while loops are on the development roadmap for iph, but aren't top priority. This article is subject to change

[Return to If and Repeat statements](../basics/05ifrepeat.md)

# while.h.iph

IPH doesn't have built in while loops so while.h.iph is the equivalent, it uses WHILE_MAX in a #repeat statement. <br>
WHILE_MAX doesn't run forever though, you can change the value of WHILE_MAX to a larger integer in the c section <br>
How to use: <br>
```
#repeat WHILE_MAX {
    #if (shouldRun(/*Condition*/) == <<True>>) {
        /*CODE*/
    }
}
```
Example of a while loop with while.h.iph that runs 5 times:
```
#start i
    #i <while.h.iph>
#end i
#start d
    #d count #1#;
#end d
run()iph
#skip f
#start c
    #repeat WHILE_MAX {
        #if (shouldRun(count <= #5#) == <<True>>) {
            out("Count is: ", count, "\n");
            count = cl(count + #1#);
        }
    }
#end c
```
To change the value of WHILE_MAX you can change it anywhere in the iph file running the while statement:
```
WHILE_MAX = #10000000000#; /*Make as big as you want*/
```
