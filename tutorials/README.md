# Learn Sugya

Twenty-five short lessons, from a first program to applications with windows. No
programming experience is needed. You should know how to open Terminal and edit a text
file, and be able to read Hebrew letters.

## How to use the lessons

Do them in order, since each one builds on the last. Every lesson starts with a small
program and adds one idea at a time.

1. **Type each program** and run it. Do not only read it.
2. **Predict the output** before you run it. When you are wrong, you have found
   something to learn.
3. **Change something** and run it again.
4. **Answer the questions** at the end before you open a solution.

## The basics

| Lesson | You learn |
|---|---|
| [1. Hello, world](01-hello.md) | Run a program, print, read an error |
| [2. Numbers and variables](02-numbers.md) | Calculate, store, change, constants |
| [3. Input and conditions](03-conditions.md) | Read input and make decisions |
| [4. Loops](04-loops.md) | Repeat work, collect a result, stop early |
| [5. Functions](05-functions.md) | Parameters, return values, recursion |
| [6. Text](06-text.md) | Join text, types, look inside text |

## Organizing data

| Lesson | You learn |
|---|---|
| [7. Classes](07-classes.md) | Fields, methods and `דידי` |
| [8. Sharing objects and memory](08-sharing.md) | References and automatic memory |
| [9. Objects inside objects](09-nested.md) | Classes as types |
| [10. Lists](10-lists.md) | Any number of values in one variable |
| [11. Project: a small shop](11-project.md) | Plan a program and build it in steps |

## Windows

| Lesson | You learn |
|---|---|
| [12. Windows](12-windows.md) | Frames, text, buttons and fields |
| [13. Layout and components](13-layout.md) | More components, rows, scrolling |
| [14. Drawing and animation](14-drawing.md) | Shapes, movement, your own components |
| [15. Events and moving shapes](15-events.md) | Keyboard, mouse, `כל כמה ש` |
| [16. Project: a to-do list](16-todo.md) | Build a complete application |

## Optional

| Lesson | You learn |
|---|---|
| [17. Under the hood](17-machine.md) | Assembly, optimization, building |
| [18. Mathematics](18-math.md) | Random numbers, π and √2 from the Gemara; any time after lesson 5 |

## More about classes

You can do these lessons any time after lesson 10.

| Lesson | You learn |
|---|---|
| [19. Constructors and private members](19-constructors.md) | `בנה` and `צניעא` |
| [20. Inheritance](20-inheritance.md) | `תולדת`, `אב`, replacing methods |
| [21. Interfaces](21-interfaces.md) | `תנאי` and `מקיים` |

## More about numbers

You can do lesson 22 any time after lesson 6, lesson 23 after
lessons 18 and 22, and lesson 24 after lessons 10 and 23.

| Lesson | You learn |
|---|---|
| [22. Types of numbers](22-number-types.md) | Fractions, exact money, sizes and overflow |
| [23. Complex numbers](23-complex.md) | Roots of negative numbers, turning a point |
| [24. Finding the waves in a signal](24-fft.md) | `תדרים` and `דגימות`: the fast Fourier transform |

## Several things at once

You can do this lesson any time after lesson 10.

| Lesson | You learn |
|---|---|
| [25. Doing several things at once](25-async.md) | `אדהכי`, `המתן` and `הבטחה` |

## When something goes wrong

You can do this lesson any time after lesson 20. Only its step 5 needs lesson 25.

| Lesson | You learn |
|---|---|
| [26. When something goes wrong](26-exceptions.md) | `נסי`, `תירוץ`, `לבסוף` and `קשיא` |

## Finished programs

The lessons teach, and the [examples](../examples) folder has finished programs to run
and change. Those whose names begin with a number belong to the lesson with that number:

```sh
./sugya run examples/04-loops.sugya
```
