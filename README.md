# FastGraph

FastGraph is a graphing add-in for the Casio fx-CG50, written with
[gint](https://git.planet-casio.com/Lephenixnoir/gint). It graphs functions, polar and
parametric curves, equations and inequalities in x and y, and slope fields; changes them live
with sliders; finds roots, extrema, intersections and areas; plots data and fits curves to
them; and shows how long every redraw takes. Curves and text are drawn with smooth edges. The
calculator's CPU has no floating-point unit, so FastGraph compiles each expression to a small bytecode and evaluates it with its own single-precision float arithmetic written in
integer code, which is much faster than the compiler's generic soft-float routines.

<img src="docs/images/graphs.png" width="396" alt="Four functions graphed in colour, with the trace cursor on a point of interest">

*Four functions, with the trace cursor on a point of interest. The times in the corner come
from an emulator and do not match a real calculator (see [Speed](#speed)).*

<img src="docs/images/analyze.png" width="396" alt="The Analyze menu over the graph">

*The Analyze menu.*

<img src="docs/images/area.png" width="396" alt="The area between two curves, shaded, with its value">

*The signed area between two curves, from one point of interest to another.*

<img src="docs/images/sliders.png" width="396" alt="A sine curve with its derivative, and sliders for its two parameters">

*`a*sin(b*x)` and its derivative `Y1'`, with sliders for a and b.*

<img src="docs/images/relations.png" width="396" alt="A circle, a shaded inequality and a polar rose">

*An equation, an inequality and a polar curve.*

<img src="docs/images/slopes.png" width="396" alt="A slope field with one solution">

*The slope field y' = x - y, with the solution through (0, 0.5).*

<img src="docs/images/table.png" width="396" alt="The graph with a table beside it, and a tangent line">

*The table beside the graph, and a tangent.*

<img src="docs/images/regression.png" width="396" alt="Points with an exponential curve through them">

*Data as a scatter plot, with an exponential regression stored as Y5.*

<img src="docs/images/regress.png" width="396" alt="The regression screen: model, lists, coefficients, r and r^2">

*The regression screen. LEFT and RIGHT go through the models.*

<img src="docs/images/boxplots.png" width="396" alt="Two box plots, one with an outlier">

*Box plots of two lists.*

<img src="docs/images/list.png" width="396" alt="The Y= list: six rows with colour, line width and on/off state">

*The equation list, with the menu of curve types. Each row has a colour, a line width (1 to 6
pixels) and an on/off switch.*

## Features

- Six equations, Y1 to Y6, each with one of 8 colours, a line width from 1 to 6
  pixels and an on/off switch.
- Functions `y=f(x)`, polar and parametric curves, relations such as `x^2+y^2=9` and
  `y<sin(x)`, and slope fields `y'=f(x,y)` with a solution.
- Sliders: letters in an expression are changed with the arrows, or animated.
- Equations can use each other (`Y1(2x)`), derivatives (`Y1'`), limits (`x^2|0<x<3`) and lists
  that make a family of curves (`{1,2,3}x^2`).
- A table beside the graph or over the whole screen, and tangent lines.
- An editor with calculator keys for functions and constants; errors are shown
  with their position.
- Pan and zoom, with a 1/2/5 grid, labelled axes and a legend that can be turned
  off. Box zoom, fit, square and trig windows, zooming one axis, typed limits and undo.
- Trace: a cursor that moves along a curve in round steps, or goes to a number you type.
- Roots, minima and maxima, intersections, inflections, the slope and areas, computed in
  double precision from exact derivatives. One key steps through all the points of interest.
- Statistics: six lists of data; scatter, line, histogram and box plots; nine regressions, from
  linear to sine and logistic, stored as an equation and drawn over the data; mean, standard
  deviations and quartiles.
- Smooth curves and text: the pixels at an edge are mixed with what is behind them, and curves are
  placed to 1/32 of a pixel.
- Vertical asymptotes (`tan(x)`, `1/x`) are detected and not joined across.
- Every redraw shows its time in milliseconds and the frame rate.
- A benchmark (in the View menu) redraws the graph many times and reports the
  average and best time, the frame time including the screen transfer,
  evaluations per second, and the time of the grid and of each curve.
- The equations, sliders and plots are saved in `FastGraph.txt` in the storage memory, the data in
  `FastGraph.csv`, and loaded at start.

## Install

1. Download `FastGraph.g3a` from the [Releases](../../releases) page.
2. Connect the calculator by USB and choose USB Flash on the calculator.
3. Copy `FastGraph.g3a` to the root of the calculator's storage memory, then
   eject the drive.
4. Open FastGraph from the main menu.

FastGraph was written for and tested on the fx-CG50.

## Use

FastGraph starts on the equation list. F6 draws the graph; EXIT or F6 on the
graph goes back to the list. MENU returns to the calculator's main menu.

### Equation list

| Key | Action |
|---|---|
| UP, DOWN | Select a row |
| EXE | Edit the selected row |
| Any digit, operator or function key | Start a new expression on the selected row |
| F1 (SHIFT F1) | Next (previous) colour |
| F2 or RIGHT, LEFT | Thicker, thinner line |
| F3 | Turn the row on or off |
| F4 or DEL | Clear the row |
| F5 | Start an equation of another type: polar, parametric, relation, slope field |
| F6 | Draw the graph (this also saves the equations) |
| OPTN | The data and statistics |

### Editor

| Key | Types |
|---|---|
| 0-9, `.`, `+`, `-`, `(-)`, `×`, `÷`, `(`, `)` | The character (`×` is `*`, `÷` is `/`) |
| X,θ,T | `x` (`t` in polar and parametric curves) |
| `^`, `x²` | `^`, `^2` |
| ×10^x | `*10^` |
| sin, cos, tan, ln, log | `sin(` `cos(` `tan(` `ln(` `log(` |
| SHIFT sin, cos, tan | `asin(` `acos(` `atan(` |
| SHIFT x² | `sqrt(` |
| SHIFT ln, SHIFT log | `e^(`, `10^(` |
| SHIFT ×10^x | `pi` |
| `,`, SHIFT `×`, SHIFT `÷`, SHIFT `.` | `,` `{` `}` `=` |
| ALPHA and a letter | `a` `b` `c` `d` `k` `n` `x` `y` `t` `e` `r` |
| F1 to F5 | What their labels show; F6 goes to the next of five pages of them |

LEFT and RIGHT move the cursor, UP and DOWN jump to the start and the end. DEL
deletes the character before the cursor, AC/ON clears the line. EXE accepts the
expression; if it has an error, the message is shown and the cursor moves to it.
EXIT cancels the edit.

### Graph

| Key | Action |
|---|---|
| Arrows | Pan by a tenth of the view |
| `+`, `-` | Zoom in, zoom out (by 1.5) |
| SHIFT RIGHT, SHIFT LEFT | Zoom the x axis in, out |
| SHIFT UP, SHIFT DOWN | Zoom the y axis in, out |
| DEL | Undo the last zoom (up to 16) |
| F1 TRACE | Trace on/off |
| F2 ZOOM | The zoom menu |
| F3 ANALYZE | The analysis menu |
| F4 VIEW | Sliders, tables; grid, legend and redraw time on/off; the benchmark; statistics |
| F5 POINTS | Go to the next point of interest to the right (SHIFT F5: to the left) |
| F6 LIST | Back to the list |
| VARS | The sliders |
| OPTN | The data and statistics |
| EXIT | One step back: close the area, the table, trace, then the graph |

In a menu, press the item's digit, or choose with UP, DOWN and EXE.

**Trace** (F1). LEFT and RIGHT move along the curve in round steps (hold to go faster), UP and
DOWN change curve. Type a number (`2.5`, `pi/3`) and EXE to go to that x. The window follows
the cursor sideways, and zooms are centred on it.

**Points** (F5) stops at each root, minimum, maximum, inflection and intersection of the traced
curve that is on the screen. `=Y2` means that it meets Y2 there.

**Analyze** (F3) works on the traced curve and looks for the point nearest to the cursor, within
the window:

| Item | Result |
|---|---|
| Root | Where the curve meets the x axis |
| Min / max | A minimum or maximum |
| Intersection | Where it meets any of the other curves |
| Inflection | Where it changes curvature |
| Slope | Shows dy/dx at the cursor while tracing (choose again to turn off) |
| Tangent | Draws the tangent at the cursor and shows its equation (choose again to turn off) |
| Area | The signed area to the x axis or to another curve: move to the start, EXE, move to the end, EXE. The value follows the cursor. `~` marks an approximate one |
| Solution of y' | Moves the point that a slope field's solution goes through; EXE writes it into the equation |

Slope and Tangent also work on polar and parametric curves, where trace moves along t. The others
are for functions; relations and slope fields can't be traced.

**Sliders** (VARS) appear by themselves when an equation has new letters. UP and DOWN choose the
letter, LEFT and RIGHT change it, a typed number sets it. F1 or EXE plays it back and forth
until a key is pressed; F2, F3 and F4 set the range and the step; F6 closes the sliders.

**Tables** (F4). "Table beside" follows the trace cursor. "Full table" shows all the functions:
type a number to go to that x; F1 sets the step, F2 and F3 make it finer or coarser.

**Zoom** (F2):

| Item | Window |
|---|---|
| Box | Two opposite corners, chosen with the arrows and EXE |
| In, Out, X in, X out, Y in, Y out | By 1.5, on both axes or one |
| Fit | All the data, if a statistics plot is on. Else the y range that shows the functions (leaving out what goes off to a pole); with only polar and parametric curves, all of them |
| Square | The y scale made equal to the x scale |
| Trig | x from -2pi to 2pi, labelled in multiples of pi |
| Standard | x from -10 to 10, square |
| Undo | The window before the last zoom |
| Window... | Typed limits; numbers may be expressions such as `3pi` |

A window can't be made smaller than single precision can draw (about 1/10000 of its distance
from 0): "Zoom limit".

### Statistics

OPTN on the equation list or the graph opens the table of data: six lists, L1 to L6, of up to 200
values. A row is one observation.

| Key | Action |
|---|---|
| A number, then EXE | Enter it and go down. It may be an expression such as `2/3` |
| EXE | Edit the value |
| Arrows; SHIFT UP, SHIFT DOWN | Move; to the top, to the end |
| DEL, SHIFT DEL | Remove the value; insert a 0 |
| F1 PLOTS | The statistics plots |
| F2 REGRESS | Regressions |
| F3 1-VAR | One-variable statistics |
| F4 SORT | Sort by this list; lists of the same length move along |
| F5 CLEAR | Clear this list, or all |
| F6 DRAW | Draw the plots, in a window that shows all the data |

If no plot is on yet, F6 turns one on: a scatter plot of the first two lists, or a histogram if
there is only one. The first plot also turns off the example equations that FastGraph starts with.

**Plots** (F1). Three plots, P1 to P3. F1 changes the colour, F2 the type, F3 turns it on or off, F4
and F5 (SHIFT: backwards) choose the lists.

| Type | Shows |
|---|---|
| Scatter, Line | Points of two lists; joined in the order of the rows |
| Histogram | One list, or values with their frequencies in another. The bins are chosen automatically; EXE sets their width and start. A bin includes its left end, not its right one |
| Box plot | Minimum, quartiles, median, maximum |
| Box, outliers | The same, with values more than 1.5 (Q3-Q1) from the quartiles as dots |

Trace works on the plots too: LEFT and RIGHT go to the next point, bar or quartile, UP and DOWN to
the next curve or plot.

**Regressions** (F2). Choose the model and the lists with the arrows. F6 stores the curve in a free
equation and draws it over a scatter plot of the data; the next model then replaces it. From there
everything that works on `y=f(x)` works on it: type a number while tracing to predict a value. F1
stores it in an equation you choose, F2 stores the residuals y-f(x) in a list.

| Model | Formula | |
|---|---|---|
| Linear, Quadratic, Cubic, Quartic | `ax+b` ... `ax^4+bx^3+cx^2+dx+e` | |
| Logarithmic | `a+b*ln(x)` | x > 0 |
| Exponential | `a*b^x` | y > 0 |
| Power | `a*x^b` | x > 0, y > 0 |
| Sine | `a*sin(bx+c)+d` | At least 5 points; radians; up to 50 periods. No first guess is needed |
| Logistic | `c/(1+a*e^(-bx))` | Needs data that level off |

As on other calculators, the exponential and power models are fitted as straight lines through the
logarithms, and their r and r^2 are those of the lines. For the others r^2 is 1 - (sum of squared
residuals) / (sum of squares around the mean). When x is large, such as years, the equation is
written around the middle of the data, as in `0.5(x-2010)^3+...`: it is the same curve, without the
rounding errors of large powers. The screen always shows the usual coefficients.

**One-variable statistics** (F3): n, mean, sums, standard deviations (s with n-1, sigma with n),
quartiles. The quartiles are the medians of the lower and the upper half, without the middle value
if n is odd. F1 and F2 draw a histogram or a box plot of the list.

**The file.** The data are in `FastGraph.csv`, one column for each list, and are saved when you leave
the table. You can open it in a spreadsheet, or put your own there: separated by commas, semicolons
or tabs, with decimal points; a first line of names is skipped. A missing value is shown as `-`,
and its row is left out. Only the first 200 rows are read, and saving then writes only those.

### Expressions

The type of a curve follows from how it is written:

| Written | Curve |
|---|---|
| `x^2-3`, `y=x^2-3` | A function |
| `r=2cos(3t)` | Polar; t is the angle, from 0 to 2pi |
| `xy=cos(t),sin(t)` | Parametric; t from 0 to 2pi |
| `r=t\|0<t<6pi` | Another range of t (also for `xy=`) |
| `x^2+y^2=9`, `x=3`, `y<sin(x)`, `y>=x` | A relation: drawn, or shaded where it is true (a dashed edge doesn't belong to it) |
| `y'=x-y` | A slope field |
| `y'=x-y\|0,1` | ... with the solution through (0, 1) |

Relations are drawn from the signs on a grid of 4-pixel cells (first on a coarser one), so details
smaller than that can be missing, and so are curves where the two sides touch without crossing,
such as `(x-y)^2=0`.

In functions:

- `|` limits where they are defined: `x^2|0<x<3`, `ln(x)|x>1|x<=5`.
- The letters a b c d k n are parameters, with a slider each. `a*cos(x)` needs its `*`: `acos(`
  is the inverse cosine.
- `Y1` to `Y6` are the other functions, also with an argument: `Y1(2x)`. `Y1'` and `Y1''` are
  exact derivatives.
- `{1,2,3}x^2` draws one curve for each element (up to 8; numbers or letters). Trace calls them
  Y1.1, Y1.2, ... Several lists go together: `{1,2}x+{3,4}` is two lines.

- The variable is `x`. Numbers are written in decimal (`2`, `0.5`, `.5`).
- Operators: `+ - * / ^`. `^` is right-associative and its exponent may be
  negative (`2^-x`). `-x^2` means `-(x^2)`.
- Multiplication can be implicit: `2x`, `3sin(x)`, `(x+1)(x-1)`, `2pi`.
- Functions (the argument goes in parentheses): `sin cos tan asin acos atan
  sinh cosh tanh sqrt abs ln log exp floor ceil`. Angles are in radians, `log`
  is base 10 and `ln` is the natural logarithm.
- Constants: `pi` and `e`.
- A leading `y=` is accepted and ignored. Spaces are ignored. An expression can
  be up to 120 characters long.

Curves are drawn in single precision, with functions accurate to a relative error of
about 1e-6. Trace and the analysis compute in double precision and show 9 digits.

## Speed

Measured on a real fx-CG50 with the benchmark, with two curves at the
default view (396 points per curve, 792 per frame):

| | Time |
|---|---|
| Plot (grid and curves), average | 28.16 ms (best 28.12 ms) |
| Frame including the screen transfer | 39.20 ms, 25 frames per second |
| Grid, axes and labels | 6.2 ms |
| `3sin(x)^2` | 7.27 ms |
| `4cos(2x)exp(-x^2/30)` | 13.51 ms |
| Evaluations per second | 28118 |

The screen transfer takes about 11 ms per frame.

These times are from before the smooth lines and text, which are not measured on a calculator yet.
In an emulator, which counts instructions but not waits for memory, they take about a third longer
to plot: 23.6 ms instead of 17.5 for `3sin(x)` and `x^2/4-3`, and 72.6 instead of 54.9 for the four
examples. Curves that go up and down every few pixels, such as `sin(20x)`, take about three times as
long.

## Building from source

FastGraph is built with the [fxSDK](https://git.planet-casio.com/Lephenixnoir/fxsdk)
and gint (2.9 or later), with OpenLibm. With the SDK installed:

```
fxsdk build-cg
```

This produces `FastGraph.g3a`.

The float arithmetic, the expression compiler, the analysis, the statistics and the smooth lines can
be tested on a computer:

```
cc -O1 -o test_ff tools/test_ff.c -lm && ./test_ff
cc -O1 -o test_expr tools/test_expr.c -lm && ./test_expr
cc -O1 -o test_analyze tools/test_analyze.c -lm && ./test_analyze
cc -O1 -o test_stat tools/test_stat.c -lm && ./test_stat
cc -O1 -o test_ink tools/test_ink.c -lm && ./test_ink
```

The font is [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) (in `tools/fonts/`),
drawn in two sizes into `src/font.inc` by `tools/mkfont.py`, which needs Python with Pillow. The
menu icons are drawn by `tools/mkicon.py`.

## Licence

GPL-3.0-or-later (see `LICENSE`). The font, and the tables made from it in
`src/font.inc`, are JetBrains Mono, copyright 2020 The JetBrains Mono Project Authors, under the SIL
Open Font License 1.1 (see `tools/fonts/OFL-JetBrainsMono.txt`). The released `FastGraph.g3a` also contains gint, fxlibc
(CC0) and parts of OpenLibm (MIT/BSD-style licences); their notices are in those projects.
