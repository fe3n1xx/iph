<div align="center">
  <img src="../../vscode-iph/icons/iph.png" alt="IPH Logo" width="140" />
  <h1>IPH Programming Language - Documentation</h1>
</div>

[Back](03vars.md) | [Next](05ifrepeat.md)

# Types

IPH values use delimiters to distinguish their type. Use the matching delimiter whenever you create or update a value:

| Type | Populated value | Empty value |
| :--- | :--- | :--- |
| **Integer** | `#213#` | `##` |
| **Float** | `/3.14159/` | `//` |
| **String** | `"Hello"` | `""` |
| **Boolean** | `<<True>>` or `<<False>>` | No empty boolean value |
| **Filepath** | `</home/iph/file.txt>` | `</>` |
| **Array** | `[#1#, #2#, #3#]` | `[]` |
| **Null** | `NULL` | `NULL` |

For example:

```iph
#d score ##;
#d ratio //;
#d name "";
#d enabled <<False>>;
#d output </>;
#d values [];
```

Empty integer, float, string, and filepath delimiters are also used as the default value for custom type fields.

---

## Integers

Integers are surrounded by `#` characters:

```iph
#d answer #42#;
```

An empty integer is written with `##`. Integers can be used directly in arithmetic expressions inside `cl(...)`:

```iph
answer = cl(answer + #1#);
```

---

## Floats

Floats are surrounded by `/` characters:

```iph
#d pi /3.14159/;
```

An empty float is written with `//`.

---

## Strings

Strings are surrounded by double quotes:

```iph
#d name "Bob";
```

An empty string is written with `""`. Strings can be joined with `+`:

```iph
out("Hello " + name + "!\n");
```

---

## Booleans

Booleans use `<<True>>` or `<<False>>`:

```iph
#d isReady <<True>>;
```

Booleans are commonly used in `#if` conditions and comparisons:

```iph
#if (isReady == <<True>>) {
    out("Ready\n");
}
```

---

## Filepaths

Filepaths use `</` and `>`:

```iph
#d outputFile </tmp/output.txt>;
```

An empty filepath is `</>`. File objects can use file methods such as `writef`, `appendf`, `openf`, and `deletef`:

```iph
outputFile.writef("Hello\n");
out(outputFile.openf());
outputFile.deletef();

```

---

## Arrays

Arrays use brackets and are 1-indexed:

```iph
#d scores = [#10#, #20#, #30#];
out(scores[1]);
```

A multidimensional array can be created by declaring more than one set of brackets:

```iph
#d grid[][];
grid[1][2] = "MatrixCell";
```

Array values can also be accessed through [ABV sub-entries](03vars.md).

---

## Null

Use `NULL` for a null value:

```iph
#d value NULL;
```

---

## Custom Types

Custom types are created in the `#f` section and require `#i <oop.biiph>` or `#i <oop.biiphf>` in the include section:

```iph
#start i
  #i <oop.biiph>
#end i

#start d
  #d cat1 ^$
#end d

#start f
  #ct (start: ^, end: $, fName: cat) {
      name | "",
      age | ##,
      color | "",
  };
#end f

#start c
  cat1 = ^"Tom", #4#, "Grey"$;
#end c
```

The `#ct` options are:

* `start`: The opening custom type delimiter
* `end`: The closing custom type delimiter
* `fName`: The custom type name

Fields use `name | defaultValue` syntax, and custom type fields are accessed with `variable.fieldName`.

<br>

Use `tch(...)` to change a custom type's delimiter or name:

```iph
tch(cat, start: ^, end: %, fName: feline);
```

After changing it, use the updated delimiters and type name:

```iph
#d cat2 ^%;

cat2 = ^"Butch", #5#, "Black"%;
```

<br>

A custom type name can be omitted to create an anonymous custom type:

```iph
#ct (start: @, end: ?) {
    code | ##
};
```

An anonymous custom type still requires a matching variable and literal:

```iph
#d anonItem @?;
anonItem = @#404#?;
```