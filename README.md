# LMC

**LMC** is a tiny programming language **in plain English**, made for **absolute beginners**.
If you can read English, you can read LMC.

```
print "Hello!"

repeat 3 times
    print "I'm learning to code!"
end
```

## ⬇️ Download

### 👉 [**Download lmc.exe**](https://github.com/RingoTech-dev/LMC/releases/latest/download/lmc.exe) (Windows)

One file. No install. No Python. Just **double-click** it.

1. Click the link above to download **lmc.exe**
2. Double-click **lmc.exe**: type your code line by line (type `quit` to exit)
3. Or drag a `.lmc` file onto **lmc.exe** to run it

> Windows may show a blue "Windows protected your PC" screen the first time.
> Click **More info → Run anyway**. LMC is open source: you can read every line in `lmc.c`.

**Write your own program:** open Notepad, write `print "Hello!"`, save it as `hello.lmc`, then drag `hello.lmc` onto `lmc.exe`.

| Other downloads | |
|---|---|
| [**Everything in one ZIP (LMC-all.zip)**](https://github.com/RingoTech-dev/LMC/releases/latest/download/LMC-all.zip) | Windows, macOS, Linux, VS Code extension and examples |
| [VS Code extension (lmc-vscode.vsix)](https://github.com/RingoTech-dev/LMC/releases/latest/download/lmc-vscode.vsix) | Colors, snippets and a ▶ Run button. lmc.exe is included. Install with **Extensions → ··· → Install from VSIX...** |
| [Linux](https://github.com/RingoTech-dev/LMC/releases/latest/download/lmc-linux) / [macOS](https://github.com/RingoTech-dev/LMC/releases/latest/download/lmc-macos) | Run `chmod +x` on the file, then `./lmc-linux hello.lmc` |
| [All releases](https://github.com/RingoTech-dev/LMC/releases) | |

The green **Code → Download ZIP** button also includes `lmc.exe`, `lmc-macos` and `lmc-linux`.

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

## For developers

LMC is a single C file. Build it yourself with any C compiler:
```
gcc -O2 -o lmc lmc.c -lm
```
There is also a Python version: `python lmc.py hello.lmc`.

## License

MIT
