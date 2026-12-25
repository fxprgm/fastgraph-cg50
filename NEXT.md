# What's next

The features chosen from the graph apps of the TI-Nspire CX II and the HP Prime are all in: menus,
trace, points of interest, analysis, zooms, sliders, references and derivatives, limits, families,
tables, tangents, polar and parametric curves, relations and inequalities, slope fields, statistics
plots and regressions.

The smooth curves and text were tried on a real calculator on 25 December 2026 and look good there.
(`tools/mkfont.py` sets the font's weight, `reach()` in src/ink.c the lines' thickness.)

**To do on a real calculator** (tested so far on a computer and in an emulator)

- Measure the README's speed table again: the curves are drawn with smooth edges now, which takes
  about a third longer in an emulator. If it's too slow while panning or with sliders, `ink_curve()`
  and `ink_flush()` (src/ink.c) are where the time goes.
- See how sliders, trace and the coarse-then-fine drawing of relations feel.
- Statistics: type a list of 10 or 20 numbers quickly and see that none is lost; draw a scatter plot
  and go through the regression models; time a sine regression (in the emulator: at once for 13
  points, about 2 seconds for 200); leave with MENU, open another app, come back and see that the
  data are there; copy `FastGraph.csv` to a computer and an edited one back.

**Ideas**

- Points of interest and intersections for polar and parametric curves and relations.
- A second solution on a slope field; choosing which field "Solution of y'" changes when there
  are several (it takes the first one).
- Faster relations: `y<sin(x)` evaluates sin(x) again for every row of the grid.
- Statistics: a list computed from others (`L3=ln(L2)`), normal probability plots, a normal curve
  over a histogram, median-median lines, confidence intervals and tests, distributions.

Left out: 3D, geometry, conic analysis, sequences.
