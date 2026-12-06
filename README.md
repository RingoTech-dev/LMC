# LMC

**LMC** is a tiny programming language **in plain English**, made for **absolute beginners**.
If you can read English, you can read LMC.

```
print "Hello!"

repeat 3 times
    print "I'm learning to code!"
end
```

## Run it

**Option 1 — standalone (no Python):** compile `lmc.c` once (or download `lmc.exe` from the **Actions** tab):
```
gcc -O2 -o lmc lmc.c -lm
lmc examples/hello.lmc
```

**Option 2 — with Python 3:**
```
python lmc.py examples/hello.lmc
```

Run `lmc` (or `python lmc.py`) with no file to type code line by line.
On Windows you can also drag a `.lmc` file onto `lmc.exe`.

## The whole language on one page

| I want to… | I write… |
|---|---|
| Show a message | `print "Hello"` |
| Store a value | `age = 12` |
| Ask a question | `ask name "Your name?"` |
| Do math | `total = 5 + 3 * 2` |
| Join text | `print "Hi " + name` |
| Repeat | `repeat 5 times` … `end` |
| Count | `for i from 1 to 10 do` … `end` |
| Count by steps | `for i from 10 to 0 step -2 do` … `end` |
| Decide | `if age >= 18 then` … `else` … `end` |
| Loop while | `while x < 10 do` … `end` |
| Make a function | `function double(x)` … `return x * 2` … `end` |
| Make a list | `fruits = ["apple", "kiwi"]` |
| Go through a list | `for each f in fruits do` … `end` |
| Leave a loop | `stop` (or `continue` to skip) |
| Write a note | `# this is a comment` |

**Compare:** `==` · `!=` · `<` `>` `<=` `>=` · `is` (same as `==`)
**Logic:** `and` · `or` · `not` · `true` · `false` · `nothing`

## Built-in functions

`length` · `text` · `number` · `add` · `remove` · `random(1, 100)` · `round` · `sqrt` · `abs` · `max` · `min` · `sum` · `upper` · `lower` · `split` · `join` · `contains` · `reverse` · `sort` · `type`

## Friendly errors

```
Error line 3: variable 'nam' does not exist
Error line 7: missing 'end' to close the block
```

## Examples

- `examples/hello.lmc` — first program
- `examples/conditions_loops.lmc` — if, for, while, FizzBuzz
- `examples/functions_lists.lmc` — functions and lists
- `examples/guess.lmc` — guess-the-number game

## VS Code

The `vscode/` folder has an extension (colors + ▶ run button). Install `lmc-2.0.0.vsix` with
**Extensions → ··· → Install from VSIX...**

## License

MIT
