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
| [VS Code extension (lmc-vscode.vsix)](https://github.com/RingoTech-dev/LMC/releases/latest/download/lmc-vscode.vsix) | Colors, snippets and a ▶ Run button. lmc.exe is included. Install with **Extensions → ··· → Install from VSIX...** |
| [Linux](https://github.com/RingoTech-dev/LMC/releases/latest/download/lmc-linux) / [macOS](https://github.com/RingoTech-dev/LMC/releases/latest/download/lmc-macos) | Run `chmod +x` on the file, then `./lmc-linux hello.lmc` |
| [All releases](https://github.com/RingoTech-dev/LMC/releases) | |

## 🎮 Make games

LMC can open a window and make real games. No library to install, no setup:

```
window(800, 600, "My game")
background("navy")
x = 400

every frame do
    if key("left") then x = x - 8 end
    if key("right") then x = x + 8 end
    circle(x, 300, 40, "gold")
    label(20, 20, "Use the arrow keys!", "white")
end
```

`every frame do … end` is the game loop: everything inside runs 60 times per second, and the screen is cleared and redrawn for you. Close the window to stop (or use `stop`).

| I want to… | I write… |
|---|---|
| Open a window | `window(800, 600, "Title")` |
| Set the background color | `background("navy")` |
| Draw a circle | `circle(x, y, radius, "red")` |
| Draw a rectangle | `box(x, y, width, height, "blue")` |
| Draw a line | `line(x1, y1, x2, y2, "white", thickness)` |
| Write text | `label(x, y, "Score: " + score, "white", size)` |
| Is a key held down? | `key("left")` · `key("space")` · `key("a")` |
| Mouse position | `mouse_x()` · `mouse_y()` |
| Was the mouse clicked? | `clicked()` |
| Do two circles touch? | `touching(x1, y1, r1, x2, y2, r2)` |
| Distance between two points | `distance(x1, y1, x2, y2)` |
| Pause | `wait(0.5)` |

**Colors:** red, green, blue, yellow, orange, purple, pink, white, black, gray, navy, sky, brown, lime, gold, cyan, dark, or any `"#ff8800"`.

**Try the example games:** [`examples/game_catch.lmc`](examples/game_catch.lmc) (catch the falling stars) and [`examples/game_paint.lmc`](examples/game_paint.lmc) (a ball that follows your mouse). Drag one onto `lmc.exe`.

> Games work in `lmc.exe` on Windows.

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
- `examples/game_catch.lmc` — 🎮 catch the falling stars (window game)
- `examples/game_paint.lmc` — 🎮 a magic ball that follows your mouse

## For developers

LMC is a single C file. Build it yourself with any C compiler:
```
gcc -O2 -o lmc lmc.c -lm
```
There is also a Python version: `python lmc.py hello.lmc`.

## License

MIT
